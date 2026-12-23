#include "PTRemoteCallObject.h"
#include "PTCompat.h"
#include "PTGameAccess.h"
#include "PTLog.h"
#include "PTIrisWings.h"
#include "PTPlayerModel.h"
#include "FGCharacterMovementComponent.h"
#include "FGCharacterPlayer.h"
#include "FGPlayerController.h"
#include "FGPlayerState.h"
#include "PTSubsystem.h"
#include "Subsystem/SubsystemActorManager.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Net/UnrealNetwork.h"
#include "PTNodeUpgrade.h"
#include "FGInventoryComponent.h"
#include "Resources/FGItemDescriptor.h"
#include "PTNodeUpgradeUI.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "PTMassUpgrade.h"
#include "PTServerState.h"
#include "GameFramework/PlayerState.h"
#include "PTMassUpgradeUI.h"
#include "Buildables/FGBuildable.h"
#include "FGRecipe.h"
#include "EngineUtils.h"
#include "PTActivity.h"

static APTSubsystem* PT_HostSubsystem(const UObject* Context);

void UPTRemoteCallObject::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UPTRemoteCallObject, DummyReplicatedField);
}

void UPTRemoteCallObject::BeginDestroy()
{
	StopKeepTimer();
	Super::BeginDestroy();
}

uint8 UPTRemoteCallObject::LocalPlayerFlags = 0;

FPTHoverpack UPTRemoteCallObject::LocalHoverpack;

const AController* UPTRemoteCallObject::FindPlayer(const AActor* Actor)
{
	const APawn* Pawn = Cast<APawn>(Actor);
	for (int32 i = 0; !Pawn && Actor && i < 4; ++i)
	{
		Pawn = Actor->GetInstigator();
		Actor = Actor->GetOwner();
		if (!Pawn) Pawn = Cast<APawn>(Actor);
	}
	return Pawn ? Pawn->GetController() : nullptr;
}

bool UPTRemoteCallObject::GetHoverpack(const AActor* Actor, FPTHoverpack& Out)
{
	if (PTCompat::IsOff(EPTCompat::Hoverpack) || !HasPlayerFlag(Actor, EPTPlayerFlag::Hoverpack)) return false;
	const AController* Controller = FindPlayer(Actor);
	if (Controller->IsLocalController()) { Out = LocalHoverpack; return true; }
	AFGPlayerController* PC = Cast<AFGPlayerController>(const_cast<AController*>(Controller));
	const UPTRemoteCallObject* Rco = PC ? PC->GetRemoteCallObjectOfClass<UPTRemoteCallObject>() : nullptr;
	if (!Rco) return false;
	Out = Rco->Hoverpack;
	return true;
}

void UPTRemoteCallObject::Server_SetHoverpack_Implementation(float Speed, float SprintSpeed, float Acceleration, float Friction, float VerticalFriction, float SearchRadius)
{
	if (!CanUse()) return;
	FPTHoverpack Values;
	Values.Speed = Speed;
	Values.SprintSpeed = SprintSpeed;
	Values.Acceleration = Acceleration;
	Values.Friction = Friction;
	Values.VerticalFriction = VerticalFriction;
	Values.SearchRadius = SearchRadius;
	Hoverpack = Values.Sanitized(); // broken values of a modified client
	if (!(PlayerFlags & EPTPlayerFlag::Hoverpack)) return; // applied when the switch is turned on
	if (APTSubsystem* Host = PT_HostSubsystem(this)) Host->ApplyHoverpack();
}

bool UPTRemoteCallObject::HasPlayerFlag(const AActor* Actor, uint8 Flag)
{
	const AController* Controller = FindPlayer(Actor);
	if (!Controller) return false;
	if (Controller->IsLocalController()) return (LocalPlayerFlags & Flag) != 0;
	AFGPlayerController* PC = Cast<AFGPlayerController>(const_cast<AController*>(Controller));
	const UPTRemoteCallObject* Rco = PC ? PC->GetRemoteCallObjectOfClass<UPTRemoteCallObject>() : nullptr;
	if (!Rco || (Rco->PlayerFlags & Flag) == 0) return false;
	// admin panel: a cheat the host forbids for joined players does nothing, even if the client still sends it
	const APTServerState* State = APTServerState::Get(Rco);
	return !State || Rco->IsServerAdminPlayer() || (PTPerm::DeniedPlayerFlags(State->ClientDenied) & Flag) == 0;
}

