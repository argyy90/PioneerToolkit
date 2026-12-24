#pragma once

#include "CoreMinimal.h"
#include "Layout/Visibility.h"
#include "Curves/CurveFloat.h"
#include "Subsystem/ModSubsystem.h"
#include "PTSettings.h"
#include "Layout/Margin.h"
#include "PTSubsystem.generated.h"

class AFGCharacterPlayer;
class APlayerController;
class SPTMenu;
class SPTHud;
class UFGItemDescriptor;
class UFGSchematic;
class UTexture2D;
enum class EPTGlobal : uint8; // PTRemoteCallObject.h
enum class EPTAction : uint8; // PTRemoteCallObject.h
enum class EPTPerm : uint8; // PTPermissions.h
struct FPTStatsData; // PTSessionStatsData.h

/** One entry of the item list */
struct FPTItemEntry
{
	TSubclassOf<UFGItemDescriptor> Class;
	FText Name;
	FString SearchName;
	FString ClassName;
	UTexture2D* Icon = nullptr;
};

/** One line of the toolkit chat window */
struct FPTChatLine
{
	FText Sender;
	FText Text;
	FLinearColor SenderColor = FLinearColor::White;
	FString TimeText;
	/** FPlatformTime::Seconds() when it arrived, old messages are never shown in the closed chat */
	double Arrival = -1000.0;
	bool bSystem = false;
};

/** A kind of creature (for the health bar filter) */
struct FPTCreatureType
{
	FString ClassName;
	FText Name;
	class UTexture2D* Icon = nullptr;
	bool bPassive = false;
};

/** A collectible on the map (somersloop, mercer sphere, hard drive, power slug) */
struct FPTCollectible
{
	FVector Location = FVector::ZeroVector;
	int32 Type = 0;
};

/** Fill / trash mode of a machine or container (buttons on its window) */
enum class EPTInfMode : uint8 { None = 0, Fill = 1, Trash = 2 };

struct FPTInfEntry
{
	TWeakObjectPtr<AActor> Building;
	TWeakObjectPtr<class UFGInventoryComponent> Inventory;
	/** for saving: path of the building, name of the inventory component */
	FString Path;
	FName InventoryName;
	/** slot index, -1 = the whole inventory (containers) */
	int32 Slot = -1;
	EPTInfMode Mode = EPTInfMode::None;
	/** last item seen, so an emptied slot / container is filled again with it */
	TSubclassOf<class UFGItemDescriptor> Item;
	FString ItemPath;
	/** Item was picked in the item list (generators, vehicles): it replaces whatever is in the slot */
	bool bChosen = false;
};

/** A saved teleport location */
struct FPTTeleport
{
	int32 Id = 0;
	FString Name;
	FVector Location = FVector::ZeroVector;
	float Yaw = 0.f;
};

/** One resource type found on the map (for the resource filter) */
struct FPTResourceType
{
	FString ClassName;
	FText Name;
	UTexture2D* Icon = nullptr;
	int32 Count = 0;
	/** nodes with a miner / extractor on them */
	int32 Used = 0;
	/** per minute if every node had the best extractor at 250 % (Miner Mk.3 / Oil Extractor / Resource Well) */
	float MaxRate = 0.f;
	/** what the extractors on these nodes produce right now, per minute */
	float CurrentRate = 0.f;
	/** liquid or gas: rates are in m³ */
	bool bFluid = false;
};

/** One entry of the research browser (milestones, MAM, alternates, ...) */
struct FPTSchematicEntry
{
	TSubclassOf<UFGSchematic> Class;
	FText Name;
	FText Info;
	FString SearchText;
	UTexture2D* Icon = nullptr;
	/** ESchematicType */
	uint8 Type = 0;
};

/** another world to take blueprints and categories from (PTBlueprints.cpp) */
struct FPTSavedSorting
{
	FString World;
	/** remembered categories (json), empty if none */
	FString File;
	/** the world's blueprint folder, empty if none */
	FString Folder;
	FDateTime Saved;
	int32 Categories = 0;
	int32 Blueprints = 0;
	/** blueprint files there that this world does not have */
	int32 NewBlueprints = 0;
};

/**
 * Pioneer Toolkit: owns the menu, the HUD overlay and every cheat toggle.
 * Single player only (the menu calls the game directly).
 */
/** A menu switch that can be a favorite (2.0.1, PTFavoriteToggles.cpp): registered by SPTMenu::MakeToggle while the
 *  menu is built, found by the LOCTEXT key of its label. Get / Set belong to the menu that registered it: only used
 *  while Owner (that menu) is alive. */
struct FPTToggleEntry
{
	FText Label;
	FText Tooltip;
	TFunction<bool()> Get;
	TFunction<void(bool)> Set;
	/** menu page it is on (SPTMenu tab index), -1 = a side panel */
	int32 Page = -1;
	TWeakPtr<class SWidget> Owner;
};

UCLASS()
class PIONEERTOOLKIT_API APTSubsystem : public AModSubsystem
{
	GENERATED_BODY()

public:
	APTSubsystem();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;

	// Menu
	void OpenMenu();
	/** menu language ("auto" or a code); changing it rebuilds the menu next frame */
	const FString& GetLanguageSetting() const { return Settings.Language; }
	void SetLanguage(const FString& Setting);
	/** menu layout (EPTMenuLayout) and side of the edge bar: saved, the menu is built again before the next frame */
	void SetMenuLayout(int32 Layout);
	void SetMenuEdgeRight(bool bRight);
	/** look of the menu (PTTheme::EId): saved, menu and toolkit windows are built again before the next frame */
	void SetMenuTheme(int32 Theme);
	/** the new menu opens its language panel (after a language change) */
	bool bOpenLanguagePanelOnBuild = false;
	/** game pause menu (Esc) opened / closed (UPTPauseMenuWatcher): our on-screen widgets move under the game UI while it is open */
	void SetPauseMenuOpen(bool bOpen);
	/** ring / edge bar: the bars and Iris lie below the menu (it would be covered by them), with the window above it.
	    Called every tick, does nothing while the layers are right */
	void UpdateBarLayers();
	/** puts a toolkit widget on screen on its layer (behind the pause menu while that is open) */
	void AddOverlay(class UGameViewportClient* Viewport, const TSharedRef<SWidget>& Container, int32 ZOrder);
	/** builds the menu once without showing it (after loading), so opening it is only showing it */
	void PrewarmMenu();
	/** bForPopup: a game popup took over, leave cursor and focus to it */
	void CloseMenu(bool bForPopup = false);
	/** Close on the next tick (safe to call from inside the menu's own events) */
	void RequestCloseMenu() { bPendingClose = true; }
	bool IsMenuOpen() const { return bMenuOpen; }
	/** Name of the local player (shown on top of the menu) */
	FString GetLocalPlayerName() const;

