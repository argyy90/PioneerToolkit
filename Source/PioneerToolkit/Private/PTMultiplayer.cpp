// Multiplayer: client/server bridge in the subsystem (ForwardGlobal, server state, actions done for clients).
// Part of APTSubsystem (PTSubsystem.h); the actor itself, tick, menu, HUD and settings are in PTSubsystem.cpp.

#include "PTSubsystem.h"
#include "PTRemoteCallObject.h"
#include "PTServerState.h"
#include "PTPermissions.h"
#include "PTGameAccess.h"
#include "Misc/ScopeExit.h"
#include "PTLog.h"
#include "PTNodeUpgradeUI.h"
#include "FGPlayerController.h"
#include "FGCharacterPlayer.h"
#include "FGSchematic.h"
#include "FGSchematicManager.h"
#include "FGResearchTree.h"
#include "Resources/FGItemDescriptor.h"
#include "Resources/FGResourceNode.h"
#include "Engine/World.h"
#include "EngineUtils.h"

bool APTSubsystem::IsJoinedClient() const
{
	const UWorld* World = GetWorld();
	return World && World->GetNetMode() == NM_Client;
}

UPTRemoteCallObject* APTSubsystem::GetServerRco() const
{
	if (!IsJoinedClient()) return nullptr;
	AFGPlayerController* PC = Cast<AFGPlayerController>(GetLocalPC());
	return PC ? PC->GetRemoteCallObjectOfClass<UPTRemoteCallObject>() : nullptr;
}

FText APTSubsystem::NoServerModText()
{
	return NSLOCTEXT("PioneerToolkit", "T_NoServerMod", "The server does not have Pioneer Toolkit installed");
}

APTServerState* APTSubsystem::GetServerState() const
{
	if (!CachedServerState.IsValid()) CachedServerState = APTServerState::Get(this);
	return CachedServerState.Get();
}

bool APTSubsystem::ForwardGlobal(EPTGlobal Key, float Value)
{
	if (!IsJoinedClient()) return false;
	EPTPerm Perm = EPTPerm::Count;
	if (PTPerm::ForGlobal((uint8)Key, Perm) && BlockedByHost(Perm)) return true; // the host forbids it: nothing happens
	if (UPTRemoteCallObject* Rco = GetServerRco()) Rco->Server_SetGlobal((uint8)Key, Value);
	return true; // without the toolkit on the server nothing happens
}

void APTSubsystem::PushServerState()
{
	if (IsJoinedClient()) return;
	ApplyNoCostScope(); // every second: players who joined, admin logins
	APTServerState* State = GetServerState();
	if (!State) return; // single player: nobody to tell
	const bool bChanged = State->bGameSpeedActive != bGameSpeedActive || State->GameSpeed != Settings.GameSpeed
		|| State->ForcedWeather != Settings.ForcedWeather || State->bTimeOfDayPaused != Settings.bTimeOfDayPaused
		|| State->bNoResearchTime != Settings.bNoResearchTime || State->HardDriveTime != Settings.HardDriveTime
		|| State->World != FPTWorldSettings::From(Settings) || State->ClientDenied != Settings.ClientDenied;
	if (!bChanged) return;
	const bool bPermsChanged = State->ClientDenied != Settings.ClientDenied;
	State->ClientDenied = Settings.ClientDenied;
	State->bGameSpeedActive = bGameSpeedActive;
	State->GameSpeed = Settings.GameSpeed;
	State->ForcedWeather = Settings.ForcedWeather;
	State->bTimeOfDayPaused = Settings.bTimeOfDayPaused;
	State->bNoResearchTime = Settings.bNoResearchTime;
	State->HardDriveTime = Settings.HardDriveTime;
	State->World = FPTWorldSettings::From(Settings);
	++State->Revision;
	State->ForceNetUpdate();
	if (bPermsChanged) UPTRemoteCallObject::EnforcePermsForAll(this); // what a client has on now and may no longer use
}

