#include "PTServerState.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "PTIrisWings.h"
#include "Subsystem/SubsystemActorManager.h"
#include "GameFramework/PlayerState.h"

APTServerState::APTServerState()
{
	ReplicationPolicy = ESubsystemReplicationPolicy::SpawnOnServer_Replicate;
	bAlwaysRelevant = true; // every player needs it, wherever they are on the map
	PrimaryActorTick.bCanEverTick = false;
}

APTServerState* APTServerState::Get(const UObject* WorldContext)
{
	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	USubsystemActorManager* Manager = World ? World->GetSubsystem<USubsystemActorManager>() : nullptr;
	return Manager ? Manager->GetSubsystemActor<APTServerState>() : nullptr;
}

void APTServerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(APTServerState, bGameSpeedActive);
	DOREPLIFETIME(APTServerState, GameSpeed);
	DOREPLIFETIME(APTServerState, ForcedWeather);
	DOREPLIFETIME(APTServerState, bTimeOfDayPaused);
	DOREPLIFETIME(APTServerState, bNoResearchTime);
	DOREPLIFETIME(APTServerState, HardDriveTime);
	DOREPLIFETIME(APTServerState, World);
	DOREPLIFETIME(APTServerState, Inf);
	DOREPLIFETIME(APTServerState, InfRevision);
	DOREPLIFETIME(APTServerState, Revision);
	DOREPLIFETIME(APTServerState, Looks);
	DOREPLIFETIME(APTServerState, bDedicatedServer);
	DOREPLIFETIME(APTServerState, ClientDenied);
}

void APTServerState::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority()) bDedicatedServer = IsRunningDedicatedServer();
}

void APTServerState::SetLook(APlayerState* Player, int8 Model, bool bPioneerMask, uint8 HiddenSlots, uint8 Wings)
{
	if (!Player) return;
	Wings = PTIrisWings::Clamp(Wings);
	Looks.RemoveAll([](const FPTPlayerLook& L) { return !IsValid(L.Player); }); // players who left
	FPTPlayerLook* Found = Looks.FindByPredicate([Player](const FPTPlayerLook& L) { return L.Player == Player; });
	if (!Found) { Found = &Looks.AddDefaulted_GetRef(); Found->Player = Player; }
	Found->Model = Model;
	Found->bPioneerMask = bPioneerMask;
	Found->HiddenSlots = HiddenSlots;
	Found->Wings = Wings;
	ForceNetUpdate();
}

const FPTPlayerLook* APTServerState::FindLook(const APlayerState* Player) const
{
	return Player ? Looks.FindByPredicate([Player](const FPTPlayerLook& L) { return L.Player == Player; }) : nullptr;
}