	// Movement
	/** Fly switched on in the menu (double space re-starts flying after landing) */
	bool IsFlyEnabled() const { return Settings.bFlyEnabled; }
	void SetFly(bool bEnable);
	// multiplayer: only the machine that owns the world (single player, host) may change it
	bool IsJoinedClient() const;
	/** Joined client: our multiplayer bridge to the server, null when the server does not have the toolkit */
	class UPTRemoteCallObject* GetServerRco() const;
	/** Joined client, server without the toolkit */
	static FText NoServerModText();
	// ---- admin panel (1.1.9): what joined clients may use. The host / dedicated server admins can use everything.
	/** EPTPerm bits joined clients may not use: the host's own setting, on a client the server's */
	uint64 GetClientDenied() const;
	/** host: saves and sends it; dedicated server admin: asks the server */
	void SetClientDenied(uint64 Denied);
	void SetClientAllowed(EPTPerm Perm, bool bAllowed);
	/** this machine is a joined client and the host forbids it (always false for host, single player, server admins) */
	bool IsPermDenied(EPTPerm Perm) const;
	/** IsPermDenied + a short note on screen: use at the start of a client action */
	bool BlockedByHost(EPTPerm Perm);
	/** this player may open the admin panel: the host of a multiplayer game, or a server admin on a dedicated server */
	bool CanEditPermissions() const;
	bool IsLocalServerAdmin() const;
	void OpenAdminPanel();
	void CloseAdminPanel();
	/** Host: a joined client changed a world-wide setting (through UPTRemoteCallObject) */
	void SetGlobalFromClient(EPTGlobal Key, float Value);
	/** own hoverpack values on every hoverpack, each by its player's switch and values */
	void ApplyHoverpack();
	/** Host: a joined client asked for a one-off action (unlocks, items); done as if that player clicked it here */
	/** OutDone: how much it really changed (items, slots; else 1), 0 = nothing happened (activity log) */
	FText DoActionForClient(EPTAction Action, UClass* Class, int32 Amount, AFGCharacterPlayer* Player, int32& OutDone);
	/** Player is currently in the air in fly mode */
	bool IsFlying() const;
	bool IsNoClip() const { return Settings.bNoClip; }
	void SetNoClip(bool bEnable);
	int32 GetFlyPresetIndex() const { return Settings.ActiveFlyPreset; }
	void SetFlyPresetIndex(int32 Index);
	/** fly speed panel: change one preset's speed (m/s, capped), or all back to the defaults */
	void SetFlyPresetSpeed(int32 Index, float Speed);
	void ResetFlyPresetSpeeds();
	const FPTFlyPreset* GetActiveFlyPreset() const;
	bool IsGod() const;
	void SetGod(bool bEnable);
	void HealPlayer();
	/** heals GetActingPlayer() on the host / server (a joined client sends EPTAction::Heal instead) */
	void HealActingPlayer();
	/** Player card: your own pioneer's camera, first or third person (only this PC, nothing saved; PTPlayerExtras.cpp) */
	bool IsThirdPerson() const;
	void SetThirdPerson(bool bEnable);
	/** loads blueprint files that were put into the world's blueprint folder while playing (host / single player only,
	 *  PTBlueprints.cpp); returns the text for the menu */
	FText ReloadBlueprints();
	/** blueprint categories of every world played with the toolkit, one file per world in
	 *  Saved/PioneerToolkit_BlueprintCategories/ (PTBlueprints.cpp). Remember: this world's, written on start and when
	 *  the pause menu opens, only if it has categories and changed. List: the other worlds, newest first. */
	void RememberBlueprintSorting();
	TArray<struct FPTSavedSorting> ListSavedBlueprintSortings() const;
	/** on request: copies the blueprint files this world lacks from the chosen world's folder (never overwrites),
	 *  loads them, then puts them into that world's categories if those were remembered */
	FText ImportFromWorld(const struct FPTSavedSorting& Source);
	/** the category part; Moved/NewCats tell what changed, returns an error text or empty */
	FText ApplySavedBlueprintSorting(const FString& File, int32& OutMoved, int32& OutNewCats);
	bool GetNoFallDamage() const { return Settings.bNoFallDamage; }
	void SetNoFallDamage(bool bEnable);
	bool GetNoAmmo() const { return Settings.bNoAmmo; }
	bool GetSinkEverything() const { return Settings.bSinkEverything; }
	void SetSinkEverything(bool bEnable);
	/** Dimensional depot upload at the rate of a belt tier (uploaders in the world and the inventory upload); host only */
	bool GetDepotUploadFast() const { return Settings.bDepotUploadFast; }
	void SetDepotUploadFast(bool bEnable);
	/** 1..6 = Mk.1 .. Mk.6 */
	int32 GetDepotUploadTier() const { return Settings.DepotUploadTier; }
	void SetDepotUploadTier(int32 Tier);
	/** freight platforms keep taking in and giving out while a train is loaded / unloaded (PTTrainStations.cpp); host only */
	bool GetTrainStationsRun() const { return Settings.bTrainStationsRun; }
	void SetTrainStationsRun(bool bEnable);
	void ApplyTrainStations();
	/** faster build menu: faster opening and search (on by default) */
	bool GetFastBuildMenuSearch() const { return Settings.bFastBuildMenuSearch; }
	void SetFastBuildMenuSearch(bool bEnable);
	/** items per minute of a belt tier (1..6): 60, 120, 270, 480, 780, 1200 */
	static int32 GetBeltRate(int32 Tier);
	/** adds / removes the items the AWESOME Sink normally refuses (PTSink.cpp) */
	void ApplySinkEverything();
	bool GetTrashEverything() const { return Settings.bTrashEverything; }
	bool GetNoRadiation() const { return Settings.bNoRadiation; }
	void SetNoRadiation(bool bEnable);
	/** "Hoverpack": own speed, sprint speed, acceleration, friction and search radius (PTHoverpack.cpp) */
	bool GetHoverpack() const { return Settings.bHoverpack; }
	void SetHoverpack(bool bEnable);
	/** the value in use for the sliders (m, m/s, m/s2): the player's own or the game's */
	float GetHoverpackValue(EPTHoverValue Value) const;
	void SetHoverpackValue(EPTHoverValue Value, float NewValue);
	void ResetHoverpackValues();
	/** the game's search radius: the slider starts there */
	float GetHoverpackGameRadius() const { return HoverGameRadius; }
	/** speed (m/s) that can be reached: friction eats the acceleration up at some point */
	float GetHoverpackReachableSpeed() const;
	bool GetBeltLengthUnlimited() const { return Settings.bBeltLengthUnlimited; }
	void SetBeltLengthUnlimited(bool bEnable);
	/** kinds of "Unlimited length": 0 belts, 1 pipes, 2 lifts, 3 power wires, 4 vehicle paths, 5 railways */
	static constexpr int32 NumLengthTypes = 6;
	bool IsLengthTypeShown(int32 Type) const { return Settings.bLengthType[FMath::Clamp(Type, 0, NumLengthTypes - 1)]; }
	/** main switch on and this kind checked */
	bool IsLengthTypeOn(int32 Type) const { return Type >= 0 && Type < NumLengthTypes && Settings.bBeltLengthUnlimited && Settings.bLengthType[Type]; }
	int32 GetLengthTypeCount() const { int32 N = 0; for (int32 i = 0; i < NumLengthTypes; ++i) N += Settings.bLengthType[i] ? 1 : 0; return N; }
	/** the only kind still checked can not be unchecked; returns false then */
	bool SetLengthTypeShown(int32 Type, bool bShown);
	bool GetStubbyLifts() const { return Settings.bStubbyLifts; }
	void SetStubbyLifts(bool bEnable);
	/** extractors on nodes are placed on the 1 m world grid (PTExtractorGrid.cpp asks while a hologram is placed) */
	bool GetExtractorWorldGrid() const { return Settings.bExtractorWorldGrid; }
	void SetExtractorWorldGrid(bool bEnable) { Settings.bExtractorWorldGrid = bEnable; Settings.Save(); }
	/** Vehicles card: 0 vehicle curves, 1 vehicle uphill, 2 train curves, 3 train uphill */
	bool GetVehicleSpeedOption(int32 Index) const;
	void SetVehicleSpeedOption(int32 Index, bool bEnable);
	/** menu row of the Vehicles card, Kind 0 curves, 1 uphill: on while vehicles or trains have it.
	    Switching it on turns it on for both, off for both (which of them: side panel, SetVehicleSpeedOption). */
	bool GetVehicleSpeedRow(int32 Kind) const { return GetVehicleSpeedOption(Kind) || GetVehicleSpeedOption(Kind + 2); }
	void SetVehicleSpeedRow(int32 Kind, bool bEnable);
	// Mass upgrade tool
	bool GetMassUpgradeTool() const { return Settings.bMassUpgradeTool; }
	/** off: the tool also leaves your inventory and hands */
	void SetMassUpgradeTool(bool bEnable);
	FText GiveUpgradeTool();
	/** line at the bottom of the screen while the tool is in your hands (empty otherwise) */
	FText GetUpgradeToolHint() const;
	/** part under the crosshair while the tool is in the hands, and where the crosshair hits it (HUD marker) */
	AActor* GetUpgradeToolTarget(FVector& OutHit) const { OutHit = UpgradeToolHit; return UpgradeToolTarget.Get(); }
	/** belt hologram length limit (PTBuildLimits.cpp) */
	void ApplyBeltLength();
	void TickLengthHolograms();
	/** tells the vehicle path hologram hook the normal segment length (0 = long paths off) */
	void UpdateLongPathNormalMax();
	void SetTrashEverything(bool bEnable);
	/** every item discardable while "sink everything" or "trash everything" is on */
	void ApplyDiscardOverride();
	void SetNoAmmo(bool bEnable);
	bool GetOneHitKill() const { return Settings.bOneHitKill; }
	void SetOneHitKill(bool bEnable);
	bool GetShowEnemyHealth() const { return Settings.bShowEnemyHealth; }
	/** local player controller (for widgets that project world positions) */
	APlayerController* GetLocalPlayerController() const { return GetLocalPC(); }
	void SetShowEnemyHealth(bool bEnable) { Settings.bShowEnemyHealth = bEnable; Settings.Save(); }
	bool GetShowFriendlyHealth() const { return Settings.bShowFriendlyHealth; }
	/** creature kinds of the game (descriptors) plus the ones met in the world, sorted by name (PTCreatures.cpp) */
	TArray<FPTCreatureType> GetCreatureTypes(bool bPassive);
	/** the kind of this creature class (added on first sight) */
	const FPTCreatureType& GetCreatureType(UClass* CreatureClass);
	bool IsCreatureTypeShown(const FString& ClassName) const { return !Settings.HiddenCreatures.Contains(ClassName); }
	void SetCreatureTypeShown(const FString& ClassName, bool bShown);
	void SetAllCreatureTypesShown(bool bPassive, bool bShown);
	/** the game's own creature settings (PTCreatures.cpp), read from and written to the game, so both menus show the same.
	 *  Hostility: the option "Creature Hostility" (Options > Gameplay, per player): 0 default, 1 passive, 2 retaliate. */
	int32 GetCreatureHostility() const;
	void SetCreatureHostility(int32 Mode);
	/** the game option "Arachnophobia Mode" (Options > Gameplay, per player): stingers shown as cats */
	bool GetArachnophobiaMode() const;
	void SetArachnophobiaMode(bool bOn);
	/** sliders for the game's own options (PTGameSliders.cpp), e.g. "FG.FOV" (Field of view) and "FG.FirstPersonFOVModifier"
	 *  (First Person Equipment Scale), both Options > Video, per player. Read and written like the creature options, so the toolkit
	 *  and the game's menu always show the same value. Values as the game's menu shows them. Nothing is kept in PioneerToolkit.json. */
	float GetGameSlider(const FString& Id, float Fallback) const;
	void SetGameSlider(const FString& Id, float Value);
	/** range and decimals of the game's own slider; false if the game has no such slider */
	bool GetGameSliderRange(const FString& Id, float& OutMin, float& OutMax, int32& OutDigits) const;

	// Photo mode and screenshots (PTPhotoMode.cpp): in the game's photo mode, and while the game hides its HUD,
	// the toolkit's widgets on screen are hidden too
	bool GetHideHudForShots() const { return bHideHudForShots; }
	/** hides the game's HUD (the game's own "hide all HUD") and the toolkit's widgets, for screenshots */
	void SetHideHudForShots(bool bHide);
	/** opens the game's photo mode (next frame, after the menu closed) */
	void RequestPhotoMode() { bPhotoModePending = true; }
	UFUNCTION()
	void OnPhotoModeToggled(bool bOn);
	UFUNCTION()
	void OnGameHudHiddenChanged(bool bHudHidden);
	void SetShowFriendlyHealth(bool bEnable) { Settings.bShowFriendlyHealth = bEnable; Settings.Save(); }

	// Factory
	bool GetNoCost() const;
	void SetNoCost(bool bEnable);
	bool GetNoPower() const;
	void SetNoPower(bool bEnable);
	bool GetNoFuel() const;
	void SetNoFuel(bool bEnable);

	// World
	bool IsGamePausedPT() const;
	void SetGamePausedPT(bool bPause);
	bool IsTimeOfDayPaused() const;
	void SetTimeOfDayPaused(bool bPause);
	float GetTimeOfDayHours() const;
	void SetTimeOfDayHours(float Hours);

