// Session statistics (2.0.1): numbers of this session and of the whole save, for the "Session statistics" window.
// - The game's statistics (built, dismantled, produced, creatures, crafted, picked up) and the sink points live on the
//   machine that owns the world. A baseline is taken when the world starts (host / single player) or when a player
//   joins (server, kept in that player's UPTRemoteCallObject); "this session" = now minus the baseline.
// - Our own numbers (deaths, distance on foot / in the air / in vehicles) are counted on each player's own machine and
//   kept per save in Saved/PioneerToolkit_Stats.json (deaths and distance of the whole save).
// - The death hook is shared: OnLocalDeath() tells everyone who wants to know (Iris death counter).
#pragma once

#include "CoreMinimal.h"
#include "PTSessionStatsData.h"

class UWorld;
class APawn;
class AFGPlayerState;
class AFGBuildableFactory;

/** what the game's statistics said at one moment: "this session" is measured from here
    (host / single player: PTSessionStats::LocalBaseline, server: one per joined player in its UPTRemoteCallObject) */
struct FPTStatsBaseline
{
	bool bSet = false;
	bool bValid = false;
	TMap<const UClass*, int64> Produced;
	TMap<const UClass*, int64> Built;
	int64 Dismantled = 0;
	int64 MyBuilt = 0;
	int64 MyDismantled = 0;
	int64 SinkPoints = 0;
	int64 CreaturesKilled = 0;
	int64 Crafted = 0;
	int64 PickedUp = 0;
};

namespace PTSessionStats
{
	/** list lines sent / shown per list */
	constexpr int32 MaxListEntries = 40;

	using FBaseline = FPTStatsBaseline;

	/** Off: no production, no distance, nothing written to the stats file. Deaths are still counted in memory and
	 *  OnLocalDeath() still fires (Iris death counter), they are just not saved. On by default (dedicated server too). */
	void SetEnabled(bool bOn);
	/** Statistics off but the Iris death counter on: the deaths of the save are still saved (only those are new then) */
	void SetKeepDeaths(bool bKeep);
	bool IsEnabled();

	/** reads the game's statistics now (only where the world is owned: single player, host, server) */
	void TakeBaseline(UWorld* World, const AFGPlayerState* Player, FBaseline& Out);
	/** this session (from the baseline) and the whole save, for one player (built / crafted / picked up by them) */
	void Build(UWorld* World, const AFGPlayerState* Player, const FBaseline& Base, FPTStatsData& OutSession, FPTStatsData& OutSave);

	// ---- this machine
	/** world loaded (APTSubsystem::StartWhenLoaded): local baseline (host / single player), save totals from the file */
	void OnWorldStarted(UWorld* World);
	/** world ends: writes the save totals */
	void OnWorldEnd(UWorld* World);
	/** once a frame from APTSubsystem::Tick (measures every second): distance of the local player */
	void Tick(UWorld* World, APawn* Pawn);
	/** production cycle done (hook, any factory thread): its products (manufacturers) or resource (extractors) are counted */
	void OnProductionCycle(AFGBuildableFactory* Factory);
	/** counter back to 0 (world started; dedicated server: a save loaded) */
	void ResetProduction();
	/** every second where factories run (single player, host, dedicated server): "per minute" snapshots */
	void TickProduction(UWorld* World);
	/** host / single player: the baseline taken when the world started */
	const FBaseline& LocalBaseline();

	int32 GetSessionDeaths();
	int32 GetSaveDeaths();
	/** distance in meters: 0 = on foot (and ladders), 1 = in the air (jetpack, hover pack, flying, falling),
	    2 = vehicles, trains, hypertubes and ziplines */
	constexpr int32 NumMoveKinds = 3;
	double GetSessionMeters(int32 Kind);
	double GetSaveMeters(int32 Kind);

	/** the local player died: (deaths this session, deaths in this save). For the stats window and Iris. */
	DECLARE_MULTICAST_DELEGATE_TwoParams(FOnLocalDeath, int32 /*SessionDeaths*/, int32 /*SaveDeaths*/);
	FOnLocalDeath& OnLocalDeath();
	/** hook on AFGCharacterPlayer::Died (module start) */
	void InstallDeathHook();

	// ---- joined client: the numbers the server sent (UPTRemoteCallObject::Client_SessionStats)
	void ReceiveServerStats(const FPTStatsData& Session, const FPTStatsData& Save);
	/** false until the first answer of the server */
	bool HasServerStats();
	const FPTStatsData& GetServerSession();
	const FPTStatsData& GetServerSave();
	/** counts up with every answer (the window rebuilds its lists then) */
	int32 GetServerRevision();
}