void UPTRemoteCallObject::Server_SetPlayerFlags_Implementation(uint8 Flags)
{
	if (!CanUse()) return;
	const uint8 Changed = PlayerFlags ^ Flags;
	PlayerFlags = Flags;
	for (int32 Bit = 0; Bit < 5; ++Bit) // HoverpackNoDrift is no switch of its own
	{
		if (Changed & (1 << Bit)) PTActivity::Add(EPTActivity::Toolkit, ActivityName(), (uint8)(EPTActivityTool::FlagBase + Bit), (Flags & (1 << Bit)) ? 1 : 2);
	}
	UE_LOG(LogPioneerToolkit, Display, TEXT("Multiplayer: %s player cheats 0x%02x"), *GetNameSafe(GetOwnerPlayerCharacter()), Flags);
	if (Changed & EPTPlayerFlag::Hoverpack)
	{
		UWorld* World = GetWorld();
		USubsystemActorManager* Manager = World ? World->GetSubsystem<USubsystemActorManager>() : nullptr;
		if (APTSubsystem* Host = Manager ? Manager->GetSubsystemActor<APTSubsystem>() : nullptr) Host->ApplyHoverpack();
	}
}

bool UPTRemoteCallObject::CanUse() const
{
	return true; // installed on the server = everyone may use it
}

bool UPTRemoteCallObject::IsServerAdminPlayer() const
{
	// only on a dedicated server: there the game's server admins are the "host" of the admin panel
	if (!IsRunningDedicatedServer()) return false;
	const AFGPlayerController* PC = const_cast<UPTRemoteCallObject*>(this)->GetOwnerPlayerController();
	const AFGPlayerState* PS = PC ? PC->GetPlayerState<AFGPlayerState>() : nullptr;
	return PS && PS->IsServerAdmin();
}

bool UPTRemoteCallObject::CanUse(EPTPerm Perm) const
{
	if (!CanUse()) return false;
	if (IsServerAdminPlayer()) return true;
	const APTServerState* State = APTServerState::Get(this);
	const bool bAllowed = !State || (State->ClientDenied & PTPerm::Bit(Perm)) == 0;
	if (!bAllowed) UE_LOG(LogPioneerToolkit, Display, TEXT("Multiplayer: %s may not use option %d (admin panel)"), *GetNameSafe(const_cast<UPTRemoteCallObject*>(this)->GetOwnerPlayerCharacter()), (int32)Perm);
	return bAllowed;
}

void UPTRemoteCallObject::Server_SetClientDenied_Implementation(uint64 Denied)
{
	if (!IsServerAdminPlayer()) return; // the host changes it directly; other players may not
	PTActivity::FScopedAdmin Admin(ActivityName());
	if (APTSubsystem* Host = PT_HostSubsystem(this)) Host->SetClientDenied(Denied);
	UE_LOG(LogPioneerToolkit, Display, TEXT("Multiplayer: admin %s changed the client permissions"), *GetNameSafe(GetOwnerPlayerCharacter()));
}

void UPTRemoteCallObject::Server_SetClientAllowed_Implementation(uint8 Perm, bool bAllowed)
{
	if (!IsServerAdminPlayer() || Perm >= (uint8)EPTPerm::Count) return;
	PTActivity::FScopedAdmin Admin(ActivityName());
	if (APTSubsystem* Host = PT_HostSubsystem(this)) Host->SetClientAllowed((EPTPerm)Perm, bAllowed);
	UE_LOG(LogPioneerToolkit, Display, TEXT("Multiplayer: admin %s set option %d to %s"), *GetNameSafe(GetOwnerPlayerCharacter()), (int32)Perm, bAllowed ? TEXT("allowed") : TEXT("only admins"));
}