	// Resource nodes
	/** all nodes impure / normal / pure: 0 impure, 1 normal, 2 pure, -1 off (only one at a time) */
	int32 GetAllNodesPurity() const { return Settings.AllNodesPurity; }
	/** on: this purity replaces any other one that was on; off: only if this one is on (originals come back) */
	void SetAllNodesPurity(int32 Purity, bool bEnable);
	/** purity the menu's switch uses (side panel): the one that is on, else the last one picked */
	int32 GetNodePurityChoice() const { return Settings.AllNodesPurity >= 0 ? Settings.AllNodesPurity : Settings.NodePurityChoice; }
	/** picks the purity; if one is on, the nodes switch to it right away */
	void SetNodePurityChoice(int32 Purity);
	bool GetNodeUpgradeEnabled() const { return Settings.bNodeUpgradeEnabled; }
	void SetNodeUpgradeEnabled(bool bEnable);
	/** fill / trash buttons on machine and container windows (multiplayer: the host's setting) */
	void SetInfButtons(bool bEnable);
	/** unlock buttons in the MAM and the HUB (world setting, the host decides) */
	bool GetUnlockButtons() const { return Settings.bUnlockButtons; }
	void SetUnlockButtons(bool bEnable);

	// Game speed (time dilation); "active" is not saved, every game starts at 1x
	bool IsGameSpeedActive() const;
	void SetGameSpeedActive(bool bActive);
	float GetGameSpeed() const;
	void SetGameSpeed(float Speed);
	// Weather: 0 = game default, 1.. = forced weather (kept until switched back)
	static int32 GetWeatherCount();
	static FString GetWeatherName(int32 Index);
	static FString GetWeatherIcon(int32 Index);
	int32 GetForcedWeather() const;
	void SetForcedWeather(int32 Index);

	bool GetShowGameSpeedHud() const { return Settings.bShowGameSpeedHud; }
	void SetShowGameSpeedHud(bool bShow) { Settings.bShowGameSpeedHud = bShow; Settings.Save(); }

	// Stopwatch (real time, not affected by game speed)
	bool IsStopwatchRunning() const { return bStopwatchRunning; }
	/** Key: start (from 0) or stop */
	void ToggleStopwatch();
	void ResetStopwatch();
	double GetStopwatchSeconds() const;
	/** Running, or stopped less than the "show after stop" time ago */
	bool ShouldShowStopwatch() const;

	// Key bindings (PTKeys.cpp), Index = PTBind
	FPTKeyCombo GetBinding(int32 Index) const;
	/** Sets a key; another action with the same one loses it. Returns a note for the player: refused (key of menu /
	    Node Upgrade / chat) or set, but the game uses it too; empty = nothing to say */
	FText SetBinding(int32 Index, const FPTKeyCombo& Combo);
	FText GetBindingName(int32 Index) const;
	/** removes the keys of all actions that may be without one (not menu, Node Upgrade, chat), or only the fly keys */
	void ClearBindings(bool bOnlyFly);
	/** Does this press (key + what is held) belong to the binding? Extra Ctrl / Shift / Alt is fine unless another binding fits better */
	bool IsBindingFor(int32 Index, const FPTKeyCombo& Pressed) const;
	/** The menu waits for a new key for this binding (again = cancel) */
	void ToggleKeyCapture(int32 Index);
	void StopKeyCapture();
	bool IsCapturingKey(int32 Index) const { return CapturingBinding == Index; }
	/** text of a key button: the key, "None", or what is held while waiting */
	FText GetKeyButtonText(int32 Index) const;
	/** note under a key row for a few seconds after setting it */
	FText GetKeyMessage(int32 Index) const;
	// called by the input processor in PTKeys.cpp; true = nobody else gets the press
	bool HandleKeyInput(const FPTKeyCombo& Pressed, bool bRepeat);
	void HandleKeyReleased(const FKey& Key);
	void TickKeyCapture();

	// Research
	bool GetNoResearchTime() const;
	void SetNoResearchTime(bool bEnable);
	/** Effective hard drive research time in seconds */
	float GetHardDriveTime() const;
	void SetHardDriveTime(float Seconds);
	/** Returns a short result text for the menu */
	FText CompleteCurrentMilestone();
	FText UnlockAllMilestones();
	FText UnlockAllResearch();
	FText UnlockAllAlternates();
	FText UnlockAllAwesomeShop();
	/** Removes the fog on the whole map (saved with the game) */
	FText RevealMap();
	const TArray<FPTSchematicEntry>& GetSchematicList();
	/** only the Blueprint Designers (all Mk) and blueprints, nothing else of their milestones */
	FText UnlockBlueprintDesigners();
	bool IsSchematicUnlocked(TSubclassOf<UFGSchematic> Schematic) const;
	/** changes whenever the set of researched schematics changes (the research lists sort themselves again) */
	int32 GetPurchasedRevision() const { return PurchasedRevision; }
	FText UnlockSchematic(TSubclassOf<UFGSchematic> Schematic);
	/** Takes a schematic back (also removes the recipes it gave, unless another unlocked schematic gives them too) */
	FText UnresearchSchematic(TSubclassOf<UFGSchematic> Schematic);
	/** "Alternate recipes" window (UI/SPTAltRecipes), opened from the Research browser; closes with the menu */
	void OpenAltRecipes();
	void CloseAltRecipes();
	bool IsAltRecipesOpen() const;

	// Session statistics (2.0.1, PTSessionStats.cpp, UI/SPTSessionStats)
	/** own window on top of the hidden menu (World page, playtime popup, its key); opens the menu when it is closed */
	void OpenSessionStats();
	/** Session statistics on / off (off: the toolkit counts nothing, the window and the popup line are gone) */
	bool GetStatsOn() const;
	void SetStatsOn(bool bOn);
	/** back to the menu, or closes the menu too when the window was opened with its key */
	void CloseSessionStats();
	bool IsSessionStatsOpen() const;
	/** the numbers for the window: true = the game's statistics are in OutSession / OutSave (single player / host: read
	    now; joined client: the server's last answer). bOutNoServerMod: joined a server without the toolkit. */
	bool GetSessionStats(FPTStatsData& OutSession, FPTStatsData& OutSave, bool& bOutNoServerMod);
	/** joined client: asks the server for new numbers (the answer comes later) */
	void RequestSessionStats();

	// Player list (2.0.1, PTPlayerList.cpp, UI/SPTPlayerList): "Players" button in the menu's title line (multiplayer)
	/** own window above the menu (the menu stays visible), closes with the menu */
	void OpenPlayerList();
	void ClosePlayerList();
	bool IsPlayerListOpen() const;
	/** new numbers for the window: host builds them now, a joined client asks the server (the answer comes later).
	    false = joined a server without the toolkit (only names, colors and ping are known) */
	bool RequestPlayerList();

	// Activity log (2.0.1, PTActivity.cpp, UI/SPTActivityLog): "Activity log" button in the purple admin line of the menu
	/** own window above the menu (host and server admins), closes with the menu */
	void OpenActivityLog();
	void CloseActivityLog();
	bool IsActivityLogOpen() const;
	/** server admin: asks the server for new entries (the answer comes later); false = the server has no toolkit */
	bool RequestActivity();
	/** the server has more entries than one answer: the window asks again soon */
	void ActivityLogWantsMore();
	/** host: record at all / also building lines (saved, applied right away) */
	void SetActivityLogEnabled(bool bOn);
	void SetActivityLogBuild(bool bOn);

	// Items
	const TArray<FPTItemEntry>& GetItemList();
	/** multiplayer: the host's item classes (a joined client has only the ones loaded so far, e.g. no hoverpack) */
	static void CollectGivableItemPaths(TArray<FString>& OutPaths);
	void ReceiveItemPaths(const TArray<FString>& Paths, bool bLast);
	bool bItemPathsRequested = false;
	FText GiveItem(TSubclassOf<UFGItemDescriptor> ItemClass, int32 Amount);
	FText AddInventorySlots(int32 Amount);
	int32 GetInventorySlotCount() const;
	// Clear inventory (PTClearInventory.cpp, 2.0.1): button next to the trash can of the game's inventory window
	/** empties the main inventory of the acting player (not equipment); joined client: asks the server */
	FText ClearInventory();
	/** stacks in our main inventory (for the confirmation text) */
	int32 CountInventoryStacks() const;
	/** asks with the game's popup, then ClearInventory() */
	void RequestClearInventory();
	UFUNCTION()
	void OnClearInventoryPopupClosed(bool bConfirmed);
	bool GetClearInventoryButton() const { return Settings.bClearInventoryButton; }
	void SetClearInventoryButton(bool bEnable) { Settings.bClearInventoryButton = bEnable; Settings.Save(); }
	bool IsFavoriteItem(const FString& ClassName) const { return Settings.FavoriteItems.Contains(ClassName); }
	/** Marks / unmarks; new favorites go to the end, the others move up when one is removed */
	void ToggleFavoriteItem(const FString& ClassName);
	const TArray<FString>& GetFavoriteItems() const { return Settings.FavoriteItems; }
	/** New favorites order (drag in the favorites panel): favorites bar and item list follow. false = nothing changed */
	bool SetFavoriteItemOrder(const TArray<FString>& Order);
	/** Changes whenever the favorites change (the on-screen bar rebuilds then) */
	int32 GetFavoritesRevision() const { return FavoritesRevision; }

	// Favorite switches + quick bar (2.0.1, PTFavoriteToggles.cpp)
	/** the menu registers each switch while it is built (first one with a key wins within one menu) */
	void RegisterToggle(const FString& Key, FPTToggleEntry&& Entry);
	/** nullptr when unknown or its menu is gone */
	const FPTToggleEntry* FindToggle(const FString& Key) const;
	bool IsFavoriteToggle(const FString& Key) const { return Settings.FavoriteToggles.Contains(Key); }
	/** star on a switch: marks / unmarks (new ones at the end, at most FPTSettings::MaxFavoriteToggles) */
	void ToggleFavoriteToggle(const FString& Key);
	const TArray<FString>& GetFavoriteToggles() const { return Settings.FavoriteToggles; }
	/** new order (drag on the Quick page); false = nothing changed */
	bool SetFavoriteToggleOrder(const TArray<FString>& Order);
	/** a switch was clicked (menu, Quick page or bar): counts for "most used", older clicks fade */
	void CountToggleUse(const FString& Key);
	/** the most used switches that the current menu knows, best first (bSkipFavorites: leave favorites out) */
	TArray<FString> GetMostUsedToggles(int32 Max, bool bSkipFavorites) const;
	/** what the quick bar shows now (source and count from the settings) */
	TArray<FString> GetQuickBarToggles() const;
	/** quick bar button: flips the switch, counts and saves */
	void UseToggleFromBar(const FString& Key);
	/** game update protection: the switch is off for this game session (red and locked in the menu and on the bar) */
	static bool IsToggleLocked(const FString& Key);
	/** saves the click counts if any changed (menu closed) */
	void SaveToggleUsageIfDirty();
	/** changes when favorites, the bar settings or the registered switches change */
	int32 GetToggleRevision() const { return ToggleRevision; }
	void BumpToggleRevision() { ++ToggleRevision; }

