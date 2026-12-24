#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "PTKeyCombo.h"
#include "PTWorldSettings.h"

/** One fly speed step (speed in m/s, like the UtilityMod config). */
struct FPTFlyPreset
{
	static constexpr float MinSpeed = 1.f;     // m/s
	static constexpr float MaxSpeed = 1000.f;  // m/s, "insane": more makes the game stream the world too fast
	static constexpr float MaxSprintMultiplier = 3.f;
	FString Key;           // short name, e.g. "m"
	FString Label;         // shown in the HUD, e.g. "medium"
	float Speed = 40.f;    // m/s
	float SprintMultiplier = 3.f;
	FLinearColor Color = FLinearColor::White;
	/** Label for the screen: the default names (slow, medium, fast, insane) in the menu language, own names as written */
	FText GetDisplayLabel() const;
};

/** the values of the "Hoverpack" side panel */
enum class EPTHoverValue : uint8 { Speed, SprintSpeed, Acceleration, Friction, VerticalFriction, SearchRadius };

/** the lines of the "Machine inspect" window that can be hidden (saved by name, FPTSettings::InspectPartKey) */
enum class EPTInspectPart : uint8 { Efficiency, Clock, Boost, Power, Input, Output, Status, Count };

/** Own hoverpack values ("Hoverpack" switch, Player card). In m, m/s, m/s2; < 0 = the game's own value. */
struct FPTHoverpack
{
	static constexpr float MaxSpeed = 100.f;
	static constexpr float MaxSprintSpeed = 200.f;
	static constexpr float MaxAcceleration = 200.f;
	static constexpr float MaxRadius = 1000.f;
	/** right end of the friction sliders: the game's friction while a movement key is held, stop at once without one */
	static constexpr float StopAtOnce = 3.f;

	float Speed = -1.f;
	float SprintSpeed = -1.f;
	float Acceleration = -1.f;
	float Friction = StopAtOnce;
	/** up / down (the game uses one friction for all directions) */
	float VerticalFriction = -1.f;
	float SearchRadius = 500.f;

	float& Get(EPTHoverValue Value);
	/** every value in its range, broken ones (config file, modified client) back to the game's */
	FPTHoverpack Sanitized() const;
	bool operator==(const FPTHoverpack& O) const
	{
		return Speed == O.Speed && SprintSpeed == O.SprintSpeed && Acceleration == O.Acceleration && Friction == O.Friction
			&& VerticalFriction == O.VerticalFriction && SearchRadius == O.SearchRadius;
	}
	bool operator!=(const FPTHoverpack& O) const { return !(*this == O); }
};

/** Colors as the player sees them (sRGB, 8 bit per channel, like the game's color picker) */
namespace PTColor
{
	/** "#RRGGBB", "RRGGBB", "#RGB" or "RRGGBBAA" (alpha ignored), spaces around are fine; false for anything else */
	bool ParseHex(const FString& Text, FLinearColor& Out);
	/** "#RRGGBB" */
	FString ToHex(const FLinearColor& Color);
	/** hue, saturation, brightness, each 0..1 */
	FVector3f ToHsv(const FLinearColor& Color);
	/** opaque color, rounded to 8 bit per channel (so it matches its hex code) */
	FLinearColor FromHsv(const FVector3f& Hsv);
}