void UPTRemoteCallObject::EnforcePermsForAll(const UObject* WorldContext)
{
	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World) return;
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		AFGPlayerController* PC = Cast<AFGPlayerController>(It->Get());
		if (!PC || PC->IsLocalController()) continue; // the host itself is never limited
		if (UPTRemoteCallObject* Rco = PC->GetRemoteCallObjectOfClass<UPTRemoteCallObject>()) Rco->EnforcePerms();
	}
}

void UPTRemoteCallObject::EnforcePerms()
{
	TGuardValue<bool> Enforcing(bEnforcing, true);
	if (bWantFly && !CanUse(EPTPerm::Fly)) Server_SetFly_Implementation(false, 0.f, 0.f);
	if (bWantNoCollision && !CanUse(EPTPerm::NoClip)) Server_SetCollision_Implementation(true);
	if (bWantGod && !CanUse(EPTPerm::Invincible))
	{
		AFGPlayerController* PC = GetOwnerPlayerController();
		if (AFGPlayerState* PS = PC ? PC->GetPlayerState<AFGPlayerState>() : nullptr) PS->SetGodMode(false);
	}
	if (PlayerFlags & EPTPlayerFlag::Hoverpack)
	{
		if (APTSubsystem* Host = PT_HostSubsystem(this)) Host->ApplyHoverpack();
	}
	if (bHasLook) ApplyLook();
}

void UPTRemoteCallObject::ApplyFlySpeeds(UFGCharacterMovementComponent* Move, float Speed, float SprintSpeed)
{
	if (!Move) return;
	if (!FMath::IsFinite(Speed)) Speed = 100.f; // a broken value (e.g. from a modified client)
	if (!FMath::IsFinite(SprintSpeed)) SprintSpeed = Speed;
	Speed = FMath::Clamp(Speed, 100.f, 1000000.f);
	SprintSpeed = FMath::Clamp(SprintSpeed, Speed, 1000000.f);
	Move->MaxFlySpeed = Speed;
	Move->BrakingDecelerationFlying = Speed * 4.f;
	FPTGameAccess::SetFlySpeeds(Move, SprintSpeed, Speed, SprintSpeed);
}

void UPTRemoteCallObject::StartKeepTimer()
{
	UWorld* World = GetWorld();
	if (!World || World->GetTimerManager().IsTimerActive(KeepTimer)) return;
	TWeakObjectPtr<UPTRemoteCallObject> WeakSelf = this;
	World->GetTimerManager().SetTimer(KeepTimer, [WeakSelf]() { if (UPTRemoteCallObject* Self = WeakSelf.Get()) Self->KeepFlyApplied(); }, 0.2f, true);
}

void UPTRemoteCallObject::StopKeepTimer()
{
	if (!KeepTimer.IsValid()) return;
	if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(KeepTimer);
	KeepTimer.Invalidate();
}

void UPTRemoteCallObject::KeepFlyApplied()
{
	AFGCharacterPlayer* Player = GetOwnerPlayerCharacter();
	UFGCharacterMovementComponent* Move = Player ? Player->GetFGMovementComponent() : nullptr;
	if (!Move) return; // no pawn right now (respawn, vehicle): try again next time
	if (!bWantFly) { StopKeepTimer(); return; }
	ApplyFlySpeeds(Move, WantSpeed, WantSprint); // a few float writes: just set them again
	const bool bCollision = !(bWantNoCollision && Move->MovementMode == MOVE_Flying);
	if (Player->GetActorEnableCollision() != bCollision) Player->SetActorEnableCollision(bCollision);
}