	// World
	bool GetNoFog() const { return Settings.bNoFog; }
	// Collectibles on the map (PTCollectibles.cpp)
	static constexpr int32 NumCollectibleTypes = 6;
	static FText GetCollectibleName(int32 Type);
	static FLinearColor GetCollectibleColor(int32 Type);
	/** the game's item icon (somersloop, hard drive, ...) */
	static class UTexture2D* GetCollectibleIcon(int32 Type);
	void SetAllCollectiblesShown(bool bShow);
	bool GetShowCollectibles() const { return Settings.bShowCollectibles; }
	void SetShowCollectibles(bool bShow);
	bool IsCollectibleShown(int32 Type) const { return Type >= 0 && Type < NumCollectibleTypes && Settings.bCollectibleShown[Type]; }
	void SetCollectibleShown(int32 Type, bool bShow);
	/** known collectibles of this type that are still there */
	int32 GetCollectibleCount(int32 Type) const;
	const TMap<FString, FPTCollectible>& GetCollectibles() const { return Collectibles; }
	/** the toolkit subsystem of the world of this object (nullptr while loading) */
	static APTSubsystem* Get(const UObject* WorldContext);

	bool GetShowResourcesOnMap() const { return Settings.bShowResourcesOnMap; }
	void SetShowResourcesOnMap(bool bShow);
	/** All resource types of the nodes in the world, sorted by name (built when asked) */
	TArray<FPTResourceType> GetResourceTypes();
	bool IsResourceTypeShown(const FString& ClassName) const { return !Settings.HiddenResources.Contains(ClassName); }
	void SetResourceTypeShown(const FString& ClassName, bool bShown);
	void SetAllResourceTypesShown(bool bShown);
	/** 0 = impure, 1 = normal, 2 = pure */
	bool IsResourcePurityShown(int32 Purity) const { return Settings.bResPurity[FMath::Clamp(Purity, 0, 2)]; }
	void SetResourcePurityShown(int32 Purity, bool bShown);
	void SetNoFog(bool bEnable);

	// Display
	bool GetShowFps() const { return Settings.bShowFps; }
	bool GetShowTimeBar() const { return Settings.bShowTimeBar; }
	void SetShowTimeBar(bool bShow) { Settings.bShowTimeBar = bShow; Settings.Save(); }
	/** values of the time bar: 0 = session, 1 = in-game, 2 = local time */
	bool IsTimeBarPartShown(int32 Part) const { return Settings.bTimeBarPart[FMath::Clamp(Part, 0, 2)]; }
	int32 GetTimeBarPartCount() const { return (Settings.bTimeBarPart[0] ? 1 : 0) + (Settings.bTimeBarPart[1] ? 1 : 0) + (Settings.bTimeBarPart[2] ? 1 : 0); }
	/** the only value still shown can not be hidden (the bar would be empty); returns false then */
	bool SetTimeBarPartShown(int32 Part, bool bShown)
	{
		Part = FMath::Clamp(Part, 0, 2);
		if (!bShown && Settings.bTimeBarPart[Part] && GetTimeBarPartCount() <= 1) return false;
		Settings.bTimeBarPart[Part] = bShown;
		Settings.Save();
		return true;
	}
	void SetShowFps(bool bShow);
	bool GetShowFlyHud() const { return Settings.bShowFlyHud; }
	void SetShowFlyHud(bool bShow);
	bool GetBlueprintTabButton() const { return Settings.bBlueprintTabButton; }
	void SetBlueprintTabButton(bool bShow);
	float GetFps() const { return SmoothedFps; }

	/** Playtime popup under the time bar (click on Session, 1.1.6). Times are read live while it is shown,
	    the rest (phase, milestones, buildings, days) once when it opens. */
	struct FSaveStats
	{
		FText Phase;          // space elevator phase (empty: unknown)
		int32 Milestones = 0; // unlocked milestones
		int32 Buildings = 0;  // built buildings, foundations and walls included
	};
	/** whole playtime of this save (also earlier sessions) and the part since it was loaded, in real seconds:
	    the game counts its playtime in game time, which Game speed (time dilation) speeds up; the subsystem takes
	    that extra time off the game's counter again (Tick), so the saved playtime stays real from 1.1.6 on */
	int32 GetSavePlaySeconds() const;
	int32 GetSessionPlaySeconds() const;
	/** seconds since the game saved last in this session (-1 = not yet), until the next autosave (-1 = off) */
	float GetSecondsSinceSave() const;
	float GetSecondsToAutosave() const;
	/** whole Steam playtime of Satisfactory in seconds (Steam's file, read once, plus this run), -1 = not known (Epic, no Steam) */
	int32 GetSteamPlaySeconds() const;
	FSaveStats GetSaveStats() const;
	/** a click the menu did not use (the menu lies above the time bar): true when it opened / closed the popup */
	bool HandleTimeBarClick(const FVector2D& ScreenPos);

	/** Game windows of one kind (0 = MAM node info, 1 = HUB) currently alive */
	const TArray<TWeakObjectPtr<class UUserWidget>>& GetGameUIWidgets(bool bHub) const { return GameUIWidgets[bHub ? 1 : 0]; }
	/** same by number: 0 = MAM node info, 1 = HUB, 2 = build menu, 3 = blueprint page of the build menu */
	const TArray<TWeakObjectPtr<class UUserWidget>>& GetGameUIWidgetsOfKind(int32 Kind) const { return GameUIWidgets[FMath::Clamp(Kind, 0, 4)]; }
	/** MAM node info: our unlock button sits inside the game's box (between the costs and "missing materials") */
	bool HasMamButtonInjected(class UUserWidget* NodeInfo) const;
	/** MAM research tree: locked (its item not found yet)? Unlock it as if the item had been found */
	bool IsResearchTreeLocked(TSubclassOf<class UFGResearchTree> Tree) const;
	FText UnlockResearchTree(TSubclassOf<class UFGResearchTree> Tree);

	// Fill / trash buttons on machine and container windows (PTInfinite.cpp)
	/** machine or container that may get the buttons */
	bool CanUseInf(AActor* Building) const;
	/** true = one button pair for the whole inventory (containers), false = one per slot */
	bool IsInfWholeInventory(AActor* Building) const;
	/** wheeled vehicles (tractor, truck, explorer): fuel slot only */
	bool IsInfVehicle(const AActor* Building) const;
	/** inventories of the building the buttons work on (not the power shard / somersloop slots) */
	void GetInfInventories(AActor* Building, TArray<class UFGInventoryComponent*>& Out) const;
	EPTInfMode GetInfMode(class UFGInventoryComponent* Inventory, int32 Slot) const;
	void SetInfMode(class UFGInventoryComponent* Inventory, int32 Slot, EPTInfMode Mode);
	/** item shown on the fill button: what is in the slot, what it is meant for, or what was in it before */
	TSubclassOf<class UFGItemDescriptor> GetInfItem(class UFGInventoryComponent* Inventory, int32 Slot) const;
	int32 GetInfCount(EPTInfMode Mode) const;
	/** fill / trash list (side panel on the Factory page): the jobs as they are kept anyway, nothing is searched.
	    The revision changes when a job is added, removed or gets another item: the panel is only rebuilt then. */
	const TArray<FPTInfEntry>& GetInfEntries() const { return InfEntries; }
	int32 GetInfPendingNum() const { return InfPending.Num(); }
	int32 GetInfRevision() const { return InfRevision; }
	/** name of a machine, container or vehicle as the game shows it ("Constructor") */
	FText GetInfBuildingName(const AActor* Building) const;
	void ClearInfAll();
	/** stops several jobs and saves the list once ("Stop all" of a machine type) */
	void StopInfJobs(const TArray<TPair<TWeakObjectPtr<class UFGInventoryComponent>, int32>>& Jobs);
	/** items the slot accepts (fuel list of generators and vehicles), sorted by name */
	void GetInfCandidates(class UFGInventoryComponent* Inventory, int32 Slot, TArray<TSubclassOf<class UFGItemDescriptor>>& Out);
	/** item picked in the list (nullptr = automatic: what is in the slot) */
	TSubclassOf<class UFGItemDescriptor> GetInfChosen(class UFGInventoryComponent* Inventory, int32 Slot) const;
	void SetInfChosen(class UFGInventoryComponent* Inventory, int32 Slot, TSubclassOf<class UFGItemDescriptor> Item);

	// Chat
	bool GetOwnChat() const { return Settings.bOwnChat; }
	void SetOwnChat(bool bEnable);
	/** Opens the toolkit chat input (Enter while playing) */
	bool TryOpenChatFromKey();
	void OpenChat();
	void CloseChat();
	void SendChat(const FString& Text);
	const TArray<FString>& GetChatHistory() const { return ChatHistory; }
	const TArray<FPTChatLine>& GetChatLines() const { return ChatLines; }
	int32 GetChatRevision() const { return ChatRevision; }
	/** Chat preview while the menu is open (to see size / font changes live) */
	bool IsChatPreview() const { return bChatPreview; }
	void SetChatPreview(bool bEnable) { bChatPreview = bEnable; }
	/** Where the game's own chat window sits (for the position "Original"). False if not known yet. */
	bool GetGameChatRect(const FVector2D& Screen, FVector2D& OutPos, FVector2D& OutSize) const;

