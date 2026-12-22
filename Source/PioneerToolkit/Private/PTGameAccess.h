#pragma once

#include "CoreMinimal.h"

class UFGCharacterMovementComponent;
class AFGPlayerState;
class UFGSchematic;
class AFGResourceNode;
class UWorld;
class AFGPlayerController;
class AFGCharacterBase;
class UCurveFloat;
class AFGGameState;
class AFGDriveablePawn;
class AFGCharacterPlayer;

/** Only place that touches private game members (friend via Config/AccessTransformers.ini). */
class FPTGameAccess
{
public:
	static void SetFlySpeeds(UFGCharacterMovementComponent* Movement, float SprintSpeed, float VerticalSpeed, float VerticalSprintSpeed);
	static bool GetGodMode(const AFGPlayerState* PlayerState);
	static float GetTimeToComplete(const UFGSchematic* Schematic);
	static void SetTimeToComplete(UFGSchematic* Schematic, float Seconds);
	/** Purity override of the node (RP_MAX = none). Saved with the game. */
	static uint8 GetPurityOverride(const AFGResourceNode* Node);
	/** Recompute extraction rates of all miners, extractors, well pressurizers and geothermal generators */
	static void RefreshAllExtractors(UWorld* World);
	/** Node upgrade: recompute only the machines on these nodes (extractors, geothermal generators) */
	static void RefreshBuildingsOn(UWorld* World, const TSet<AFGResourceNode*>& Nodes);
	/** the geyser a geothermal generator stands on */
	static class AActor* GetGeoThermalNode(const class AFGBuildableGeneratorGeoThermal* Generator);
	/** mass upgrade: how many "units" a buildable counts as (belt / pipe length), and the spline of an upgrade hologram */
	static int32 RefundMultiplier(const class AFGBuildable* Buildable);
	/** chain actors of belt tick groups whose belts point to another chain actor (the game only repairs that on worker threads, and crashes) */
	static void FindBrokenTickGroupChains(UWorld* World, TSet<class AFGConveyorChainActor*>& OutChains);
	static void UpdateBeltHologramSpline(class AFGConveyorBeltHologram* Hologram, const struct FHitResult& Hit);
	static void UpdatePipeHologramSpline(class AFGPipelineHologram* Hologram, const struct FHitResult& Hit);
	/** Sends a chat line like the game's chat box (SML chat commands included) */
	static void EnterChatMessage(AFGPlayerController* PC, const FString& Text);
	static UCurveFloat* GetFallDamageOverride(const AFGCharacterBase* Character);
	/** One hit kill: damage the player does to a creature is raised so it dies (the attacking player's OneHitKill flag) */
	static void InstallOneHitKillHook();
	/** with No cost the jetpack uses the preferred fuel, also when it is not in the inventory */
	static void InstallJetpackFuelHook();
	/** "Hoverpack": the acceleration also counts for moving sideways (the game uses the hoverpack's only for up / down) */
	static void InstallHoverpackAccelerationHook();
	/** "Hoverpack", friction at "stops at once": no glide when the movement keys are released (each player by their own flag) */
	static void InstallHoverpackNoDriftHook();
	/** own chat on: the game's chat key does nothing (its window is hidden, an open one would keep the keyboard) */
	static void InstallGameChatHook();
	/** every jetpack picks its fuel again (after No cost was switched); No cost off: fuel "paid" for free is dropped */
	static void RefreshJetpackFuel(UWorld* World, bool bNoCost);
	/** the game's own per-player "No build cost" rule (admin panel: No cost only for the admin) */
	static void SetNoBuildCost(AFGPlayerState* PlayerState, bool bNoCost);
	/** conveyor lift hologram height limit; returns the value before */
	static float SetLiftMaxHeight(class AFGConveyorLiftHologram* Hologram, float MaxHeight);
	/** stubby lifts: minimum height of a lift hologram (returns the value before), and the short minimum the game
	 *  uses between two stacked splitters / mergers */
	static float SetLiftMinHeight(class AFGConveyorLiftHologram* Hologram, float MinHeight);
	static float GetLiftMinHeightVertical(const class AFGConveyorLiftHologram* Hologram);
	static float GetLiftStepHeight(const class AFGConveyorLiftHologram* Hologram);
	/** stubby lifts: a lift hologram built downward, at most one mesh long (2 m), showed only its upper half */
	static void InstallLiftHologramMeshHook();
	/** long vehicle path holograms: checked in pieces of the normal length (the pieces it is split into) */
	static void InstallLongPathHologramHook();
	/** the check itself (outside the hook macro: commas in a lambda break the macro) */
	static void CheckLongPathHologram(class AFGVehiclePathSegmentHologram* Self);
	/** the save's session name / the driver of a vehicle / a class's mDisplayName, each found by the field's name: the game's
	 *  own getters are inline (or it is a plain member), so after a game update they could read the wrong memory */
	static FString GetSessionName(const AFGGameState* GameState);
	static AFGCharacterPlayer* GetDriver(const AFGDriveablePawn* Vehicle);
	static FText GetDisplayNameOf(const UObject* Object);
	/** playtime popup: seconds of play stored in the save when it was loaded (the rest is this session) */
	static int32 GetPlayDurationWhenLoaded(const class AFGGameState* GameState);
	/** Game speed: takes the sped-up extra seconds off the game's playtime counter again (saved with the game) */
	static void AddPlayDurationWhenLoaded(class AFGGameState* GameState, int32 Seconds);
	/** playtime popup: seconds until the next autosave, -1 when autosave is off */
	static float GetSecondsToAutosave(UWorld* World);
	/** playtime popup: remembers when the game saved last (GPTLastSaveTime, FPlatformTime seconds, 0 = not yet) */
	static void InstallSaveTimeHook();
	/** easter egg: Iris gets a fright when a power circuit's fuse blows (power outage) */
	static void InstallFuseHook();
	/** Dimensional depot upload: the game's upload time getters return GPTDepotUploadTime while it is above 0 */
	static void InstallDepotUploadHook();
	/** "Train stations keep running": freight platforms do not lock their belts and pipes while a train is docked (PTTrainStations.cpp) */
	static void InstallTrainStationHooks();
	/** Locker: the game's interact windows (UFGInteractWidget, protected NativeConstruct / NativeDestruct) tell PTLocker
	    when they open and close; only the locker window ("Customize Pioneer") is used */
	static void InstallLockerWindowHook();
	/** Session statistics: counts the products of every finished production cycle (PTSessionStats::OnProductionCycle) */
	static void InstallProductionHook();
	/** Activity log: the build gun's dismantle request on the server (private Server_DismantleActors, Friend in AccessTransformers) */
	static void InstallDismantleHook();
	/** uploader factory tick while the depot upload switch is on: counts the items due at the chosen rate, uploads them on the game thread */
	static void DepotUploadTick(class AFGCentralStorageContainer* Self, float DeltaTime, float Progress, float Time);

	/** game update protection (PTGameLayout.cpp): compares the game classes the toolkit touches with the ones it was
	 *  built against and turns off the features whose class changed (PTCompat). Runs once, when the engine is up. */
	static void CheckGameLayout();
	static void ScheduleGameLayoutCheck();
};

/** FPlatformTime::Seconds() of the last save started in this game session, 0 = none yet */
extern double GPTLastSaveTime;