void UPTRemoteCallObject::Server_SetFly_Implementation(bool bFly, float Speed, float SprintSpeed)
{
	AFGCharacterPlayer* Player = GetOwnerPlayerCharacter();
	UFGCharacterMovementComponent* Move = Player ? Player->GetFGMovementComponent() : nullptr;
	const bool bWasFlying = bWantFly;
	if (!bFly)
	{
		// the wish is gone even without a pawn right now (respawn, vehicle): the keep timer must not fly on with it
		bWantFly = false;
		bWantNoCollision = false;
		StopKeepTimer();
	}
	if (!Move || !CanUse() || (bFly && !(bEnforcing ? CanUse(EPTPerm::Fly) : Allowed(EPTPerm::Fly)))) return; // landing always works
	bWantFly = bFly;
	if (bFly)
	{
		WantSpeed = Speed;
		WantSprint = SprintSpeed;
		// what the engine's "fly" cheat does on the server; the game's own Server_CheatFly refuses without cheats
		Move->bCheatFlying = true;
		Move->SetMovementMode(MOVE_Flying);
		ApplyFlySpeeds(Move, Speed, SprintSpeed);
		Player->ClientCheatFly();
		StartKeepTimer();
	}
	else
	{
		bWantNoCollision = false;
		StopKeepTimer();
		Move->bCheatFlying = false;
		Move->SetMovementMode(MOVE_Falling);
		Player->SetActorEnableCollision(true);
		Player->ClientCheatWalk();
	}
	UE_LOG(LogPioneerToolkit, Display, TEXT("Multiplayer: %s fly %s"), *GetNameSafe(Player), bFly ? TEXT("on") : TEXT("off"));
	if (!bEnforcing && bWasFlying != bFly) PTActivity::Add(EPTActivity::Toolkit, ActivityName(), EPTActivityTool::Fly, bFly ? 1 : 2);
}

void UPTRemoteCallObject::Server_SetFlySpeed_Implementation(float Speed, float SprintSpeed)
{
	if (!CanUse(EPTPerm::Fly)) return;
	WantSpeed = Speed;
	WantSprint = SprintSpeed;
	AFGCharacterPlayer* Player = GetOwnerPlayerCharacter();
	if (Player) ApplyFlySpeeds(Player->GetFGMovementComponent(), Speed, SprintSpeed);
}

void UPTRemoteCallObject::Server_SetCollision_Implementation(bool bEnable)
{
	if (!CanUse() || (!bEnable && !(bEnforcing ? CanUse(EPTPerm::NoClip) : Allowed(EPTPerm::NoClip)))) return; // collision back always works
	const bool bWasNoCollision = bWantNoCollision;
	// the client asks for no collision only while it flies. Not checked against the server's movement mode here:
	// the server can still be "walking" for a moment (older client moves), that refused no clip before.
	bWantNoCollision = !bEnable;
	if (AFGCharacterPlayer* Player = GetOwnerPlayerCharacter())
	{
		if (Player->GetActorEnableCollision() != bEnable) Player->SetActorEnableCollision(bEnable);
	}
	if (bWantNoCollision) StartKeepTimer();
	if (!bEnforcing && bWasNoCollision != bWantNoCollision) PTActivity::Add(EPTActivity::Toolkit, ActivityName(), EPTActivityTool::NoClip, bWantNoCollision ? 1 : 2);
	UE_LOG(LogPioneerToolkit, Display, TEXT("Multiplayer: no clip %s"), bEnable ? TEXT("off") : TEXT("on"));
}

void UPTRemoteCallObject::Server_SetGlobal_Implementation(uint8 Key, float Value)
{
	if (!FMath::IsFinite(Value)) return; // a broken value (e.g. from a modified client) is ignored
	EPTPerm Perm = EPTPerm::Count;
	if (!CanUse() || (PTPerm::ForGlobal(Key, Perm) && !Allowed(Perm))) return;
	UWorld* World = GetWorld();
	USubsystemActorManager* Manager = World ? World->GetSubsystem<USubsystemActorManager>() : nullptr;
	APTSubsystem* Host = Manager ? Manager->GetSubsystemActor<APTSubsystem>() : nullptr;
	if (!Host) return;
	UE_LOG(LogPioneerToolkit, Display, TEXT("Multiplayer: %s sets %d = %.2f"), *GetNameSafe(GetOwnerPlayerCharacter()), Key, Value);
	Host->SetGlobalFromClient((EPTGlobal)Key, Value);
	PTActivity::AddGlobal(ActivityName(), Key, Value);
}