void APTSubsystem::TickServerState()
{
	const APTServerState* State = IsJoinedClient() ? GetServerState() : nullptr;
	if (State && (State->InfRevision != SeenInfRevision || (InfPullRetryAt >= 0.0 && FPlatformTime::Seconds() >= InfPullRetryAt))) PullInfState();
	if (!State || State->Revision == SeenServerRevision) return;
	SeenServerRevision = State->Revision;
	if (State->ClientDenied != SeenClientDenied)
	{
		// the host set something to "only me": what we have on of it is switched off here too (the server already ignores it)
		const uint64 NewlyDenied = State->ClientDenied & ~SeenClientDenied;
		SeenClientDenied = State->ClientDenied;
		if (NewlyDenied && !IsLocalServerAdmin()) SwitchOffDeniedOwnCheats(NewlyDenied);
	}
	// what only shows on this screen: the weather, research times in the MAM / HUB
	if (State->ForcedWeather != SeenServerWeather)
	{
		const int32 Old = SeenServerWeather;
		SeenServerWeather = State->ForcedWeather;
		ApplyWeatherChange(Old);
	}
	ApplyResearchTimes(); // the menu reads the server's values itself (state colors refresh 4x per second)
	// factory / build limits / vehicles: Settings holds the server's values while we are here, our own are kept for the file
	const FPTWorldSettings Mine = FPTWorldSettings::From(Settings);
	if (Mine != State->World)
	{
		if (!Settings.OwnWorldValues.IsSet()) Settings.OwnWorldValues = Mine;
		State->World.To(Settings);
		ApplyWorldSettingsChange(Mine);
	}
}

void APTSubsystem::ApplyWorldSettingsChange(const FPTWorldSettings& Old)
{
	const FPTWorldSettings Now = FPTWorldSettings::From(Settings);
	UE_LOG(LogPioneerToolkit, Display, TEXT("Multiplayer: server world settings (sink %d, trash %d, length %d/0x%02x, stubby %d)"),
		Now.bSinkEverything, Now.bTrashEverything, Now.bBeltLengthUnlimited, Now.LengthTypes, Now.bStubbyLifts);
	if (Old.bSinkEverything != Now.bSinkEverything) ApplySinkEverything();
	if (Old.bSinkEverything != Now.bSinkEverything || Old.bTrashEverything != Now.bTrashEverything) ApplyDiscardOverride();
	if (Old.bBeltLengthUnlimited != Now.bBeltLengthUnlimited || Old.LengthTypes != Now.LengthTypes) ApplyBeltLength(); // holograms are ours
	if (Old.bStubbyLifts != Now.bStubbyLifts)
	{
		if (Now.bStubbyLifts) TickStubbyLifts();
		else RestoreStubbyLifts();
	}
	if (Old.AllNodesPurity != Now.AllNodesPurity || (Old.bNodeUpgradeEnabled && !Now.bNodeUpgradeEnabled)) UPTNodeUpgradeWindow::CloseAny(); // the server changes the nodes / turned it off
	// vehicles, the depot upload and the node purity run on the server only
}

void APTSubsystem::FlushChangedNodes()
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_Standalone) return;
	int32 Count = 0;
	for (TActorIterator<AFGResourceNode> It(World); It; ++It)
	{
		AFGResourceNode* Node = *It;
		if (!IsValid(Node) || FPTGameAccess::GetPurityOverride(Node) == (uint8)RP_MAX) continue;
		Node->FlushNetDormancy();
		Node->ForceNetUpdate();
		++Count;
	}
	UE_LOG(LogPioneerToolkit, Display, TEXT("Multiplayer: sent %d changed node purities"), Count);
}

void APTSubsystem::PushInfState()
{
	if (IsJoinedClient() || InfRevision == PushedInfRevision) return;
	APTServerState* State = GetServerState();
	if (!State) return;
	PushedInfRevision = InfRevision;
	State->Inf.Reset();
	for (const FPTInfEntry& Entry : InfEntries)
	{
		if (!Entry.Building.IsValid() || !Entry.Inventory.IsValid()) continue;
		FPTInfNet& Net = State->Inf.AddDefaulted_GetRef();
		Net.Building = Entry.Building.Get();
		Net.Inventory = Entry.Inventory.Get();
		Net.Slot = Entry.Slot;
		Net.Mode = (uint8)Entry.Mode;
		Net.Item = Entry.Item.Get();
		Net.bChosen = Entry.bChosen;
	}
	++State->InfRevision;
	State->ForceNetUpdate();
}

