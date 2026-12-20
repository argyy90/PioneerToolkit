#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "PTPlayerListData.generated.h"

class APlayerState;

/** How a player is doing right now (sent as a number, kept stable: client and server must agree) */
enum class EPTPlayerListState : uint8
{
	Ok = 0,
	Dead = 1,
	Vehicle = 2,    // drives / sits in a vehicle or a train
	Hypertube = 3,
	Flying = 4,     // the toolkit's fly (or the game's cheat fly)
	Away = 5,       // no character right now (respawning, loading)
};

/**
 * Player list (2.0.1): what the server knows about one player and a joined client can not see itself
 * (far away players are not loaded on a client). Built where the world is owned (host, dedicated server) and sent to a
 * joined client while its "Players" window is open (UPTRemoteCallObject::Client_PlayerList). Names, colors, ping and
 * the admin flag the client reads from the player states itself.
 */
USTRUCT()
struct PIONEERTOOLKIT_API FPTPlayerListEntry
{
	GENERATED_BODY()
	UPROPERTY() TObjectPtr<APlayerState> Player = nullptr;
	/** where the player (or their vehicle) is; only valid with bHasLocation */
	UPROPERTY() FVector_NetQuantize Location = FVector::ZeroVector;
	UPROPERTY() bool bHasLocation = false;
	/** 0..100 */
	UPROPERTY() uint8 HealthPct = 0;
	/** EPTPlayerListState */
	UPROPERTY() uint8 State = 0;
	/** seconds since the player joined (the host: since the world was loaded); -1 = not known */
	UPROPERTY() int32 OnlineSeconds = -1;
	/** the host of a listen server (plays on the server's machine) */
	UPROPERTY() bool bHost = false;
};