	// Teleport (Saved/PioneerToolkit_Teleports.json, same list for every save: it is the same map)
	const TArray<FPTTeleport>& GetTeleports() const { return Teleports; }
	/** Changes on every add / rename / delete / favorite / order change */
	int32 GetTeleportRevision() const { return TeleportRevision; }
	FText SaveCurrentLocation(const FString& Name);
	void RenameTeleport(int32 Id, const FString& NewName);
	void DeleteTeleport(int32 Id);
	FText TeleportToLocation(int32 Id);
	bool IsFavoriteTeleport(int32 Id) const { return FavoriteTeleports.Contains(Id); }
	void ToggleFavoriteTeleport(int32 Id);
	const TArray<int32>& GetFavoriteTeleports() const { return FavoriteTeleports; }
	/** Order of the menu list: starred locations first (in teleport bar order), then the others */
	TArray<int32> GetTeleportDisplayOrder() const;
	/** New list order (drag in the menu): the starred ones in it set the teleport bar order too */
	void SetTeleportOrder(const TArray<int32>& DisplayOrder);
	/** Back to where the player stood before the last teleport */
	bool CanTeleportBack() const { return bHasTeleportBack; }
	FText TeleportBack();
	/** Current player location (cm), false if there is no player */
	bool GetPlayerLocation(FVector& Out) const;

	// Player teleport (Players panel of the Teleport page, PTPlayerTeleport.cpp): go to a player, or bring one here
	// (they are asked and answer with a key; "Others can bring me" off = declined without asking)
	/** the other players of this session (player states, for their names) */
	void GetOtherPlayers(TArray<class APlayerState*>& Out) const;
	/** the outcome arrives as a toast and in GetPlayerTpStatus (from the server on a joined client) */
	void TeleportToPlayer(class APlayerState* Target);
	void BringPlayer(class APlayerState* Target);
	bool GetBlockTeleportRequests() const { return Settings.bBlockTeleportRequests; }
	void SetBlockTeleportRequests(bool bBlock);
	/** last result of a player teleport (shown in the Players panel too) */
	const FText& GetPlayerTpStatus() const { return PlayerTpStatus; }
	static FText PlayerTpResultText(uint8 Result, const FString& Name);
	/** server side (host / dedicated server): the requests of a player (From), checked there */
	void ServerTeleportToPlayer(class AFGPlayerController* From, class APlayerState* Target);
	void ServerBringPlayer(class AFGPlayerController* From, class APlayerState* Target);
	void ServerBringAnswer(class AFGPlayerController* Answerer, int32 RequestId, uint8 Answer);
	/** tells a player how it went (EPTPlayerTpResult): the host's own player directly, a joined client through its RCO */
	void TellPlayerTp(class AFGPlayerController* PC, uint8 Result, const FString& Name);
	/** this machine's player (from the server's calls, or directly on the host) */
	void ReceiveBringRequest(int32 RequestId, const FString& FromName);
	void ReceivePlayerTpResult(uint8 Result, const FString& Name);
	void ReceivePlayerTpMoved(const FVector& Location, float Yaw, const FVector& From, float FromYaw);

	FPTSettings& GetSettings() { return Settings; }
	const FPTSettings& GetSettings() const { return Settings; }
	void SaveSettings() const { Settings.Save(); }

	// ---- Settings profiles (Settings page, PTProfiles.cpp)
	/** applies the other profile; changes that were not saved in the active one (Save button) are dropped; false = nothing changed */
	bool SwitchSettingsProfile(int32 Index);
	/** new profile from the settings in use (becomes the active one); result: PTProfiles::EResult */
	uint8 AddSettingsProfile(const FString& Name);
	/** deletes the active profile and switches to the first one that is left; result: PTProfiles::EResult */
	uint8 DeleteSettingsProfile();

	// ---- Iris in the game (easter egg, after the rose was found once; PTIris.cpp)
	/** the rose was found: from now on (saved) she can show up in the game */
	void UnlockIris();
	bool GetIrisInGame() const { return Settings.bIrisUnlocked && Settings.bIrisInGame; }
	void SetIrisInGame(bool bOn);
	/** Iris as the player model (PTPlayerModel.cpp), only the look on this PC: -1 = pioneer, 0 = small, 1 = grown-up */
	int32 GetIrisPlayerModel() const { return Settings.IrisPlayerModel; }
	void SetIrisPlayerModel(int32 Model);
	bool GetIrisPioneerMask() const { return Settings.bIrisPioneerMask; }
	void SetIrisPioneerMask(bool bOn);
	/** equipment not shown on the character, only the look. Slot: 0 = head (gas mask), 1 = back (jetpack, hoverpack), 2 = legs (Blade Runners) */
	bool GetHideEquipment(int32 Slot) const;
	void SetHideEquipment(int32 Slot, bool bHide);
	/** Iris wings while a jetpack / hoverpack is equipped (PTIrisWings.h): 0 = off, 1 = angel, 2 = devil */
	int32 GetIrisWings() const { return Settings.IrisWings; }
	/** how Iris talks: 0 friendly, 1 sarcastic, 2 calm, 3 chaotic (saved) */
	int32 GetIrisPersonality() const { return Settings.IrisPersonality; }
	void SetIrisPersonality(int32 Personality);
	/** a sample line of a personality for the Iris page (a milestone, the same line for all four, so the tone is easy to compare) */
	static FText IrisPersonalitySample(int32 Personality);
	void SetIrisWings(int32 Style);
	/** "Her moments" (Iris page) changed: tips / walks count from now with the new interval, then save */
	void OnIrisMomentsChanged(bool bTips, bool bWalks);
	/** brings the local player to the saved look (also after a respawn or an equipment change) */
	void ApplyPlayerModel();
	/** the in-game Iris layer (null before the world has started) */
	class SPTIrisBuddy* GetIrisBuddy() const { return IrisBuddy.Get(); }
	/** next tip in the round (a random start each session) */
	FText NextIrisTip();
	/** texts of her scenes, also used by the test buttons */
	// Personality -1 = the one in the settings (IrisPersonalityNow, kept up to date before every scene)
	static FText IrisJoyText(int32 Kind, int32 Personality = -1); // 0 milestone, 1 research, 2 alternate recipe, 3 Space Elevator phase, 4 HUB upgrade
	static FText IrisTiredText(int32 Kind, int32 Personality = -1); // 0 long session, 1 after midnight, 2 idle
	static FText IrisFallText(int32 Personality = -1);
	static FText IrisPowerText(int32 Personality = -1);
	static FText IrisDoneText(int32 Personality = -1);
	/** after a death: SaveDeaths = deaths in this save (with this one), bAgain = the last one was less than a minute ago,
	    bFall = fall damage just before */
	static FText IrisDeathText(int32 SaveDeaths, bool bAgain, bool bFall, int32 Personality = -1);
	/** the personality of the settings for the static texts above (set in IrisMayShowUp / IrisMayForce / SetIrisPersonality) */
	static int32 IrisPersonalityNow;
	/** back to her default spot (bottom left) */
	void ResetIrisSpot();
	/** the local player took fall damage (damage hook) */
	void OnIrisFallDamage();
	/** a fuse blew (power outage, fuse hook) */
	void OnIrisPowerOut();
	/** the local player died (PTSessionStats::OnLocalDeath): she comments once they are back on their feet */
	void OnIrisLocalDeath(int32 SessionDeaths, int32 SaveDeaths);
	/** after a death, every 0.5 s until the player is alive again (then her comment) or it took too long */
	void CheckIrisDeath();
	UFUNCTION()
	void OnIrisSchematicPurchased(TSubclassOf<UFGSchematic> Schematic);
	UFUNCTION()
	void OnIrisGamePhaseUpdated(class UFGGamePhase* Phase, bool bSuppressNarrativeMessages);
	/** the game is completed (Project Assembly sent off): grown-up Iris claps among balloons */
	UFUNCTION()
	void OnIrisGameCompleted(bool bSuppressNarrativeMessages);

	/** Own notifications (PTGameNotices.cpp): the game's top-left messages and the autosave countdown as toolkit toasts */
	bool GetOwnNotices() const { return Settings.bOwnNotices; }
	void SetOwnNotices(bool bOn);
	/** placing the toast stack (Display page, Move): a sample toast that can be dragged */
	bool IsPlacingNotices() const;
	void SetPlacingNotices(bool bOn);
	/** Machine inspect (PTInspect.cpp): window with the numbers of the machine the player looks at */
	bool GetInspect() const { return Settings.bInspect; }
	void SetInspect(bool bOn) { Settings.bInspect = bOn; Settings.Save(); }
	bool IsInspectPartShown(EPTInspectPart Part) const { return Settings.bInspectPart[(int32)Part]; }
	void SetInspectPart(EPTInspectPart Part, bool bShown);
	void ResetInspectPos();
	/** shows the greeting right away, whatever the date is (also for the dev tools) */
	void ShowGreetingNow();
	UFUNCTION()
	void OnNoticeAutosaveTime(float TimeLeft);
	UFUNCTION()
	void OnNoticeAutosaveFinished();

private:
	bool bWorldStarted = false; // StartWhenLoaded ran
	/** waiting for the background loading: real seconds, and the give-up counter (frames count at most 0.1 s each) */
	float StartWait = 0.f;
	float StartWaitCapped = 0.f;
	void StartWhenLoaded();
	/** settings profile: switches every setting that differs like a click in the menu (PTProfiles.cpp) */
	void ApplySettings(const FPTSettings& Target);
	bool bDedicatedServer = false; // no screen and no local player: only the server part runs (see BeginPlay)
	void TickNodeHint(float RealDelta);
	void TickUpgradeTool();
	bool IsUpgradeToolInHands() const;
	FText UpgradeToolMessage;
	/** part under the crosshair while the tool is in the hands (outlined) */
	TWeakObjectPtr<AActor> UpgradeToolTarget;
	float UpgradeToolTraceTimer = 0.f;
	void SetUpgradeToolTarget(AActor* Target);
	FVector UpgradeToolHit = FVector::ZeroVector;
	double UpgradeToolMessageTime = -100.0;
	bool NodeKeyPressed(class APlayerController* PC);
	float NodeHintTimer = 0.f;
	bool bNodeKeyWasDown = false;
	/** Keeps the item icons alive while the item list shows them (Slate brushes do not hold a GC reference) */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTexture2D>> ItemIcons;

