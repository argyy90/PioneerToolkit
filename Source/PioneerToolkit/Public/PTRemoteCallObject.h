#pragma once

#include "CoreMinimal.h"
#include "FGRemoteCallObject.h"
#include "PTRemoteCallObject.generated.h"

/**
 * Multiplayer bridge: a joined client asks the server to do something for its own player.
 * The game creates one per player controller, but only on a server that has Pioneer Toolkit installed,
 * so "no RCO on the client" means "the server does not have the toolkit" (then nothing world-changing works).
 * Rule (alex, 18.12.2026): mod installed on the server = every player may use it. A later "owner only" option
 * would be checked in one place: CanUse().
 */
UCLASS(NotBlueprintable)
class PIONEERTOOLKIT_API UPTRemoteCallObject : public UFGRemoteCallObject
{
	GENERATED_BODY()
public:
	/** Fly on/off for the owning player, with the fly speeds of the client (cm/s), so server and client move alike. */
	UFUNCTION(Server, Reliable)
	void Server_SetFly(bool bFly, float Speed, float SprintSpeed);

	/** Fly speeds only (preset changed or the game reset them). */
	UFUNCTION(Server, Reliable)
	void Server_SetFlySpeed(float Speed, float SprintSpeed);

	/** No clip: collision of the owning player on the server. */
	UFUNCTION(Server, Reliable)
	void Server_SetCollision(bool bEnable);

	/** Teleports the owning player. */
	UFUNCTION(Server, Reliable)
	void Server_Teleport(FVector Location, float Yaw);

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginDestroy() override;

	/** Applies the fly speeds to a movement component (client and server use the same numbers). */
	static void ApplyFlySpeeds(class UFGCharacterMovementComponent* Move, float Speed, float SprintSpeed);

private:
	/** The one place that decides whether this player may use the toolkit on this server. */
	bool CanUse() const;

	/** Server: keeps fly speeds and collision applied while this player flies. The game resets them (mode changes,
	 *  older client moves arriving after Server_SetFly), and different numbers on server and client = the server keeps
	 *  pulling the player back (lag while flying). */
	void KeepFlyApplied();
	void StartKeepTimer();
	void StopKeepTimer();

	bool bWantFly = false;
	bool bWantNoCollision = false;
	float WantSpeed = 0.f;
	float WantSprint = 0.f;
	FTimerHandle KeepTimer;

	/** Needed for the RCO to replicate (same as SML's own RCO). */
	UPROPERTY(Replicated)
	int32 DummyReplicatedField = 0;
};
