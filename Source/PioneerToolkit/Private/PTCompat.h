#pragma once

#include "CoreMinimal.h"

/**
 * Protection after game updates (2.0.1, alex 21.12.2026).
 *
 * The toolkit reads and writes some of the game's internal fields directly and hooks game functions. After a game
 * update those fields can sit somewhere else: the old DLL would then read or write the wrong memory (crash, broken
 * save). At the start of the game (when the engine is up, before a world is loaded) the toolkit compares, for every game class it
 * touches, the size and the place of the fields it uses with what it was built against (FPTGameAccess::CheckGameLayout).
 * A feature whose class or field changed is turned off for this game session: its switches are red and locked in
 * the menu, a red line below the menu says why. Nothing is changed in the saved settings, so after a toolkit update
 * everything is back as it was.
 * Not covered: the hooks themselves. They are installed at module start, before this check (the game's classes are not
 * complete yet), and a hooked virtual function that moved in the game is not noticed.
 */
enum class EPTCompat : uint8
{
	Fly,            // sprint / vertical fly speeds of the movement component
	ResearchTime,   // research time of schematics (No research time, hard drive time)
	NodePurity,     // purity override of resource nodes (All nodes, Node Upgrade)
	BuildLength,    // lift holograms, long vehicle paths (Unlimited length, Stubby lifts)
	MassUpgrade,    // belt tick groups (repair after the upgrade), the tool item
	DepotUpload,    // upload timer of the dimensional depot uploaders
	FallDamage,     // fall damage curve of the character
	Weather,        // weather preset of the sky sphere
	Sink,           // points table of the AWESOME Sink
	Collectibles,   // picked up / looted lists of the scanner subsystem
	VehicleSpeed,   // speed curves of vehicles and trains
	JetpackFuel,    // jetpack fuel with No cost (no switch of its own)
	PlayTime,       // play time counter and autosave timer (time bar popup, Game speed)
	Creatures,      // creature descriptors, crab hatcher health (health bars, creature filter)
	Notices,        // autosave events of the game state (toolkit notifications)
	PhotoMode,      // photo mode / HUD events (overlays hide in photo mode)
	IrisPhases,     // game phase events (Iris moments)
	ActivityBuild,  // "built by player" event (activity log)
	Unlocks,        // unlock events of the schematic manager (Iris moments, activity log)
	Blueprints,     // blueprint categories (keeping the sorting)
	TrainStations,  // docking status and inventory of freight platforms (Train stations keep running)
	Inspect,        // machines the player looks at (Machine inspect)
	Hoverpack,      // hoverpack and movement component while hovering (Hoverpack)
	Count
};

namespace PTCompat
{
	/** the game build the toolkit was built and tested against (log line "Build: ...-CL-<number>"); update with every rebuild for a new game version */
	constexpr int32 BuiltForGameBuild = 588266;

	/** the running game's build number (0 = unknown, e.g. in the editor) */
	int32 GameBuild();
	/** the game has another build than the one the toolkit was built for (or the update is simulated by the dev button) */
	bool IsGameUpdated();

	/** any thread (hooks on factory threads ask too) */
	bool IsOff(EPTCompat Feature);
	inline bool IsOn(EPTCompat Feature) { return !IsOff(Feature); }
	bool AnyOff();
	/** turns a feature off for this game session (logged once as a warning, not as an error: no error report popup) */
	void Disable(EPTCompat Feature, const FString& Why);

	/** the feature's name for the list in the menu line's tooltip */
	FText Name(EPTCompat Feature);
	/** names of all features that are off, one per line */
	FText OffList();
	/** menu switches by the LOCTEXT key of their label (like PTPerm::ForMenuKey): red and locked while the feature is off */
	bool ForMenuKey(const FString& TextKey, EPTCompat& Out);
	/** goes up whenever a feature is turned off (the menu colors itself again) */
	int32 Revision();

	/** developer test (only alex, SPTMenu_Dev): acts as if the game had been updated and two features had changed */
	void DevSimulateUpdate();
}