	/** Keeps the schematic icons alive for the research browser */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTexture2D>> SchematicIcons;

	/** Keeps the item classes alive while the list points to them */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UClass>> ItemClasses;

	/** Fall damage curve that is always 0 (No fall damage) */
	UPROPERTY(Transient)
	TObjectPtr<class UCurveFloat> NoFallDamageCurve;
	/** the game's own fall damage curve under ours (Blade Runners), given back when No fall damage goes off */
	TWeakObjectPtr<class UCurveFloat> GameFallDamageCurve;
	void TickPlayerExtras();

	/** Game widgets we know (MAM node info, HUB terminal); loaded once */
	UPROPERTY(Transient)
	TObjectPtr<UClass> MamNodeInfoClass;
	UPROPERTY(Transient)
	TObjectPtr<UClass> HubWidgetClass;
	/** build menu (Widget_BuildMenu) and its Blueprints page (BPW_BlueprintMenu): "Load new blueprints" next to the tabs */
	UPROPERTY(Transient)
	TObjectPtr<UClass> BuildMenuClass;
	UPROPERTY(Transient)
	TObjectPtr<UClass> BlueprintMenuClass;
	/** MAM tree area (Widget_MAMTree_Grid): "Unlock research tree" in its top left corner while the shown tree is locked */
	UPROPERTY(Transient)
	TObjectPtr<UClass> MamGridClass;

	APlayerController* GetLocalPC() const;
	void RefreshPurchasedCache();
	/** Unlocks the MAM research tree that contains this schematic (otherwise the MAM hides its icon) */
	void UnlockResearchTreeOf(TSubclassOf<UFGSchematic> Schematic);
	/** Makes an open MAM window rebuild its tree (after a tree got unlocked) */
	void RefreshOpenMamTree();
	float MamRefreshTimer = -1.f;
	/** Finds the game's MAM node info and HUB windows (our buttons float next to them) */
	void TickGameUIButtons();
	AFGCharacterPlayer* GetPlayer() const;
	void ApplyFlySpeed();
	void ApplyMenuInputMode(APlayerController* PC);
	void StartFlying();
	void UpdateNoClip();
	void ProcessChat();
	void HandleChatCommand(const FString& Message);
	/** !tp, !speed, !day, !night, !time - true if it was one of them */
	bool HandleToolkitChatCommand(const FString& Message);
	void ChatReply(const FString& Text);
	int32 FindFlyPreset(const FString& Name) const;
	void ApplyResearchTimes();
	void ApplyFog();
	void ApplyNodePurity();
	/** node purity switched off: the originals are kept until the game was saved with them (FPlatformTime seconds, -1 = nothing waiting) */
	double NodePurityForgetAfter = -1.0;
	void CheckNodePurityForget();
	/** Re-applies the saved cheat toggles after loading a game */
	bool ApplySavedCheats();
	/** admin panel, No cost on and "only me": the global cheat stays off, the host (server admins) get the game's own
	 *  per-player build cost rule instead. Runs every second on the host / server (new players, admin logins). */
	void ApplyNoCostScope();
	bool IsNoCostOnlyMe() const;
	TSet<TWeakObjectPtr<class AFGPlayerState>> NoCostFlagged;
	bool bNoCostWasOnlyMe = false;
	FText UnlockSchematicsOfTypes(const TArray<uint8>& Types, const FText& What);
	void CreateHud();
	void SyncChatLines();
	void UpdateGameChatVisibility();
	void LoadChatHistory();
	void SaveChatHistory() const;
	/** Chat lines kept across game starts (setting \"Save chat\") */
	void LoadChatLog();
	void SaveChatLog();
	int32 ChatLogSavedRevision = -1;
	float ChatLogTimer = 0.f;
	void TickChatFocus();
	void RemoveHud();
	/** the toolkit windows above the menu (alternate recipes, permissions, statistics, players, activity log, error report) */
	void CreateToolWindows();
	void RemoveToolWindows();

	FPTSettings Settings;

	TSharedPtr<SPTMenu> Menu;
	TSharedPtr<SWidget> MenuContainer;
	/** ring / edge bar only: invisible, over the whole screen, below the bars. Takes the clicks next to the menu, so they do
	    not reach the game (the window layout does that itself) */
	TSharedPtr<SWidget> MenuBackdrop;
	/** menu (and its backdrop) onto / off the screen */
	void PutMenuOnScreen(class UGameViewportClient* Viewport, bool bShow);
	TSharedPtr<SPTHud> Hud;
	TSharedPtr<SWidget> HudContainer;
	/** layer (z-order) of every on-screen widget of the toolkit, so they can go behind the pause menu and back */
	TMap<TWeakPtr<SWidget>, int32> OverlayZOrder;
	/** while the game's pause menu is open our widgets sit on PauseMenuLayer (behind it; can be any number, also -1) */
	bool bBehindPauseMenu = false;
	int32 PauseMenuLayer = 0;
	/** photo mode / screenshots (PTPhotoMode.cpp) */
	bool bHideHudForShots = false;
	bool bPhotoModePending = false;
	bool bOverlaysHidden = false;
	/** each widget's own visibility from before it was hidden (most let clicks through: SelfHitTestInvisible) */
	TMap<TWeakPtr<SWidget>, EVisibility> OverlayVisBeforeHide;
	float PhotoBindTimer = 0.f;
	TWeakObjectPtr<class UFGPhotoModeComponent> BoundPhotoMode;
	TWeakObjectPtr<class AFGHUD> BoundHud;
	void TickPhotoMode(float RealDelta);
	void UpdateOverlayVisibility();


