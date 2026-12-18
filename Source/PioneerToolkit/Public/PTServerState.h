#pragma once

#include "CoreMinimal.h"
#include "Subsystem/ModSubsystem.h"
#include "PTWorldSettings.h"
#include "PTServerState.generated.h"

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
	/** Counts up with every change (clients react once per change) */
	UPROPERTY(Replicated) int32 Revision = 0;
};