/** Toolkit settings, stored as JSON in Saved/PioneerToolkit.json */
struct FPTSettings
{
	TArray<FPTFlyPreset> FlyPresets;
	int32 ActiveFlyPreset = 1;
	FPTKeyCombo MenuKey = EKeys::Insert;
	FPTKeyCombo NodeUpgradeKey = EKeys::Y;
	FPTKeyCombo ChatKey = EKeys::Enter;
	/** Switches between 1x and GameSpeed (no key by default) */
	FPTKeyCombo GameSpeedKey;
	float GameSpeed = 2.f;
	bool bShowGameSpeedHud = true;
	/** 0 = game default weather, otherwise index into the toolkit weather list */
	int32 ForcedWeather = 0;
	/** Stopwatch: start / stop key (empty by default), how long it stays after stop (61 = always), floating box */
	FPTKeyCombo StopwatchKey;
	/** optional keys: heal me, fly on/off */
	FPTKeyCombo HealKey;
	FPTKeyCombo FlyKey;
	/** optional key: hide the HUD for screenshots (game HUD and the toolkit's widgets) */
	FPTKeyCombo HideHudKey;
	/** optional key: "Player permissions (Admin Panel)" for the host / server admins */
	FPTKeyCombo AdminPanelKey;
	/** opens the Session statistics window (2.0.1; none = no key) */
	FPTKeyCombo StatsKey;
	/** Teleport requests of other players (Players panel of the Teleport page, 2.0.0): keys to accept / decline one.
	    Only read while a request is shown. Older files do not have them: these defaults; an empty string = no key */
	FPTKeyCombo AcceptTeleportKey = EKeys::PageUp;
	FPTKeyCombo DeclineTeleportKey = EKeys::PageDown;
	/** fly speeds: one key for each of the first four presets, next / previous one (all empty by default) */
	FPTKeyCombo FlySpeedKeys[PTBind::NumFlySpeeds];
	FPTKeyCombo FlyNextKey;
	FPTKeyCombo FlyPreviousKey;
	/** other players can not bring me to them (no request is shown, it is declined right away). Default on; older files
	    do not have it: on, so nobody is moved by surprise after the update */
	bool bBlockTeleportRequests = true;
	float StopwatchShowSeconds = 5.f;
	bool bStopwatchBarOn = true;
	bool bStopwatchLocked = false;
	bool bStopwatchVertical = false;
	FVector2D StopwatchPos = FVector2D(40.f, 140.f);
	/** Performance graph: floating panel */
	bool bPerfBarOn = false;
	bool bPerfBarLocked = false;
	FVector2D PerfBarPos = FVector2D(40.f, 300.f);
	/** faster build menu: faster opening and search, Enter leaves the search bar, first click after a search counts (PTBuildMenuSearch, PTBuildMenuOpen) */
	bool bFastBuildMenuSearch = true;
	FLinearColor Accent = FLinearColor(0.f, 0.80f, 0.88f, 1.f);
	/** menu colors the player saved with the color picker (newest last, no doubles) */
	TArray<FLinearColor> CustomColors;
	static constexpr int32 MaxCustomColors = 12;
	bool bShowFps = false;
	bool bShowFlyHud = true;
	bool bBlueprintTabButton = true; // "Load new blueprints" next to the build menu tabs
	bool bFlyEnabled = false;
	bool bNoClip = false; // session only, not saved
	int32 LastTab = 0;
	/** menu language: "auto" (the game's language when the toolkit has it) or a language code ("de", ...) */
	FString Language = TEXT("auto");
	bool bNoResearchTime = false;
	/** Hard drive research time in seconds, < 0 = game default */
	float HardDriveTime = -1.f;
	bool bNoFog = false;
	bool bShowResourcesOnMap = false;
	/** Resource types (descriptor class names) left off the map */
	TArray<FString> HiddenResources;
	/** Purities put on the map (impure, normal, pure) */
	bool bResPurity[3] = { true, true, true };
	/** collectibles on the map: somersloop, mercer sphere, hard drive, blue / yellow / purple power slug */
	bool bShowCollectibles = false;
	bool bCollectibleShown[6] = { true, true, true, true, true, true };
	bool bNoCost = false;
	bool bNoPower = false;
	bool bNoFuel = false;
	bool bGod = false;
	bool bTimeOfDayPaused = false;
	/** All nodes impure / normal / pure: the purity every node is forced to (0 impure, 1 normal, 2 pure), -1 = off.
	    One value, so only one of the three can ever be on. */
	int32 AllNodesPurity = -1;
	/** purity picked in the menu's side panel (0 impure, 1 normal, 2 pure): what the switch turns on, kept while it is off */
	int32 NodePurityChoice = 2;
	bool bNodeUpgradeEnabled = true;
	bool bNoFallDamage = false;
	/** weapons (rifle, rebar gun, nobelisk detonator) never run out of ammo */
	bool bNoAmmo = false;
	/** AWESOME Sink takes every item */
	bool bSinkEverything = false;
	/** Dimensional depot: uploaders in the world and the inventory upload run at the rate of a belt tier (DepotUploadTier) */
	bool bDepotUploadFast = false;
	/** belt tier whose rate the depot upload gets: 1..6 = Mk.1 (60/min) .. Mk.6 (1200/min); kept while the switch is off */
	int32 DepotUploadTier = 6;
	/** conveyor belts without the 56 m limit */
	bool bBeltLengthUnlimited = false;
	/** kinds raised by bBeltLengthUnlimited: [0] belts, [1] pipes, [2] lifts, [3] power wires, [4] vehicle paths, [5] railways; at least one stays on */
	bool bLengthType[6] = { true, true, true, true, true, true };
	/** conveyor lifts can be as short as between two stacked splitters, everywhere */
	bool bStubbyLifts = false;
	/** miners and other extractors on resource nodes are placed on the 1 m world grid (own building only, not a world setting) */
	bool bExtractorWorldGrid = false;
	/** Vehicles card: full speed in curves / uphill for trucks, tractors, explorers (autopilot) and for trains */
	bool bVehicleCurveFullSpeed = false;
	bool bVehicleSlopeFullSpeed = false;
	bool bTrainCurveFullSpeed = false;
	bool bTrainSlopeFullSpeed = false;
	/** freight platforms keep their belts and pipes running while a train is loaded / unloaded (PTTrainStations.cpp) */
	bool bTrainStationsRun = false;
	/** Mass upgrade tool item available (item list, "Give tool") */
	bool bMassUpgradeTool = false;
	/** the player's trash can destroys every item */
	bool bTrashEverything = false;
	/** the player takes no radiation damage (like wearing the hazmat suit) */
	bool bNoRadiation = false;
	/** own hoverpack values (2.0.1; before: "Hoverpack range 500 m" and "stop without drifting", see FromJson) */
	bool bHoverpack = false;
	FPTHoverpack Hoverpack;
	/** creatures die from any damage the player does */
	bool bOneHitKill = false;
	/** health bars above creatures */
	bool bShowEnemyHealth = false;
	/** session / in-game / local time at the top of the screen */
	bool bShowTimeBar = false;
	/** the game's top-left messages and the autosave countdown as toolkit toasts (PTGameNotices.cpp) */
	bool bOwnNotices = false;
	/** top left corner of the toast stack (Slate units); X < 0: default place */
	FVector2D NoticesPos = FVector2D(-1.0, -1.0);
	/** "Machine inspect": window with the numbers of the machine the player looks at (PTInspect.cpp) */
	bool bInspect = false;
	/** Session statistics: the toolkit counts production, distance and deaths (2.0.1; off = it tracks nothing) */
	bool bStats = true;
	bool bInspectPart[(int32)EPTInspectPart::Count] = { true, true, true, true, true, true, true };
	static const TCHAR* InspectPartKey(int32 Part);
	/** top left corner of the window (Slate units); X < 0: default place */
	FVector2D InspectPos = FVector2D(-1.0, -1.0);
	float InspectBgOpacity = 0.72f;
	/** values of the time bar: [0] session, [1] in-game, [2] local time; at least one stays on */
	bool bTimeBarPart[3] = { true, true, true };
	/** health bars above passive creatures (they never attack) */
	bool bShowFriendlyHealth = false;
	/** creature classes without a health bar, name / numbers over the bar */
	TArray<FString> HiddenCreatures;
	/** [0] enemies, [1] passive creatures */
	bool bCreatureNames[2] = { true, true };
	bool bCreatureNumbers[2] = { true, true };
	bool bOwnChat = false;
	/** fill / trash buttons on machine and container windows */
	bool bInfButtons = true;
	/** unlock / unresearch buttons the toolkit adds to the MAM and the HUB (research, milestone, research tree) */
	bool bUnlockButtons = true;
	/** multiplayer admin panel: EPTPerm bits that joined clients may not use (0 = everything allowed) */
	uint64 ClientDenied = 0;
	/** Chat window: 0 bottom left, 1 middle left, 2 bottom right, 3 middle right, 4 free (dragged) */
	int32 ChatPosMode = 0;
	FVector2D ChatPos = FVector2D(24.f, 400.f);
	bool bChatLocked = false;
	float ChatWidth = 620.f;
	float ChatHeight = 300.f;
	int32 ChatFontSize = 11;
	/** background of the closed chat (0 = text only) */
	float ChatBgOpacity = 0.f;
	/** backdrop of the time bar, 0..1 */
	float TimeBarBgOpacity = 0.45f;
	/** seconds new lines stay in the closed chat (61 = always) */
	float ChatFadeSeconds = 12.f;
	bool bChatTimestamps = true;
	bool bChatHideSystem = false;
	bool bChatSaveLog = false;
	/** Favorite items (class names) in the order they were marked */
	TArray<FString> FavoriteItems;
	/** "Clear inventory" button next to the trash can in the game's inventory window (2.0.1; missing = on) */
	bool bClearInventoryButton = true;
	/** Admin activity log (2.0.1, host / dedicated server): record at all, also building lines, entries kept
	    (missing = on, on, 2000; on a dedicated server set in its PioneerToolkit.json) */
	bool bActivityLog = true;
	bool bActivityLogBuild = true;
	int32 ActivityLogMax = 2000;
	/** On-screen favorites bar */
	bool bFavBarVisible = false;
	bool bFavBarLocked = false;
	bool bFavBarVertical = false;
	FVector2D FavBarPos = FVector2D(40.f, 220.f);
	/** button size of the bar (1 = default) */
	float FavBarWidth = 1.f;
	float FavBarHeight = 1.f;
	/** Favorite switches (2.0.1): LOCTEXT keys of menu switches (e.g. "Fly", "NoFog") in the order of the Quick page and bar */
	TArray<FString> FavoriteToggles;
	static constexpr int32 MaxFavoriteToggles = 30;
	/** how often each switch was clicked lately (key -> score, older clicks fade); machine value, not part of a profile */
	TMap<FString, float> ToggleUsage;
	/** On-screen quick bar (switches): what it shows, 0 = favorites, 1 = most used, 2 = favorites then most used */
	bool bToggleBarVisible = false;
	bool bToggleBarLocked = false;
	bool bToggleBarVertical = true;
	FVector2D ToggleBarPos = FVector2D(40.f, 460.f);
	float ToggleBarWidth = 1.f;
	float ToggleBarHeight = 1.f;
	int32 ToggleBarMax = 6;
	int32 ToggleBarSource = 0;
	/** On-screen fly bar */
	bool bFlyBarVisible = false;
	bool bFlyBarLocked = false;
	bool bFlyBarVertical = false;
	FVector2D FlyBarPos = FVector2D(40.f, 300.f);
	float FlyBarWidth = 1.f;
	float FlyBarHeight = 1.f;
	/** On-screen teleport bar */
	bool bTpBarVisible = false;
	bool bTpBarLocked = false;
	bool bTpBarVertical = false;
	FVector2D TpBarPos = FVector2D(40.f, 380.f);
	float TpBarWidth = 1.f;
	float TpBarHeight = 1.f;
	int32 GiveAmount = 100;
	/** Iris shows up in the game (tips, joy, walks) once unlocked: by the rose or the "In game" switch of the Iris panel */
	bool bIrisUnlocked = false;
	bool bIrisInGame = true;
	/** Iris as the player model (Iris panel, 1.1.7; older files do not have it: off). -1 = pioneer, 0 = small, 1 = grown-up */
	int32 IrisPlayerModel = -1;
	/** the game's helmet stays on while an Iris model is on */
	bool bIrisPioneerMask = false;
	/** the equipment in the head slot (gas mask etc.) is not shown on the pioneer */
	bool bHideGasMask = false;
	/** the same for the back slot (jetpack, hoverpack) and the leg slot (Blade Runners). Added in 1.1.7: older files do not have them (shown) */
	bool bHideBackEquipment = false;
	bool bHideLegEquipment = false;
	/** Iris wings while a jetpack / hoverpack is equipped (2.0.0; older files: off). 0 = off, 1 = angel, 2 = devil, 3 = vector, 4 = prism */
	int32 IrisWings = 0;
	/** how Iris talks (Iris page, 2.0.1; older files: friendly). 0 friendly, 1 sarcastic, 2 calm, 3 chaotic */
	int32 IrisPersonality = 0;
	/** when Iris shows up in the game (Iris page, "Her moments", 2.0.0; older files do not have them: these defaults, the
	    values she always had). Minutes / hours / percent; 0 = never. Tips and walks: about every N minutes (random 5/6 N .. 4/3 N
	    for tips, 3/4 N .. 5/4 N for walks, as before 25-40 and 30-50 min) */
	float IrisTipMinutes = 30.f;
	float IrisWalkMinutes = 40.f;
	float IrisSceneGapMinutes = 3.f;   // pause between two scenes of her own (tips, walks, tired)
	float IrisAwayMinutes = 5.f;       // no mouse / keyboard: she sits down and waits
	float IrisLongSessionHours = 2.f;  // tired after this much real play since loading (again every N hours)
	float IrisTripChance = 12.f;       // percent: a walk ends with a trip
	float IrisDoorChance = 40.f;       // percent: a walk starts at a door
	bool bIrisJoy = true;              // milestones, research, Space Elevator phases
	bool bIrisLateNight = true;        // tired after midnight
	bool bIrisFallTrip = true;         // trips when you take fall damage
	bool bIrisBigMoments = true;       // fright at a power outage, celebration when the game is completed (also with the menu open)
	bool bIrisDeaths = true;           // a comment after you respawn, with the deaths of this save (2.0.1; older files: on)
	/** back to the values above */
	void ResetIrisMoments();
	/** easter egg: the menu starts with the rose found (rose look, Iris), once it was found; switch in the Iris panel */
	bool bRoseOnStart = false;
	/** Christmas look of the menu (snow, lights, tree; 1 Dec to 15 Jan, local date). true = the player switched it off with
	    the tree button next to the flag. Added in 1.1.7: older files do not have it, so it stays on for everybody */
	bool bChristmasOff = false;
	/** where she stands in the game: X = feet as a fraction of the screen width, Y = feet above the bottom edge (Slate units) */
	FVector2D IrisPos = FVector2D(0.03, -1.0); // Y < 0: default place, top left
	/** Menu layout (EPTMenuLayout): 0 = window, 1 = ring, 2 = bar at the edge of the screen. Added in 2.0.2: older files
	    do not have it, the menu stays a window. The same in every profile, like the language */
	int32 MenuLayout = 0;
	bool bMenuEdgeRight = false;     // edge bar: at the right side of the screen instead of the left
	bool bMenuEdgeCollapsed = false; // edge bar: only the icons are shown
	/** Look of the menu (PTTheme::EId): 0 = default. Added in 2.0.2: older files do not have it. The same in every profile */
	int32 MenuTheme = 0;
	FVector2D WindowOffset = FVector2D::ZeroVector; // session only, menu opens centered after a restart

