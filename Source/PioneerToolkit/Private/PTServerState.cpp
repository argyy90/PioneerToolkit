#include "PTServerState.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "Subsystem/SubsystemActorManager.h"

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
}