void UPTRemoteCallObject::Server_Action_Implementation(uint8 Action, UClass* Class, int32 Amount)
{
	EPTPerm Perm = EPTPerm::Count;
	if (!CanUse() || (PTPerm::ForAction(Action, Perm) && !Allowed(Perm))) return;
	// the mass upgrade tool as an item: only for who may use mass upgrade (admin panel)
	if (Class && Class->IsChildOf(UPTUpgradeToolDescriptor::StaticClass()) && !Allowed(EPTPerm::MassUpgrade)) return;
	UWorld* World = GetWorld();
	USubsystemActorManager* Manager = World ? World->GetSubsystem<USubsystemActorManager>() : nullptr;
	APTSubsystem* Host = Manager ? Manager->GetSubsystemActor<APTSubsystem>() : nullptr;
	if (!Host) return; // no toolkit in this world
	int32 Done = 0;
	const FText Result = Host->DoActionForClient((EPTAction)Action, Class, Amount, GetOwnerPlayerCharacter(), Done);
	if (Done > 0) PTActivity::AddAction(ActivityName(), Action, Class, Done); // only what really happened
	UE_LOG(LogPioneerToolkit, Display, TEXT("Multiplayer: %s action %d (%s, %d): %s"), *GetNameSafe(GetOwnerPlayerCharacter()), Action, *GetNameSafe(Class), Amount, *Result.ToString());
}

void UPTRemoteCallObject::Server_NodePreview_Implementation(AFGResourceNode* Node)
{
	if (!CanUse(EPTPerm::NodeUpgrade)) return;
	if (const APTSubsystem* Host = PT_HostSubsystem(this); Host && !Host->GetNodeUpgradeEnabled()) return; // the host turned it off
	APTNodeUpgradeSubsystem* Sub = APTNodeUpgradeSubsystem::Get(this);
	FPTNodePreview Preview = Sub && IsValid(Node) ? Sub->MakePreview(Node, GetOwnerPlayerCharacter()) : FPTNodePreview();
	TArray<uint8> Data;
	FMemoryWriter Writer(Data);
	Preview.Serialize(Writer);
	Client_NodePreview(Node, Data);
}

void UPTRemoteCallObject::Server_NodeChange_Implementation(AFGResourceNode* Node, bool bUp)
{
	if (!Allowed(EPTPerm::NodeUpgrade)) return;
	if (const APTSubsystem* Host = PT_HostSubsystem(this); Host && !Host->GetNodeUpgradeEnabled()) return;
	APTNodeUpgradeSubsystem* Sub = APTNodeUpgradeSubsystem::Get(this);
	AFGCharacterPlayer* Player = GetOwnerPlayerCharacter();
	if (!Sub || !IsValid(Node) || !Player) return;
	const EPTNodeResult Result = bUp ? Sub->Upgrade(Node, Player) : Sub->Downgrade(Node, Player);
	UE_LOG(LogPioneerToolkit, Display, TEXT("Multiplayer: %s node %s %s -> result %d"), *GetNameSafe(Player), *Node->GetName(), bUp ? TEXT("up") : TEXT("down"), (int32)Result);
	Client_NodeResult(Node, (uint8)Result, bUp, (uint8)Node->GetResourcePurity());
	if (Result == EPTNodeResult::Done) PTActivity::Add(EPTActivity::Toolkit, ActivityName(), EPTActivityTool::NodeUpgrade, bUp ? 1 : 2, PTActivity::ClassText(Node->GetResourceClass()));
	Server_NodePreview_Implementation(Node); // the new state for the window
}

void UPTRemoteCallObject::Client_NodePreview_Implementation(AFGResourceNode* Node, const TArray<uint8>& Data)
{
	FPTNodePreview Preview;
	FMemoryReader Reader(Data);
	Preview.Serialize(Reader);
	if (Reader.IsError()) Preview = FPTNodePreview();
	UPTNodeUpgradeWindow::ReceivePreview(Node, Preview);
}

void UPTRemoteCallObject::Client_NodeResult_Implementation(AFGResourceNode* Node, uint8 Result, bool bUp, uint8 NewPurity)
{
	UPTNodeUpgradeWindow::ReceiveResult(Node, (EPTNodeResult)Result, bUp, (EResourcePurity)FMath::Min<uint8>(NewPurity, (uint8)RP_MAX));
}