	bool bMenuOpen = false;
	/** Iris in the game (PTIris.cpp): full-screen layer, collapsed while she is away; a check every few seconds decides
	    when she shows up (tips, walks, tired), events (milestone, phase, fall damage) call her directly */
	TSharedPtr<class SPTIrisBuddy> IrisBuddy;
	TSharedPtr<SWidget> IrisBuddyContainer;
	/** Own notifications (PTGameNotices.cpp): toast layer, and the game's panel / autosave box made invisible */
	TSharedPtr<class SPTNotices> Notices;
	TSharedPtr<SWidget> NoticesContainer;
	/** Machine inspect (PTInspect.cpp) */
	TSharedPtr<class SPTInspect> Inspect;
	TSharedPtr<SWidget> InspectContainer;
	TWeakObjectPtr<class AFGBuildableFactory> InspectTarget;
	float InspectTimer = 0.f;
	double InspectSeenAt = 0.0;
	double InspectAskedAt = 0.0;
	double InspectReadAt = 0.0;
	bool bInspectPlacing = false;
	void TickInspect(float RealDelta);
	/** the window goes where the settings say (profile switched, default place) */
	void SyncInspectPos();
	/** "Alternate recipes" window (Research browser button), above the menu */
	TSharedPtr<class SPTAltRecipes> AltRecipes;
	TSharedPtr<class SPTAdminPanel> AdminPanel;
	TSharedPtr<SWidget> AdminPanelContainer;
	double LastDeniedNoteTime = 0.0;
	TSharedPtr<SWidget> AltRecipesContainer;
	/** "Session statistics" window (UI/SPTSessionStats), above the hidden menu */
	TSharedPtr<class SPTSessionStats> SessionStats;
	TSharedPtr<SWidget> SessionStatsContainer;
	/** "Players" window (UI/SPTPlayerList), above the menu */
	TSharedPtr<class SPTPlayerList> PlayerList;
	TSharedPtr<SWidget> PlayerListContainer;
	/** "Activity log" window (UI/SPTActivityLog), above the menu */
	TSharedPtr<class SPTActivityLog> ActivityLog;
	TSharedPtr<SWidget> ActivityLogContainer;
	/** opened with its key while the menu was closed: closing the window closes the menu too */
	bool bStatsClosesMenu = false;
	/** joined client: the server was asked to note where "this session" starts */
	bool bStatsBaselineAsked = false;
	/** distance of the local player, the joined client's first request (PTSessionStats.cpp) */
	void TickSessionStats();
	/** error report popup (UI/SPTErrorReport, PTErrorReport.h): an error of the toolkit, with "Copy report"; above everything */
	TSharedPtr<class SPTErrorReport> ErrorReport;
	TSharedPtr<SWidget> ErrorReportContainer;
	FDelegateHandle ErrorReportHandle;
	bool bCursorWasVisibleForReport = false;
	/** shows what PTErrorReport caught (when the world runs and no pause menu / photo mode is up; called again when they end) */
	void ShowErrorReport();
	void OnErrorReportClosed();
	TWeakObjectPtr<class UFGGameUI> NoticeGameUI;
	TWeakObjectPtr<class UPanelWidget> NoticeContainer;
	TWeakObjectPtr<class UWidget> NoticeAutosaveWidget;
	TWeakObjectPtr<class AFGGameState> NoticeGameState;
	/** boxes in the game's panel that were already shown (forgotten when they leave it) / polls waited for their texts */
	TSet<TWeakObjectPtr<class UWidget>> NoticeSeen;
	TMap<TWeakObjectPtr<class UWidget>, int32> NoticeTries;
	float NoticeTimer = 0.f;
	double NoticeAutosaveAt = 0.0;   // FPlatformTime seconds of the coming autosave (0 = none)
	int32 NoticeAutosaveShown = -1;  // seconds shown in the countdown toast
	void TickNotices(float RealDelta);
	void StopNotices();
	/** Lunar New Year greeting (PTGreetings.cpp): looks at the local date once a minute until it was shown in this world */
	void TickGreeting(float RealDelta);
	float GreetingTimer = 0.f;
	bool bGreetingChecked = false;
	bool bGreetingShown = false;
	void ShowAutosaveCountdown();
	/** unlock banners ("Milestone unlocked" + what it brings): read while they fill in, then shown as one toast */
	struct FNoticeStinger { TWeakObjectPtr<UObject> Schematic; double Since = 0.0; int32 Lines = 0; FName Key; };
	TMap<TWeakObjectPtr<class UUserWidget>, FNoticeStinger> NoticeStingers;
	TWeakObjectPtr<UClass> NoticeStingerClass;
	bool bNoticeStingerClassLoaded = false;
	void TickNoticeStingers(bool bPoll);
	FTimerHandle IrisTimer;
	double IrisStarted = 0.0;        // FPlatformTime seconds when the world started
	double IrisLastScene = -1.0e9;   // last time she showed up (any scene)
	double IrisNextTip = 0.0;
	double IrisNextStroll = 0.0;
	double IrisLastJoy = -1.0e9;
	double IrisLastFall = -1.0e9;
	double IrisLastPowerOut = -1.0e9;
	double IrisLastFallDamage = -1.0e9; // any fall damage (also while the trip is switched off): the death was a fall
	FDelegateHandle IrisDeathHandle;
	FTimerHandle IrisDeathTimer;
	double IrisDeathAt = -1.0e9;     // the death she waits to comment on
	double IrisPrevDeathAt = -1.0e9; // the one before ("again?!")
	double IrisAliveSince = -1.0;    // back on their feet since (-1 = not yet)
	int32 IrisDeathCount = 0;        // deaths in this save, for her text
	bool bIrisDeathFall = false;
	bool bIrisDeathAgain = false;
	int32 IrisTipIndex = -1;
	double IrisTiredHours = 0.0;     // long session: hours she already said something about
	bool bIrisMidnightDone = false;
	bool bIrisIdleDone = false;
	void StartIris();
	void StopIris();
	void CheckIris();
	/** she may start a scene now (unlocked, switched on, menu and pause menu closed, nothing else playing) */
	bool IrisMayShowUp(bool bInterrupt = false) const;
	/** big moments (power out, game completed): she shows up even with the menu open and replaces any scene */
	bool IrisMayForce() const;
	bool bPendingClose = false;
	/** !menu: opened a few frames later, after the chat has closed and given the input back */
	int32 PendingOpenFrames = 0;
	bool bCursorWasVisible = false;
	float SmoothedFps = 0.f;
	/** real seconds played since this save was loaded (not sped up by Game speed, stops while paused) */
	double RealPlaySinceLoad = 0.0;
	/** Game speed: game seconds the time dilation added and that are not yet taken off the game's playtime counter */
	double SpedUpPlaySeconds = 0.0;
	/** playtime stored in the save when it was loaded (read on the first tick, before any Game speed correction) */
	int32 PlayAtLoad = -1;
	/** Steam playtime in minutes as Steam saved it: -2 = not read yet, -1 = not available */
	mutable int32 SteamPlayMinutes = -2;
	float FlyReapplyTimer = 0.f;
	// multiplayer, world-wide settings: joined client reads the server's (APTServerState), sends changes to the host
	class APTServerState* GetServerState() const;
	/** Joined client: sends the change to the server and returns true (the caller stops); host / single player: false */
	bool ForwardGlobal(EPTGlobal Key, float Value);
	/** Joined client: sends the action to the server; returns Predicted (the local checks already passed) or NoServerModText */
	FText SendAction(EPTAction Action, UClass* Class, int32 Amount, const FText& Predicted);
	/** The player an action is for: the client's player while the host does it for a client, else ours */
	AFGCharacterPlayer* GetActingPlayer() const;
	TWeakObjectPtr<AFGCharacterPlayer> ActingPlayer;
	/** set by the actions where they really change something (see DoActionForClient) */
	int32 ActionDone = 0;
	/** Joined client: how many schematics of these types are still locked (for the message) */
	int32 CountLockedOfTypes(const TArray<uint8>& Types) const;
	/** Host: copies the world-wide settings into APTServerState for the clients */
	void PushServerState();
	/** Joined client: reacts once per server change (weather, research times on this screen) */
	void TickServerState();
	float GetRawHardDriveTime() const;
	void ApplyWeatherChange(int32 OldIndex);
	/** Joined client: the server's world settings just came in (Settings holds them now), apply what shows here */
	void ApplyWorldSettingsChange(const FPTWorldSettings& Old);
	void RestoreStubbyLifts();
	int32 SeenServerRevision = -1;
	uint64 SeenClientDenied = 0; // joined client: what the host had forbidden at the last look (own cheats switched off)
	void SwitchOffDeniedOwnCheats(uint64 Denied);
	int32 SentPlayerFlags = -1;
	/** hoverpack: EPTPlayerFlag bits of our settings, the values the server has (joined client), the game's own values
	    (m; read from the hoverpack that is worn, before that the ones of the game's hoverpack) */
	uint8 HoverpackFlags() const;
	void SendHoverpack();
	TOptional<FPTHoverpack> SentHoverpack;
	double SentHoverpackTime = 0.0;
	float HoverGameSpeed = 8.2f;
	float HoverGameSprint = 1.9f; // multiplier
	float HoverGameAcceleration = 20.f;
	float HoverGameFriction = 0.8f;
	float HoverGameRadius = 62.f;
	int32 SeenInfRevision = -1;
	int32 PushedInfRevision = -1;
	/** joined client: some of the host's jobs point to buildings not here yet; tried again at this time (FPlatformTime, <0 = none) */
	double InfPullRetryAt = -1.0;
	/** host: the fill / trash jobs into APTServerState; joined client: the host's jobs into InfEntries */
	void PushInfState();
	void PullInfState();
	/** host: resend node purities changed by the toolkit (a player joined; nodes are dormant) */
	void FlushChangedNodes();
	/** dedicated server: the server part of multiplayer, every frame (no player, menu or HUD there) */
	void TickDedicatedServer();
	/** multiplayer: our Iris look to the others, theirs onto their characters (PTIris.cpp) */
	void TickLooks(float RealDelta);
	float LookTimer = 0.f;
	int32 SharedLookKey = -1;
	int32 KnownPlayerCount = 0;
	int32 SeenServerWeather = 0;
	mutable TWeakObjectPtr<class APTServerState> CachedServerState;
	// joined client: what the server was last told (sent again only when it changes)
	float SentFlySpeed = -1.f;
	float SentFlySprint = -1.f;
	int8 SentCollision = -1;
	double LastSpacePressTime = 0.0;
	// joined client: after (re)spawning in the air with fly on, fly again (the server does not keep our fly)
	TWeakObjectPtr<class AFGCharacterPlayer> FlyResumeChecked;
	float FlyResumeWait = 0.f;
	void TickFlyResume(float RealDelta);
	float LastChatTimestamp = -1.f;
	float CurrentCommandTimestamp = 0.f;
	bool bResearchTimesApplied = false;
	bool bSavedCheatsApplied = false;
	bool bNodePurityApplied = false;
	float HardDriveDefaultTime = 600.f;
	TMap<UClass*, float> OriginalResearchTimes;
	TArray<FPTItemEntry> ItemList;
	TArray<FPTSchematicEntry> SchematicList;
	bool bGameSpeedActive = false;
	float GameSpeedTimer = 0.f;
	void ApplyGameSpeed();
	/** Resource nodes we put on the map (like a radar tower does), so they can be taken off again */
	TSet<TWeakObjectPtr<class AFGResourceNodeBase>> RevealedNodes;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTexture2D>> ResourceIcons;