void APTSubsystem::PullInfState()
{
	const APTServerState* State = GetServerState();
	if (!State) return;
	const bool bRetry = SeenInfRevision == State->InfRevision; // same list, buildings that were missing may be here now
	const int32 OldNum = InfEntries.Num();
	SeenInfRevision = State->InfRevision;
	InfPullRetryAt = -1.0;
	InfEntries.Reset();
	InfChosen.Reset();
	for (const FPTInfNet& Net : State->Inf)
	{
		if (!Net.Building || !Net.Inventory)
		{
			InfPullRetryAt = FPlatformTime::Seconds() + 5.0; // not streamed in here yet: looked at again later
			continue;
		}
		FPTInfEntry& Entry = InfEntries.AddDefaulted_GetRef();
		Entry.Building = Net.Building.Get();
		Entry.Inventory = Net.Inventory.Get();
		Entry.Path = Net.Building->GetPathName();
		Entry.InventoryName = Net.Inventory->GetFName();
		Entry.Slot = Net.Slot;
		Entry.Mode = (EPTInfMode)FMath::Min<uint8>(Net.Mode, 2);
		Entry.Item = TSubclassOf<UFGItemDescriptor>(Net.Item.Get());
		Entry.bChosen = Net.bChosen;
		if (Net.bChosen && Net.Item) InfChosen.Add(TPair<TWeakObjectPtr<UFGInventoryComponent>, int32>(Net.Inventory.Get(), Net.Slot), TSubclassOf<UFGItemDescriptor>(Net.Item.Get()));
	}
	if (!bRetry || InfEntries.Num() != OldNum) ++InfRevision; // the panel is only rebuilt when something changed
}

void APTSubsystem::SetGlobalFromClient(EPTGlobal Key, float Value)
{
	const bool bOn = Value != 0.f;
	switch (Key)
	{
	case EPTGlobal::NoCost: SetNoCost(bOn); break;
	case EPTGlobal::NoPower: SetNoPower(bOn); break;
	case EPTGlobal::NoFuel: SetNoFuel(bOn); break;
	case EPTGlobal::GameSpeedActive: SetGameSpeedActive(bOn); break;
	case EPTGlobal::GameSpeed: SetGameSpeed(Value); break;
	case EPTGlobal::Weather: SetForcedWeather(FMath::RoundToInt(Value)); break;
	case EPTGlobal::TimeOfDayPaused: SetTimeOfDayPaused(bOn); break;
	case EPTGlobal::TimeOfDayHours: SetTimeOfDayHours(Value); break;
	case EPTGlobal::NoResearchTime: SetNoResearchTime(bOn); break;
	case EPTGlobal::HardDriveTime: SetHardDriveTime(Value); break;
	case EPTGlobal::SinkEverything: SetSinkEverything(bOn); break;
	case EPTGlobal::TrashEverything: SetTrashEverything(bOn); break;
	case EPTGlobal::BeltLengthUnlimited: SetBeltLengthUnlimited(bOn); break;
	case EPTGlobal::LengthType: { const int32 V = FMath::RoundToInt(Value); SetLengthTypeShown(V / 2, (V % 2) != 0); break; }
	case EPTGlobal::StubbyLifts: SetStubbyLifts(bOn); break;
	case EPTGlobal::DepotUploadFast: SetDepotUploadFast(bOn); break;
	case EPTGlobal::DepotUploadTier: SetDepotUploadTier(FMath::RoundToInt(Value)); break;
	case EPTGlobal::VehicleOption: { const int32 V = FMath::RoundToInt(Value); SetVehicleSpeedOption(V / 2, (V % 2) != 0); break; }
	case EPTGlobal::AllNodesPurity: { const int32 V = FMath::RoundToInt(Value); SetAllNodesPurity(V / 2, (V % 2) != 0); break; }
	case EPTGlobal::NodeUpgradeEnabled: SetNodeUpgradeEnabled(bOn); break;
	case EPTGlobal::InfButtons: SetInfButtons(bOn); break;
	case EPTGlobal::UnlockButtons: SetUnlockButtons(bOn); break;
	case EPTGlobal::TrainStationsRun: SetTrainStationsRun(bOn); break;
	default: break;
	}
	PushServerState();
}

