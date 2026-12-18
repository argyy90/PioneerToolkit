#include "PTRemoteCallObject.h"
#include "PTGameAccess.h"
#include "PTLog.h"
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

bool UPTRemoteCallObject::HasPlayerFlag(const AActor* Actor, uint8 Flag)
{
	// find the player: the actor itself, its instigator (weapons, equipment) or its owner (inventories)
	const APawn* Pawn = Cast<APawn>(Actor);
	for (int32 i = 0; !Pawn && Actor && i < 4; ++i)
	{
		Pawn = Actor->GetInstigator();
		Actor = Actor->GetOwner();
		if (!Pawn) Pawn = Cast<APawn>(Actor);
	}
	const AController* Controller = Pawn ? Pawn->GetController() : nullptr;
	if (!Controller) return false;
	if (Controller->IsLocalController()) return (LocalPlayerFlags & Flag) != 0;
	AFGPlayerController* PC = Cast<AFGPlayerController>(const_cast<AController*>(Controller));
	const UPTRemoteCallObject* Rco = PC ? PC->GetRemoteCallObjectOfClass<UPTRemoteCallObject>() : nullptr;
	return Rco && (Rco->PlayerFlags & Flag) != 0;
}

void UPTRemoteCallObject::Server_SetPlayerFlags_Implementation(uint8 Flags)
{
	if (!CanUse()) return;
	const uint8 Changed = PlayerFlags ^ Flags;
	PlayerFlags = Flags;
	UE_LOG(LogPioneerToolkit, Display, TEXT("Multiplayer: %s player cheats 0x%02x"), *GetNameSafe(GetOwnerPlayerCharacter()), Flags);
	if (Changed & EPTPlayerFlag::HoverpackRange)
	{
		UWorld* World = GetWorld();
		USubsystemActorManager* Manager = World ? World->GetSubsystem<USubsystemActorManager>() : nullptr;
		if (APTSubsystem* Host = Manager ? Manager->GetSubsystemActor<APTSubsystem>() : nullptr) Host->ApplyHoverpackRange();
	}
}

bool UPTRemoteCallObject::CanUse() const
{
	return true; // installed on the server = everyone may use it
}

void UPTRemoteCallObject::ApplyFlySpeeds(UFGCharacterMovementComponent* Move, float Speed, float SprintSpeed)
{
	if (!Move) return;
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
	if (!Move || !CanUse()) return;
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
}

void UPTRemoteCallObject::Server_SetFlySpeed_Implementation(float Speed, float SprintSpeed)
{
	if (!CanUse()) return;
	WantSpeed = Speed;
	WantSprint = SprintSpeed;
	AFGCharacterPlayer* Player = GetOwnerPlayerCharacter();
	if (Player) ApplyFlySpeeds(Player->GetFGMovementComponent(), Speed, SprintSpeed);
}

void UPTRemoteCallObject::Server_SetCollision_Implementation(bool bEnable)
{
	if (!CanUse()) return;
	// the client asks for no collision only while it flies. Not checked against the server's movement mode here:
	// the server can still be "walking" for a moment (older client moves), that refused no clip before.
	bWantNoCollision = !bEnable;
	if (AFGCharacterPlayer* Player = GetOwnerPlayerCharacter())
	{
		if (Player->GetActorEnableCollision() != bEnable) Player->SetActorEnableCollision(bEnable);
	}
	if (bWantNoCollision) StartKeepTimer();
	UE_LOG(LogPioneerToolkit, Display, TEXT("Multiplayer: no clip %s"), bEnable ? TEXT("off") : TEXT("on"));
}

void UPTRemoteCallObject::Server_SetGlobal_Implementation(uint8 Key, float Value)
{
	if (!CanUse()) return;
	UWorld* World = GetWorld();
	USubsystemActorManager* Manager = World ? World->GetSubsystem<USubsystemActorManager>() : nullptr;
	APTSubsystem* Host = Manager ? Manager->GetSubsystemActor<APTSubsystem>() : nullptr;
	if (!Host) return; // dedicated server: comes later (the toolkit is off there for now)
	UE_LOG(LogPioneerToolkit, Display, TEXT("Multiplayer: %s sets %d = %.2f"), *GetNameSafe(GetOwnerPlayerCharacter()), Key, Value);
	Host->SetGlobalFromClient((EPTGlobal)Key, Value);
}

