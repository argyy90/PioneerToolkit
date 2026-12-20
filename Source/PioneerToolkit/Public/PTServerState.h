#pragma once

#include "CoreMinimal.h"
#include "Subsystem/ModSubsystem.h"
#include "PTWorldSettings.h"
#include "PTServerState.generated.h"

class UFGInventoryComponent;
class APlayerState;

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
/** The Iris look of one player (model, pioneer mask, hidden equipment), so the others can show it too */
USTRUCT()
struct PIONEERTOOLKIT_API FPTPlayerLook
{
	GENERATED_BODY()
	UPROPERTY() TObjectPtr<APlayerState> Player = nullptr;
	UPROPERTY() int8 Model = -1;
	UPROPERTY() bool bPioneerMask = false;
	UPROPERTY() uint8 HiddenSlots = 0;
	/** Iris wings while a jetpack / hoverpack is on: 0 off, 1 angel, 2 devil */
	UPROPERTY() uint8 Wings = 0;
};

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
	/** the Iris look of every player who changed it (host only writes, SetLook) */
	UPROPERTY(Replicated) TArray<FPTPlayerLook> Looks;
	void SetLook(APlayerState* Player, int8 Model, bool bPioneerMask, uint8 HiddenSlots, uint8 Wings);
	const FPTPlayerLook* FindLook(const APlayerState* Player) const;
	/** Counts up with every change (clients react once per change) */
	UPROPERTY(Replicated) int32 Revision = 0;
	// the server is a dedicated server (no host player): set in BeginPlay, not in the constructor, so it differs
	// from the class default and really gets sent
	UPROPERTY(Replicated) bool bDedicatedServer = false;
	/** admin panel: EPTPerm bits joined clients may not use (the host's / server's FPTSettings::ClientDenied) */
	UPROPERTY(Replicated) uint64 ClientDenied = 0;
	virtual void BeginPlay() override;
};