	/** Multiplayer, joined client: the fields of FPTWorldSettings hold the server's values while playing there;
	    these are the player's own, and Save() writes these instead (the JSON keeps the player's own settings) */
	TOptional<FPTWorldSettings> OwnWorldValues;
	/** Player cheats the player has on, but that are off right now because the host (admin panel) or the game update
	    protection blocks them: one bit per PTHeld::Fields entry, not saved. Save() and the profiles store them as on, so
	    they are back in the next game */
	uint8 HeldBack = 0;

	/** Load ran: before that Save() writes nothing, these are only the defaults and would replace the player's file */
	bool bLoaded = false;

	void SetDefaults();
	void Load();
	void Save() const;
	static FString GetFilePath();

	/** all settings as JSON, the format of PioneerToolkit.json. New fields only need a line here and in FromJson:
	    settings profiles (PTProfiles) store the same object, so they get new fields without changes */
	TSharedRef<class FJsonObject> ToJson() const;
	/** reads the fields that are in Root; a missing field keeps its value (older files) */
	void FromJson(const TSharedPtr<class FJsonObject>& Root);
	/** the player's own values: as a joined client the world fields hold the server's (OwnWorldValues); blocked cheats count as on (HeldBack) */
	FPTSettings GetOwn() const;
	/** counts up with every Save() (also inside a batch): lets others notice changes cheaply (profiles: unsaved marker) */
	static uint32 GetRevision();

	/** while one of these lives, Save() calls only mark the file as due; it is written once when the last one ends */
	struct FBatchSave
	{
		explicit FBatchSave(const FPTSettings& InSettings);
		~FBatchSave();
		FBatchSave(const FBatchSave&) = delete;
		FBatchSave& operator=(const FBatchSave&) = delete;
	private:
		const FPTSettings& Settings;
	};
};

/** the player cheats that can be blocked (FPTSettings::HeldBack) */
namespace PTHeld
{
	constexpr int32 Num = 7;
	extern bool FPTSettings::* const Fields[Num];
	void Set(FPTSettings& Settings, bool FPTSettings::* Field, bool bHeld);
}
