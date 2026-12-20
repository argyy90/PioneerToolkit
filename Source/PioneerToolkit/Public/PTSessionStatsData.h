#pragma once

#include "CoreMinimal.h"
#include "PTSessionStatsData.generated.h"

/** One line of a statistics list: an item (production) or a building class (building) and how many */
USTRUCT()
struct PIONEERTOOLKIT_API FPTStatCount
{
	GENERATED_BODY()
	UPROPERTY() TObjectPtr<UClass> Class = nullptr;
	UPROPERTY() int64 Count = 0;
};

/**
 * Session statistics (2.0.1): the numbers of the game's own statistics (AFGStatisticsSubsystem, server only) and the
 * sink, either for "this session" (difference to the baseline taken when the save was loaded / the player joined)
 * or for the whole save. Built on the machine that owns the world (single player, host, dedicated server) and sent
 * to a joined client (UPTRemoteCallObject::Client_SessionStats). Lists are sorted, biggest first, and cut to
 * PTSessionStats::MaxListEntries so the message stays small.
 */
USTRUCT()
struct PIONEERTOOLKIT_API FPTStatsData
{
	GENERATED_BODY()
	/** false: the game's statistics were not found (game update, too early); then only our own numbers are shown */
	UPROPERTY() bool bValid = false;
	/** everyone: built / dismantled with the build gun (foundations, walls, vehicles included) */
	UPROPERTY() int64 Built = 0;
	UPROPERTY() int64 Dismantled = 0;
	/** the player who asked */
	UPROPERTY() int64 MyBuilt = 0;
	UPROPERTY() int64 MyDismantled = 0;
	/** items made by machines, all kinds together */
	UPROPERTY() int64 Produced = 0;
	/** AWESOME Sink points (all tracks) */
	UPROPERTY() int64 SinkPoints = 0;
	UPROPERTY() int64 CreaturesKilled = 0;
	/** the player who asked: crafted by hand, picked up from the world */
	UPROPERTY() int64 Crafted = 0;
	UPROPERTY() int64 PickedUp = 0;
	/** per item: produced (this session or whole save) */
	UPROPERTY() TArray<FPTStatCount> ProducedItems;
	/** per item: produced in the last minute (the game's own "per minute" numbers; the same for session and save) */
	UPROPERTY() TArray<FPTStatCount> PerMinute;
	/** per building class: built */
	UPROPERTY() TArray<FPTStatCount> BuiltClasses;
};