FText APTSubsystem::SendAction(EPTAction Action, UClass* Class, int32 Amount, const FText& Predicted)
{
	UPTRemoteCallObject* Rco = GetServerRco();
	if (!Rco) return NoServerModText();
	EPTPerm Perm = EPTPerm::Count;
	if (PTPerm::ForAction((uint8)Action, Perm) && BlockedByHost(Perm)) return NSLOCTEXT("PioneerToolkit", "PermDeniedTitle", "Turned off by the host");
	Rco->Server_Action((uint8)Action, Class, Amount);
	return Predicted;
}

AFGCharacterPlayer* APTSubsystem::GetActingPlayer() const
{
	return ActingPlayer.IsValid() ? ActingPlayer.Get() : GetPlayer();
}

int32 APTSubsystem::CountLockedOfTypes(const TArray<uint8>& Types) const
{
	AFGSchematicManager* Manager = AFGSchematicManager::Get(GetWorld());
	if (!Manager) return 0;
	TSet<UClass*> Locked;
	for (const uint8 Type : Types)
	{
		TArray<TSubclassOf<UFGSchematic>> OfType;
		Manager->GetAllSchematicsOfType((ESchematicType)Type, OfType);
		for (const TSubclassOf<UFGSchematic>& Class : OfType)
		{
			if (Class && !Manager->IsSchematicPurchased(Class)) Locked.Add(Class.Get());
		}
	}
	return Locked.Num();
}

FText APTSubsystem::DoActionForClient(EPTAction Action, UClass* Class, int32 Amount, AFGCharacterPlayer* Player, int32& OutDone)
{
	OutDone = 0;
	if (IsJoinedClient() || !Player) return FText::GetEmpty();
	ActionDone = 0;
	ON_SCOPE_EXIT { OutDone = ActionDone; };
	TGuardValue<TWeakObjectPtr<AFGCharacterPlayer>> Acting(ActingPlayer, Player);
	switch (Action)
	{
	case EPTAction::CompleteMilestone: return CompleteCurrentMilestone();
	case EPTAction::AllMilestones: return UnlockAllMilestones();
	case EPTAction::AllResearch: return UnlockAllResearch();
	case EPTAction::AllAlternates: return UnlockAllAlternates();
	case EPTAction::AllAwesomeShop: return UnlockAllAwesomeShop();
	case EPTAction::BlueprintDesigners: return UnlockBlueprintDesigners();
	case EPTAction::UnlockSchematic: return (Class && Class->IsChildOf(UFGSchematic::StaticClass())) ? UnlockSchematic(Class) : FText::GetEmpty();
	case EPTAction::UnresearchSchematic: return (Class && Class->IsChildOf(UFGSchematic::StaticClass())) ? UnresearchSchematic(Class) : FText::GetEmpty();
	case EPTAction::UnlockResearchTree: return (Class && Class->IsChildOf(UFGResearchTree::StaticClass())) ? UnlockResearchTree(Class) : FText::GetEmpty();
	case EPTAction::GiveItem: return (Class && Class->IsChildOf(UFGItemDescriptor::StaticClass())) ? GiveItem(Class, FMath::Clamp(Amount, 1, 100000)) : FText::GetEmpty();
	case EPTAction::AddInventorySlots: return AddInventorySlots(FMath::Clamp(Amount, 1, 500));
	case EPTAction::ClearFillTrash: ClearInfAll(); ActionDone = 1; return FText::GetEmpty();
	case EPTAction::ReloadBlueprints: return ReloadBlueprints();
	case EPTAction::ClearInventory: return ClearInventory();
	case EPTAction::Heal: HealActingPlayer(); return FText::GetEmpty();
	default: return FText::GetEmpty();
	}
}