static APTSubsystem* PT_HostSubsystem(const UObject* Context)
{
	UWorld* World = Context ? Context->GetWorld() : nullptr;
	USubsystemActorManager* Manager = World ? World->GetSubsystem<USubsystemActorManager>() : nullptr;
	return Manager ? Manager->GetSubsystemActor<APTSubsystem>() : nullptr;
}

void UPTRemoteCallObject::Server_SetInfMode_Implementation(UFGInventoryComponent* Inventory, int32 Slot, uint8 Mode)
{
	APTSubsystem* Host = PT_HostSubsystem(this);
	if (!CanUse() || !Host || !IsValid(Inventory) || !Inventory->GetOwner() || Mode > 2) return;
	if (Mode != 0 && (!Host->GetSettings().bInfButtons || !Allowed(EPTPerm::FillTrash))) return; // the host turned the buttons off (stopping still works)
	Host->SetInfMode(Inventory, Slot, (EPTInfMode)Mode);
	PTActivity::Add(EPTActivity::Toolkit, ActivityName(), EPTActivityTool::FillTrash, Mode, PTActivity::ClassText(Inventory->GetOwner()->GetClass()));
}

void UPTRemoteCallObject::Server_SetInfChosen_Implementation(UFGInventoryComponent* Inventory, int32 Slot, UClass* Item)
{
	APTSubsystem* Host = PT_HostSubsystem(this);
	if (!CanUse() || !Host || !IsValid(Inventory) || !Inventory->GetOwner()) return;
	if (Item && !Item->IsChildOf(UFGItemDescriptor::StaticClass())) return;
	if (Item && (!Host->GetSettings().bInfButtons || !CanUse(EPTPerm::FillTrash))) return;
	Host->SetInfChosen(Inventory, Slot, TSubclassOf<UFGItemDescriptor>(Item));
}

void UPTRemoteCallObject::Server_MassUpgrade_Implementation(AFGBuildable* Start, bool bCross, const TArray<FString>& Keys, const TArray<TSubclassOf<UFGRecipe>>& Recipes)
{
	AFGCharacterPlayer* Player = GetOwnerPlayerCharacter();
	// refused: the window gets an answer too instead of waiting for nothing
	if (!Allowed(EPTPerm::MassUpgrade)) { Client_MassResult(NSLOCTEXT("PioneerToolkit", "PermDeniedTitle", "Turned off by the host"), true); return; }
	if (!IsValid(Start) || !Player || Keys.Num() != Recipes.Num() || Keys.Num() > 64) { Client_MassResult(NSLOCTEXT("PioneerToolkit", "T_Not_available", "Not available"), true); return; }
	FPTMassScan MassScan;
	PTMassUpgrade::Scan(Start, bCross, MassScan);
	for (FPTMassGroup& G : MassScan.Groups)
	{
		const int32 i = Keys.IndexOfByKey(G.Key);
		G.bInclude = i != INDEX_NONE;
		G.Target = i != INDEX_NONE ? G.Targets.IndexOfByKey(Recipes[i]) : INDEX_NONE;
	}
	bool bError = true;
	const FText Line = PTMassUpgrade::Execute(MassScan, Player, bError);
	UE_LOG(LogPioneerToolkit, Display, TEXT("Multiplayer: %s mass upgrade from %s: %s"), *GetNameSafe(Player), *Start->GetName(), *Line.ToString());
	if (!bError) PTActivity::Add(EPTActivity::Toolkit, ActivityName(), EPTActivityTool::MassUpgrade, 0, Line.ToString());
	Client_MassResult(Line, bError);
}

void UPTRemoteCallObject::Client_MassResult_Implementation(const FText& Line, bool bError)
{
	UPTMassUpgradeWindow::ReceiveResult(Line, bError);
}

void UPTRemoteCallObject::Server_RequestItemList_Implementation()
{
	if (!CanUse() || bItemListSent) return; // once per player
	bItemListSent = true;
	TArray<FString> All;
	APTSubsystem::CollectGivableItemPaths(All);
	constexpr int32 Part = 100;
	for (int32 Start = 0; Start < All.Num() || Start == 0; Start += Part)
	{
		const int32 Num = FMath::Clamp(All.Num() - Start, 0, Part);
		TArray<FString> Chunk(All.GetData() + Start, Num);
		Client_ItemPaths(Chunk, Start + Part >= All.Num());
	}
	UE_LOG(LogPioneerToolkit, Display, TEXT("Multiplayer: %d item paths sent to %s"), All.Num(), *GetNameSafe(GetOwnerPlayerCharacter()));
}

