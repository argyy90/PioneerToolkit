#pragma once

#include "CoreMinimal.h"
#include "Templates/SubclassOf.h"
#include "PTInspectData.generated.h"

class UFGItemDescriptor;

/** What the machine is doing (sent as a number, kept stable: client and server must agree) */
enum class EPTInspectStatus : uint8
{
	Idle = 0,
	Running = 1,
	Standby = 2,       // switched off by the player
	NoPower = 3,
	NoRecipe = 4,
	MissingInput = 5,
	OutputFull = 6,
	NoFuel = 7,
	NoSupplement = 8,  // generator without its water
};

/**
 * Machine inspect (2.0.1): the numbers of one machine that a joined client does not get from the game (clock speed,
 * efficiency, ... are only sent to a player who has the machine's window open). Read where the world is owned and sent
 * to the client while it looks at the machine (UPTRemoteCallObject::Client_Inspect).
 */
USTRUCT()
struct PIONEERTOOLKIT_API FPTInspectValues
{
	GENERATED_BODY()
	/** 0..1, < 0 = this machine has none */
	UPROPERTY() float Efficiency = -1.f;
	/** 1 = 100 %, < 0 = can not be changed */
	UPROPERTY() float Clock = -1.f;
	/** output multiplier of Somersloops, 1 = none */
	UPROPERTY() float Boost = 1.f;
	/** MW used (machines) or produced at full load (generators); < 0 = none */
	UPROPERTY() float Power = -1.f;
	/** extractors: units (m³ for fluids) per minute */
	UPROPERTY() float ExtractPerMinute = 0.f;
	/** generators: what is burned, how much per minute (m³ for fluids), and the water in m³ per minute */
	UPROPERTY() TSubclassOf<UFGItemDescriptor> Fuel;
	UPROPERTY() float FuelPerMinute = 0.f;
	UPROPERTY() float SupplementPerMinute = 0.f;
	/** EPTInspectStatus */
	UPROPERTY() uint8 Status = 0;
};
