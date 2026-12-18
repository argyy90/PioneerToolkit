#pragma once

#include "CoreMinimal.h"
#include "Subsystem/ModSubsystem.h"
#include "PTWorldSettings.h"
#include "PTServerState.generated.h"

class UFGInventoryComponent;

/** One fill / trash job of the host, for the clients' buttons and list */
USTRUCT()
struct PIONEERTOOLKIT_API FPTInfNet
{
	GENERATED_BODY()
	UPROPERTY() TObjectPtr<AActor> Building = nullptr;
	UPROPERTY() TObjectPtr<UFGInventoryComponent> Inventory = nullptr;
	UPROPERTY() int32 Slot = -1;
	UPROPERTY() uint8 Mode = 0;
	UPROPERTY() TObjectPtr<UClass> Item = nullptr;
	UPROPERTY() bool bChosen = false;
};

/**
 * Multiplayer: the world-wide toolkit settings of the server (host), sent to every client.
 * The host writes them (APTSubsystem::PushServerState), joined clients read them for the menu and for what
 * only shows on their screen (weather, research times in the MAM). Changes from a client go through
 * UPTRemoteCallObject::Server_SetGlobal to the host, never in here directly.
 */
UCLASS()
class PIONEERTOOLKIT_API APTServerState : public AModSubsystem
{
	GENERATED_BODY()
public:
	APTServerState();
	static APTServerState* Get(const UObject* WorldContext);
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(Replicated) bool bGameSpeedActive = false;
	UPROPERTY(Replicated) float GameSpeed = 2.f;
	UPROPERTY(Replicated) int32 ForcedWeather = 0;
	UPROPERTY(Replicated) bool bTimeOfDayPaused = false;
	UPROPERTY(Replicated) bool bNoResearchTime = false;
	UPROPERTY(Replicated) float HardDriveTime = -1.f;
	UPROPERTY(Replicated) FPTWorldSettings World;
	/** fill / trash jobs of the host (InfRevision counts their changes) */
	UPROPERTY(Replicated) TArray<FPTInfNet> Inf;
	UPROPERTY(Replicated) int32 InfRevision = 0;
	/** Counts up with every change (clients react once per change) */
	UPROPERTY(Replicated) int32 Revision = 0;
};