void UPTRemoteCallObject::Client_ItemPaths_Implementation(const TArray<FString>& Paths, bool bLast)
{
	if (APTSubsystem* Sub = PT_HostSubsystem(this)) Sub->ReceiveItemPaths(Paths, bLast);
}

void UPTRemoteCallObject::Server_SetLook_Implementation(int8 Model, bool bPioneerMask, uint8 HiddenSlots, uint8 Wings)
{
	AFGPlayerController* PC = GetOwnerPlayerController();
	APTServerState* State = APTServerState::Get(this);
	if (!PC || !PC->PlayerState || !State) return;
	RawModel = (int8)FMath::Clamp<int32>(Model, -1, PTPlayerModel::NumModels - 1);
	bRawPioneerMask = bPioneerMask;
	RawHiddenSlots = (uint8)(HiddenSlots & 7);
	RawWings = PTIrisWings::Clamp(Wings);
	bHasLook = true;
	ApplyLook();
}

void UPTRemoteCallObject::ApplyLook()
{
	AFGPlayerController* PC = GetOwnerPlayerController();
	APTServerState* State = APTServerState::Get(this);
	if (!PC || !PC->PlayerState || !State) return;
	// what the admin panel forbids, the others see as the game's default (the player still sees his own choice)
	const bool bModel = CanUse(EPTPerm::IrisModel);
	State->SetLook(PC->PlayerState, bModel ? RawModel : (int8)-1, bRawPioneerMask && CanUse(EPTPerm::IrisMask),
		CanUse(EPTPerm::IrisHideEquipment) ? RawHiddenSlots : (uint8)0, CanUse(EPTPerm::IrisWings) ? RawWings : (uint8)0);
}

void UPTRemoteCallObject::Server_SetGod_Implementation(bool bGod)
{
	AFGPlayerController* PC = GetOwnerPlayerController();
	AFGPlayerState* PS = PC ? PC->GetPlayerState<AFGPlayerState>() : nullptr;
	if (!PS || !CanUse() || (bGod && !Allowed(EPTPerm::Invincible))) return;
	if (bWantGod != bGod) PTActivity::Add(EPTActivity::Toolkit, ActivityName(), EPTActivityTool::Invincible, bGod ? 1 : 2);
	bWantGod = bGod;
	PS->SetGodMode(bGod);
	UE_LOG(LogPioneerToolkit, Display, TEXT("Multiplayer: %s invincible %s"), *GetNameSafe(PS), bGod ? TEXT("on") : TEXT("off"));
}

void UPTRemoteCallObject::Server_Teleport_Implementation(FVector Location, float Yaw)
{
	AFGCharacterPlayer* Player = GetOwnerPlayerCharacter();
	if (!Player || !Allowed(EPTPerm::Teleport)) return;
	// a broken place (e.g. from a modified client) is ignored: NaN or far outside the world would break the character
	if (Location.ContainsNaN() || !FMath::IsFinite(Yaw) || Location.GetAbsMax() > 2000000.0) return; // 20 km, the map is about 7.5 km from the middle
	if (Player->TeleportTo(Location, FRotator(0.f, Yaw, 0.f), false, true))
	{
		PTActivity::Add(EPTActivity::Toolkit, ActivityName(), EPTActivityTool::Teleport, 0,
			FString::Printf(TEXT("%.0f, %.0f, %.0f m"), Location.X / 100.0, Location.Y / 100.0, Location.Z / 100.0));
		if (UCharacterMovementComponent* Move = Player->GetCharacterMovement()) Move->StopMovementImmediately();
		UE_LOG(LogPioneerToolkit, Display, TEXT("Multiplayer: teleported %s to %s"), *GetNameSafe(Player), *Location.ToCompactString());
	}
}