	/** by actor guid, from the game's scannable subsystem */
	TMap<FString, FPTCollectible> Collectibles;
	float CollectibleTimer = 0.f;
	void TickCollectibles(float RealDelta);
	void ScanCollectibles();
	void ApplyResourceReveal();
	bool bStopwatchRunning = false;
	bool bStopwatchUsed = false;
	double StopwatchStartTime = 0.0;
	double StopwatchElapsed = 0.0;
	double StopwatchStopTime = -1000.0;
	TSharedPtr<class SPTStopwatchBar> StopwatchBar;
	TSharedPtr<SWidget> StopwatchBarContainer;
	TSharedPtr<class SPTPerfBar> PerfBar;
	TSharedPtr<SWidget> PerfBarContainer;
	void ApplyWeather(bool bForce);
	float WeatherTimer = 0.f;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UClass>> WeatherClasses;
	/** Short generated beep: rising when switched on, falling when switched off */
	void PlayToggleSound(bool bOn);
	void PlayTones(const TArray<FVector2D>& Tones);
	UPROPERTY(Transient)
	TObjectPtr<class USoundWaveProcedural> ToggleSound;
	int32 FavoritesRevision = 0;
	int32 ToggleRevision = 0;
	bool bToggleUsageDirty = false;
	TMap<FString, FPTToggleEntry> ToggleRegistry;
	// teleport
	TArray<FPTTeleport> Teleports;
	TArray<int32> FavoriteTeleports;
	int32 NextTeleportId = 1;
	int32 TeleportRevision = 0;
	FVector TeleportBackLocation = FVector::ZeroVector;
	float TeleportBackYaw = 0.f;
	bool bHasTeleportBack = false;
	void LoadTeleports();
	void SaveTeleports() const;
	FText DoTeleport(const FVector& Location, float Yaw, const FString& What);
	// player teleport (PTPlayerTeleport.cpp)
	/** server: open bring requests (the asked player has not answered yet) */
	struct FPTServerBring
	{
		int32 Id = 0;
		TWeakObjectPtr<class AFGPlayerController> From;
		TWeakObjectPtr<class AFGPlayerController> To;
		FTimerHandle Timer;
	};
	TArray<FPTServerBring> ServerBrings;
	int32 NextBringId = 1;
	/** this machine's player: the request shown in the toast (Id 0 = none) */
	struct FPTLocalBring
	{
		int32 Id = 0;
		FString FromName;
		double ExpireAt = 0.0;
		int32 ShownLeft = -1;
	};
	FPTLocalBring BringRequest;
	/** this machine's player asked someone: name and end of the 30 s, for the countdown in the "waiting" toast */
	struct FPTLocalWait
	{
		FString Name;
		double ExpireAt = 0.0;
		int32 ShownLeft = -1;
	};
	FPTLocalWait BringWait;
	void ShowBringWaitToast();
	FText PlayerTpStatus;
	/** every frame: countdowns of a shown request / our own open request, timeout, accept / decline key; true = a key answered it */
	bool TickBringRequest(APlayerController* PC);
	void ShowBringToast();
	void AnswerBringRequest(uint8 Answer);
	void SendBringAnswer(int32 RequestId, uint8 Answer);
	bool ServerMovePlayer(class AFGPlayerController* PC, class AFGCharacterPlayer* Character, const FVector& Spot, float Yaw);
	TSharedPtr<class SPTTeleportBar> TpBar;
	TSharedPtr<SWidget> TpBarContainer;
	TSharedPtr<class SPTFavBar> FavBar;
	/** favorites / teleports changed: bars and the menu's teleport list update right away (no flicker) */
	void SyncListWidgets();
	TSharedPtr<SWidget> FavBarContainer;
	TSharedPtr<class SPTFlyBar> FlyBar;
	TSharedPtr<SWidget> FlyBarContainer;
	TSharedPtr<class SPTToggleBar> ToggleBar;
	TSharedPtr<SWidget> ToggleBarContainer;
	// toolkit chat
	TSharedPtr<class SPTChat> ChatWidget;
	TSharedPtr<SWidget> ChatContainer;
	// key bindings (PTKeys.cpp)
	TSharedPtr<class IInputProcessor> KeyInputProcessor;
	int32 CapturingBinding = -1;
	TArray<FKey> CaptureHeld;        // Ctrl / Shift / Alt held while waiting for a key
	FKey CaptureLoneModifier;        // the only one pressed so far: becomes the key itself when released alone
	double CaptureLoneUpTime = 0.0;
	FText KeyMessage;
	int32 KeyMessageIndex = -1;
	double KeyMessageTime = 0.0;
	void StartKeyInput();
	void StopKeyInput();
	FPTKeyCombo* BindingSlot(int32 Index);
	void FinishKeyCapture(const FPTKeyCombo& Combo);
	FText GameUsesKeyText(const FPTKeyCombo& Combo) const;
	static FPTKeyCombo WithHeldModifiers(const APlayerController* PC, const FKey& Key);
	bool WasBindingPressed(int32 Index, const APlayerController* PC) const;
	bool TickFlySpeedKeys(const APlayerController* PC);
	TArray<FPTChatLine> ChatLines;
	TArray<FString> ChatHistory;
	int32 ChatRevision = 0;
	float ChatShownTimestamp = -1.f;
	bool bChatOpen = false;
	bool bGameChatHidden = false;
	TArray<TWeakObjectPtr<class UUserWidget>> GameChatWindows;
	void EnforceGameChatHidden();
	// fill / trash (PTInfinite.cpp)
	TArray<FPTInfEntry> InfEntries;
	TArray<TWeakObjectPtr<UClass>> SinkAddedItems;
	TArray<TWeakObjectPtr<UClass>> DiscardChanged;
	/** player that got our extra radiation immunity */
	TWeakObjectPtr<class AFGCharacterPlayer> RadiationImmunePlayer;
	TMap<TWeakObjectPtr<UObject>, float> BeltLengthOriginal;
	/** power wire class defaults: original max length / max power tower length */
	TMap<TWeakObjectPtr<UClass>, FVector2f> WireLengthOriginal;
	/** long vehicle paths: split into pieces of the game's normal length (drawn correctly); true = one has a vehicle on it, try again later */
	bool TickLongPathSplit();
	/** railway pieces longer than the game's normal length are split into normal pieces (PTBuildLimits.cpp) */
	bool TickLongTrackSplit();
	/** end connections of split tracks, checked right after the split and one frame later (PTBuildLimits.cpp) */
	struct FPTTrackRelink
	{
		TWeakObjectPtr<class UFGRailroadTrackConnectionComponent> Other;
		TWeakObjectPtr<class UFGRailroadTrackConnectionComponent> Piece;
		TArray<TWeakObjectPtr<class UFGRailroadTrackConnectionComponent>> Keep;
		int32 End = 0;
	};
	TArray<FPTTrackRelink> PendingTrackRelinks;
	void RepairTrackRelinks(bool bFinal);
	/** a loose end of a just built long track is connected to the station / track it lies on */
	void ConnectLooseTrackEnds(class AFGBuildableRailroadTrack* Track);
	float PathSplitTimer = 0.f;
	/** stubby lifts: lift holograms that got the short minimum, with their original minimum */
	TMap<TWeakObjectPtr<class AFGConveyorLiftHologram>, float> StubbyLiftOriginal;
	void TickStubbyLifts();
	/** Vehicles card: original values of every changed vehicle part (templates and vehicles in the world) */
	struct FPTVehicleSpeedOriginal
	{
		FRuntimeFloatCurve Curvature;
		FRuntimeFloatCurve Tractive;
		float Drag = 0.f, Roll = 0.f, CurveRes = 0.f;
	};
	TMap<TWeakObjectPtr<UObject>, FPTVehicleSpeedOriginal> VehicleSpeedOriginal;
	int32 LastVehicleSpeedCount = -1;
	void ApplyVehicleSpeed();
	/** sets the upload time the game's getters return (hook) and lets every uploader read it again */
	void ApplyDepotUpload(bool bForce = false);
	void RestoreVehicleSpeed();
	void KeepCurveAssetsAlive(const FPTVehicleSpeedOriginal& Orig);
	/** curve assets of the originals (kept from the garbage collector while our copies are in use) */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UCurveFloat>> VehicleCurveKeepAlive;
	float SinkTimer = 0.f;
	// Event checks instead of timers: when an actor of interest appears (spawned, or its level streamed in), the matching
	// check is marked with the frame number and runs once in a later frame (the new actor is fully set up by then).
	// 0 = nothing to do.
	FDelegateHandle ActorSpawnedHandle;
	FDelegateHandle LevelAddedHandle;
	void OnWorldActorSpawned(AActor* Actor);
	uint64 HoverpackCheckFrame = 0;
	uint64 HologramCheckFrame = 0;
	uint64 PathSplitCheckFrame = 0;
	uint64 TrackSplitCheckFrame = 0;
	uint64 TrackRelinkCheckFrame = 0;
	float TrackSplitTimer = 0.f;
	uint64 VehicleSpeedCheckFrame = 0;
	uint64 ResourceRevealCheckFrame = 0;
	/** true once (and resets the mark) when the marked frame is over */
	static bool IsCheckDue(uint64& MarkFrame);
	static void MarkCheck(uint64& MarkFrame);
	void RunEventChecks(float RealDelta);
	bool bMenuRebuildPending = false;
	void RebuildMenuNow();
	FDelegateHandle CultureChangedHandle;
	/** sets the power search radius of every hoverpack (500 m on, the class default off) */
	TMap<FString, FPTCreatureType> CreatureTypes;
	/** creature class name -> name / icon from the game's creature descriptors */
	TMap<FString, TPair<FText, class UTexture2D*>> CreatureDescriptorInfo;
	/** descriptor class name -> name / icon (fallback match by name) */
	TMap<FString, TPair<FText, class UTexture2D*>> CreatureDescriptorByName;
	bool bCreatureDescriptorsRead = false;
	void ReadCreatureDescriptors();
	TArray<FPTInfEntry> InfPending;
	/** last item seen per inventory slot (-1 = whole inventory), kept until another item shows up */
	mutable TMap<TPair<TWeakObjectPtr<class UFGInventoryComponent>, int32>, TSubclassOf<class UFGItemDescriptor>> InfSeen;
	TMap<TPair<TWeakObjectPtr<class UFGInventoryComponent>, int32>, TSubclassOf<class UFGItemDescriptor>> InfChosen;
	TMap<TPair<TWeakObjectPtr<class UFGInventoryComponent>, int32>, TArray<TSubclassOf<class UFGItemDescriptor>>> InfCandidateCache;
	float InfResolveTimer = 0.f;
	int32 InfResolveTries = 0;
	FString InfSession;
	/** StopInfJobs: SetInfMode leaves the saving to it */
	bool bInfBatch = false;
	int32 InfRevision = 0;
	void TickInf();
	void LoadInf();
	void SaveInf();
	int32 FindInf(const class UFGInventoryComponent* Inventory, int32 Slot) const;
	void FillInf(FPTInfEntry& Entry);
	TSharedPtr<class SPTInfButtons> InfButtons;
	TSharedPtr<SWidget> InfButtonsContainer;
	TSharedPtr<class SPTEnemyHealth> EnemyHealth;
	TSharedPtr<SWidget> EnemyHealthContainer;
	bool bChatPreview = false;
	bool bChatOnTop = false;
	void UpdateChatPreviewLayer();
	/** canvas slot layout of the game's chat window */
	bool bHasGameChatLayout = false;
	bool bLoggedGameChatLayout = false;
	FVector2D GameChatAnchorMin = FVector2D::ZeroVector;
	FVector2D GameChatAnchorMax = FVector2D::ZeroVector;
	FVector2D GameChatAlignment = FVector2D::ZeroVector;
	FMargin GameChatOffsets;
	void ReadGameChatLayout(class UUserWidget* Widget);
	FDelegateHandle PostActorTickHandle;
	float GameChatTimer = 0.f;
	UPROPERTY(Transient)
	TObjectPtr<UClass> GameChatWindowClass;
	TSet<const UClass*> PurchasedCache;
	int32 PurchasedRevision = 0;
	float PurchasedCacheTimer = 0.f;
	float GameUITimer = 0.f;
	bool bGameUIClassesLoaded = false;
	TArray<TWeakObjectPtr<class UUserWidget>> GameUIWidgets[5];
	TMap<TWeakObjectPtr<class UUserWidget>, TWeakObjectPtr<class UWidget>> MamInjected;
	TSet<TWeakObjectPtr<class UUserWidget>> MamInjectFailed;
	void InjectMamButton(class UUserWidget* NodeInfo);
	/** inventory window (Widget_PlayerInventoryAddon): "Clear inventory" next to the trash can */
	UPROPERTY(Transient)
	TObjectPtr<UClass> InventoryAddonClass;
	bool bInventoryAddonClassLoaded = false;
	TMap<TWeakObjectPtr<class UUserWidget>, TWeakObjectPtr<class UWidget>> ClearInvInjected;
	TSet<TWeakObjectPtr<class UUserWidget>> ClearInvInjectFailed;
	void TickClearInventoryButtons();
	void InjectClearInventoryButton(class UUserWidget* Addon);
	TSharedPtr<class SPTGameButtons> GameButtons;
	TSharedPtr<SWidget> GameButtonsContainer;
	FString LastChatCommand;
	double LastChatCommandTime = 0.0;
};