void UPTRemoteCallObject::Server_Action_Implementation(uint8 Action, UClass* Class, int32 Amount)
{
	if (!CanUse()) return;
	UWorld* World = GetWorld();
	USubsystemActorManager* Manager = World ? World->GetSubsystem<USubsystemActorManager>() : nullptr;
	APTSubsystem* Host = Manager ? Manager->GetSubsystemActor<APTSubsystem>() : nullptr;
	if (!Host) return; // dedicated server: comes later
	const FText Result = Host->DoActionForClient((EPTAction)Action, Class, Amount, GetOwnerPlayerCharacter());
	UE_LOG(LogPioneerToolkit, Display, TEXT("Multiplayer: %s action %d (%s, %d): %s"), *GetNameSafe(GetOwnerPlayerCharacter()), Action, *GetNameSafe(Class), Amount, *Result.ToString());
}

static APTSubsystem* PT_HostSubsystem(const UObject* Context);

void UPTRemoteCallObject::Server_NodePreview_Implementation(AFGResourceNode* Node)
{
	if (!CanUse()) return;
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
	if (!CanUse()) return;
	if (const APTSubsystem* Host = PT_HostSubsystem(this); Host && !Host->GetNodeUpgradeEnabled()) return;
	APTNodeUpgradeSubsystem* Sub = APTNodeUpgradeSubsystem::Get(this);
	AFGCharacterPlayer* Player = GetOwnerPlayerCharacter();
	if (!Sub || !IsValid(Node) || !Player) return;
	const EPTNodeResult Result = bUp ? Sub->Upgrade(Node, Player) : Sub->Downgrade(Node, Player);
	UE_LOG(LogPioneerToolkit, Display, TEXT("Multiplayer: %s node %s %s -> result %d"), *GetNameSafe(Player), *Node->GetName(), bUp ? TEXT("up") : TEXT("down"), (int32)Result);
	Client_NodeResult(Node, (uint8)Result, bUp, (uint8)Node->GetResourcePurity());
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
	if (Mode != 0 && !Host->GetSettings().bInfButtons) return; // the host turned the buttons off (stopping still works)
	Host->SetInfMode(Inventory, Slot, (EPTInfMode)Mode);
}

void UPTRemoteCallObject::Server_SetInfChosen_Implementation(UFGInventoryComponent* Inventory, int32 Slot, UClass* Item)
{
	APTSubsystem* Host = PT_HostSubsystem(this);
	if (!CanUse() || !Host || !IsValid(Inventory) || !Inventory->GetOwner()) return;
	if (Item && !Item->IsChildOf(UFGItemDescriptor::StaticClass())) return;
	if (Item && !Host->GetSettings().bInfButtons) return;
	Host->SetInfChosen(Inventory, Slot, TSubclassOf<UFGItemDescriptor>(Item));
}

void UPTRemoteCallObject::Server_MassUpgrade_Implementation(AFGBuildable* Start, bool bCross, const TArray<FString>& Keys, const TArray<TSubclassOf<UFGRecipe>>& Recipes)
{
	AFGCharacterPlayer* Player = GetOwnerPlayerCharacter();
	if (!CanUse() || !IsValid(Start) || !Player || Keys.Num() != Recipes.Num() || Keys.Num() > 64) return;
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

void UPTRemoteCallObject::Server_SetLook_Implementation(int8 Model, bool bPioneerMask, uint8 HiddenSlots)
{
	AFGPlayerController* PC = GetOwnerPlayerController();
	APTServerState* State = APTServerState::Get(this);
	if (!PC || !PC->PlayerState || !State) return;
	State->SetLook(PC->PlayerState, (int8)FMath::Clamp<int32>(Model, -1, 1), bPioneerMask, (uint8)(HiddenSlots & 7));
}

void UPTRemoteCallObject::Server_SetGod_Implementation(bool bGod)
{
	AFGPlayerController* PC = GetOwnerPlayerController();
	AFGPlayerState* PS = PC ? PC->GetPlayerState<AFGPlayerState>() : nullptr;
	if (!PS || !CanUse()) return;
	PS->SetGodMode(bGod);
	UE_LOG(LogPioneerToolkit, Display, TEXT("Multiplayer: %s invincible %s"), *GetNameSafe(PS), bGod ? TEXT("on") : TEXT("off"));
}

void UPTRemoteCallObject::Server_Teleport_Implementation(FVector Location, float Yaw)
{
	AFGCharacterPlayer* Player = GetOwnerPlayerCharacter();
	if (!Player || !CanUse()) return;
	if (Player->TeleportTo(Location, FRotator(0.f, Yaw, 0.f), false, true))
	{
		if (UCharacterMovementComponent* Move = Player->GetCharacterMovement()) Move->StopMovementImmediately();
		UE_LOG(LogPioneerToolkit, Display, TEXT("Multiplayer: teleported %s to %s"), *GetNameSafe(Player), *Location.ToCompactString());
	}
}
