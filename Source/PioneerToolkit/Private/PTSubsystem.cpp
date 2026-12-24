#include "PTSubsystem.h"
#include "PTBuildMenuSearch.h"
#include "HAL/IConsoleManager.h"
#include "FGGamePhaseManager.h"
#include "FGUnlockSubsystem.h"
#include "Unlocks/FGUnlockRecipe.h"
#include "Resources/FGBuildingDescriptor.h"
#include "Buildables/FGBuildableBlueprintDesigner.h"

#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundWaveProcedural.h"
#include "FGSkySphere.h"
#include "Resources/FGResourceNodeBase.h"
#include "Resources/FGResourceDescriptor.h"
#include "FGWeatherReaction.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SWeakWidget.h"
#include "Widgets/SViewport.h"

#include "FGCharacterMovementComponent.h"
#include "FGCharacterPlayer.h"
#include "FGChatManager.h"
#include "FGGameState.h"
#include "FGHealthComponent.h"
#include "FGPlayerState.h"
#include "FGTimeSubsystem.h"
#include "FGSchematicManager.h"
#include "FGBuildableSubsystem.h"
#include "FGLightweightBuildableSubsystem.h"
#include "FGGamePhase.h"
#include "PTGameAccess.h"
#include "PTSafeFile.h"
#include "CoreGlobals.h"
#include "FGInventoryComponent.h"
#include "FGSchematic.h"
#include "FGRecipeManager.h"
#include "FGMapManager.h"
#include "FGResearchManager.h"
#include "FGResearchTree.h"
#include "FGResearchTreeNode.h"
#include "PTLog.h"
#include "PTLocalization.h"
#include "Internationalization/Internationalization.h"
#include "UI/PTTheme.h"
#include "UI/FGGameUI.h"
#include "Blueprint/GameViewportSubsystem.h"
#include "Slate/SGameLayerManager.h"
#include "Engine/LocalPlayer.h"
#include "Blueprint/UserWidget.h"
#include "GameFramework/PlayerController.h"
#include "FGRecipe.h"
#include "Resources/FGItemDescriptor.h"
#include "Resources/FGBuildDescriptor.h"
#include "Resources/FGAnyUndefinedDescriptor.h"
#include "Resources/FGNoneDescriptor.h"
#include "Resources/FGOverflowDescriptor.h"
#include "Resources/FGWildCardDescriptor.h"
#include "Resources/FGVisualizationModeDescriptor.h"
#include "FGFactoryColoringTypes.h"
#include "FGResourceSinkCreditDescriptor.h"
#include "Creature/FGCreatureDescriptor.h"
#include "EngineUtils.h"
#include "UObject/UObjectIterator.h"

#include "PTNodeUpgrade.h"
#include "PTMassUpgrade.h"
#include "PTMassUpgradeUI.h"
#include "FGOutlineComponent.h"
#include "UI/PTStyle.h"
#include "Equipment/FGEquipment.h"
#include "Equipment/FGBuildGun.h"
#include "FGInventoryComponentEquipment.h"
#include "PTNodeUpgradeUI.h"
#include "FGPlayerController.h"
#include "PTRemoteCallObject.h"
#include "PTServerState.h"
#include "PTPermissions.h"
#include "UI/SPTIrisBuddy.h"
#include "UI/SPTNotices.h"
#include "UI/SPTInspect.h"
#include "UI/SPTGameButtons.h"
#include "UI/SPTAltRecipes.h"
#include "UI/SPTAdminPanel.h"
#include "UI/SPTSessionStats.h"
#include "PTSessionStats.h"
#include "UI/SPTPlayerList.h"
#include "UI/SPTActivityLog.h"
#include "PTActivity.h"
#include "UI/SPTErrorReport.h"
#include "PTErrorReport.h"
#include "UI/SPTInfButtons.h"
#include "UI/SPTEnemyHealth.h"
#include "UI/SPTChat.h"
#include "UI/SPTFavBar.h"
#include "UI/SPTPerf.h"
#include "PTPerf.h"

void PT_CreateChat(APTSubsystem* Self, UGameViewportClient* Viewport, TSharedPtr<SPTChat>& OutWidget, TSharedPtr<SWidget>& OutContainer);
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Resources/FGResourceNode.h"
#include "Buildables/FGBuildableResourceExtractor.h"
#include "Resources/FGResourceNodeFrackingSatellite.h"
#include "Resources/FGResourceDeposit.h"
#include "Resources/FGResourceNodeFrackingCore.h"
#include "Resources/FGResourceDescriptorGeyser.h"
#include "UI/SPTHud.h"
#include "Hologram/FGHologram.h"
#include "Equipment/FGHoverPack.h"
#include "FGVehicle.h"
#include "WheeledVehicles/FGVehiclePathSegment.h"
#include "Buildables/FGBuildableRailroadTrack.h"
#include "UI/SPTMenu.h"

extern bool GPTOwnChatActive; // PTGameAccess.cpp
extern float GPTDepotUploadTime; // PTGameAccess.cpp
void PT_ClearTrashOutputs(); // PTInfinite.cpp

APTSubsystem::APTSubsystem()
{
	ReplicationPolicy = ESubsystemReplicationPolicy::SpawnLocal;
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
	SetTickableWhenPaused(true);
}

void APTSubsystem::BeginPlay()
{
	Super::BeginPlay();
	bDedicatedServer = IsRunningDedicatedServer() || GetNetMode() == NM_DedicatedServer;
	if (bDedicatedServer)
	{
		// no screen and no local player: no menu, widgets or own cheats. It runs the server part of multiplayer: what the
		// players switch on for the world (kept in the server's own PioneerToolkit.json), their requests (UPTRemoteCallObject),
		// fill / trash, node purity, vehicles, sink, build limits. The server owns the belts, so the chain repair is safe.
		Settings.Load();
		PTMassUpgrade::RepairConveyorChains(GetWorld());
		ApplyDepotUpload(); // before the uploaders of the save start uploading
		// the tool item lives in the players' inventories here: without its stack size no inventory takes it
		UPTUpgradeToolDescriptor::Setup(nullptr);
		if (UWorld* World = GetWorld())
		{
			ActorSpawnedHandle = World->AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateWeakLambda(this, [this](AActor* Actor) { OnWorldActorSpawned(Actor); }));
		}
		MarkCheck(HoverpackCheckFrame);
		MarkCheck(HologramCheckFrame);
		MarkCheck(PathSplitCheckFrame);
		MarkCheck(TrackSplitCheckFrame);
		MarkCheck(VehicleSpeedCheckFrame);
		UE_LOG(LogPioneerToolkit, Display, TEXT("Dedicated server: toolkit runs the server part for the players (no menu here)"));
		return;
	}
	Settings.Load();
	// a save can contain broken belt chains (old upgrade bug, other mods): rebuild them before the first factory tick.
	// Not on a joined client: its belts arrive from the server bit by bit and only the server may rebuild chains.
	if (!IsJoinedClient()) PTMassUpgrade::RepairConveyorChains(GetWorld());
	else UE_LOG(LogPioneerToolkit, Display, TEXT("Joined a multiplayer game: world-changing features are host only"));
	LoadChatHistory();
	LoadChatLog();
	LoadTeleports();
	if (Settings.bNoFog) ApplyFog(); // r.Fog 0 once after loading, nothing to check later
	ApplyDepotUpload(); // before the uploaders of the save start uploading (they read the time in their BeginPlay)
	// after every actor (and the game UI) ticked, right before drawing: keep the game's chat window hidden
	PostActorTickHandle = FWorldDelegates::OnWorldPostActorTick.AddWeakLambda(this, [this](UWorld* World, ELevelTick, float)
	{
		PTPerf::FScope PerfScope(PTPerf::PostTick);
		if (World == GetWorld()) EnforceGameChatHidden();
	});
	// event checks (instead of timers): new hoverpacks, holograms, vehicle paths, vehicles and resource nodes.
	// Only a mark is set here (no work while the world is still loading); the check itself runs in Tick.
	if (UWorld* World = GetWorld())
	{
		ActorSpawnedHandle = World->AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateWeakLambda(this, [this](AActor* Actor) { OnWorldActorSpawned(Actor); }));
	}
	// resource nodes are level actors: they come with their part of the map when it is streamed in, without a spawn
	LevelAddedHandle = FWorldDelegates::LevelAddedToWorld.AddWeakLambda(this, [this](ULevel*, UWorld* World)
	{
		if (World == GetWorld()) MarkCheck(ResourceRevealCheckFrame);
	});
	// everything once after the start (saved toggles, things loaded with the save)
	MarkCheck(HoverpackCheckFrame);
	MarkCheck(HologramCheckFrame);
	MarkCheck(PathSplitCheckFrame);
	MarkCheck(TrackSplitCheckFrame);
	MarkCheck(VehicleSpeedCheckFrame);
	MarkCheck(ResourceRevealCheckFrame);
	// menu language: our texts in the chosen language (the game keeps its own)
	PTLoc::Apply(Settings.Language);
	// the game's language changed (options): Unreal reloads all texts, so ours go in again
	CultureChangedHandle = FInternationalization::Get().OnCultureChanged().AddWeakLambda(this, [this]()
	{
		PTLoc::Apply(Settings.Language);
		bMenuRebuildPending = true;
	});
	// widgets, menu (hundreds of item icons) and game classes are loaded in StartWhenLoaded, once the level is loaded
}

void APTSubsystem::StartWhenLoaded()
{
	bWorldStarted = true;
	UE_LOG(LogPioneerToolkit, Display, TEXT("World loaded (waited %.1f s for background loading), toolkit starts"), StartWait);
	UPTUpgradeToolDescriptor::Setup(PTStyle::IconTexture(TEXT("massupgrade")));
	CreateHud();
	PrewarmMenu(); // ~80 ms, right after the loading screen
	PushServerState(); // multiplayer: the clients see the host's world-wide settings
	StartIris();
	PTSessionStats::OnWorldStarted(GetWorld()); // baseline of "this session", deaths / distance of this save
	if (!IsJoinedClient())
	{
		// activity log: the host records what happens while other players are in the game
		PTActivity::Configure(Settings.bActivityLog, Settings.bActivityLogBuild, Settings.ActivityLogMax);
		PTActivity::OnWorldStarted(GetWorld());
	}
	if (Settings.bDepotUploadFast) ApplyDepotUpload(true); // uploaders that read the time before the toolkit started
	ApplyTrainStations(); // also when off: the last world may have had it on
	PTBuildMenuSearch::SetEnabled(Settings.bFastBuildMenuSearch);
	PTBuildMenuSearch::Install(); // once per game session
	// blueprint categories of this world for "sorting from another world"; the blueprint subsystem needs a moment
	FTimerHandle RememberTimer;
	TWeakObjectPtr<APTSubsystem> WeakSelf = this;
	GetWorldTimerManager().SetTimer(RememberTimer, [WeakSelf]() { if (APTSubsystem* Self = WeakSelf.Get()) Self->RememberBlueprintSorting(); }, 20.f, false);
	// error report: a crash of the last session or an error while loading shows now, later ones when they happen
	ErrorReportHandle = PTErrorReport::OnPending().AddUObject(this, &APTSubsystem::ShowErrorReport);
	ShowErrorReport();
}

void APTSubsystem::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// both on a game and on a dedicated server (which can load another save without restarting):
	// the belt hook's list holds this world's buildings
	PT_ClearTrashOutputs();
	// give the item class defaults back their "can not be discarded" flag (they outlive this world)
	if (const FBoolProperty* DiscardProp = FindFProperty<FBoolProperty>(UFGItemDescriptor::StaticClass(), TEXT("mCanBeDiscarded")))
	{
		for (const TWeakObjectPtr<UClass>& Weak : DiscardChanged) if (UClass* Class = Weak.Get()) DiscardProp->SetPropertyValue_InContainer(Class->GetDefaultObject(), false);
		DiscardChanged.Reset();
	}
	if (bDedicatedServer)
	{
		SaveInf();
		if (Settings.bBeltLengthUnlimited) { Settings.bBeltLengthUnlimited = false; ApplyBeltLength(); Settings.bBeltLengthUnlimited = true; }
		RestoreVehicleSpeed();
		GPTDepotUploadTime = 0.f;
		if (bGameSpeedActive) { bGameSpeedActive = false; ApplyGameSpeed(); }
		if (UWorld* World = GetWorld()) World->RemoveOnActorSpawnedHandler(ActorSpawnedHandle);
		PTActivity::OnWorldEnd(GetWorld()); // the last lines to the file
		Super::EndPlay(EndPlayReason);
		return;
	}
	StopIris();
	PTSessionStats::OnWorldEnd(GetWorld()); // deaths / distance of this save to the file
	PTActivity::OnWorldEnd(GetWorld()); // host: the last lines to the file
	PTActivity::ClearClient(); // server admin: what the server sent belongs to that game
	StopNotices(); // the game's panel visible again, autosave events unbound
	PTBuildMenuSearch::OnWorldEnd();
	GPTOwnChatActive = false; // main menu and the next world: game chat key works until our chat says otherwise
	if (bMenuOpen) CloseMenu();
	FInternationalization::Get().OnCultureChanged().Remove(CultureChangedHandle);
	Menu.Reset(); // the kept menu belongs to this world
	MenuContainer.Reset();
	MenuBackdrop.Reset();
	CloseChat();
	SaveChatLog();
	SaveInf();
	// console variables outlive this world: fog back for the main menu (set again when a save is loaded)
	if (Settings.bNoFog) { Settings.bNoFog = false; ApplyFog(); Settings.bNoFog = true; }
	// class defaults outlive this world: belt length limit back
	if (Settings.bBeltLengthUnlimited) { Settings.bBeltLengthUnlimited = false; ApplyBeltLength(); Settings.bBeltLengthUnlimited = true; }
	RestoreVehicleSpeed(); // vehicle class templates outlive this world
	GPTDepotUploadTime = 0.f; // the hook is global: game default until the next world sets it again
	if (bGameSpeedActive) { bGameSpeedActive = false; ApplyGameSpeed(); }
	FWorldDelegates::OnWorldPostActorTick.Remove(PostActorTickHandle);
	FWorldDelegates::LevelAddedToWorld.Remove(LevelAddedHandle);
	if (UWorld* World = GetWorld()) World->RemoveOnActorSpawnedHandler(ActorSpawnedHandle);
	PTErrorReport::OnPending().Remove(ErrorReportHandle);
	ErrorReportHandle.Reset();
	RemoveHud();
	Super::EndPlay(EndPlayReason);
}

void APTSubsystem::Tick(float DeltaSeconds)
{
	// A joined client ticks before BeginPlay (up to 2 s, until the server's game state is here). The settings are only read in
	// BeginPlay: until then nothing may start, it would work with the defaults and could save them over the player's file.
	if (!HasActorBegunPlay()) return;
	PTPerf::GEnabled = Settings.bPerfBarOn;
	PTPerf::FScope PerfScope(PTPerf::SubTick);
	Super::Tick(DeltaSeconds);
	PTMassUpgrade::ProcessDeferredChainDestroys(GetWorld());
	if (bDedicatedServer) { TickDedicatedServer(); return; }
	// playtime popup: real play time of this session (Game speed must not count double); a long loading frame counts 1 s at most
	if (PlayAtLoad < 0)
	{
		if (const AFGGameState* GS = GetWorld()->GetGameState<AFGGameState>()) PlayAtLoad = FMath::Max(0, FPTGameAccess::GetPlayDurationWhenLoaded(GS));
	}
	if (!GetWorld()->IsPaused())
	{
		RealPlaySinceLoad += FMath::Min((double)FApp::GetDeltaTime(), 1.0);
		// Game speed: the game counts its playtime in game time, sped up by the time dilation. The extra seconds are
		// taken off its counter again (whole seconds, the rest is kept), so the save shows real playtime.
		if (bGameSpeedActive && GetWorld()->GetNetMode() != NM_Client) // the host's counter is the saved one
		{
			SpedUpPlaySeconds += FMath::Max(0.0, (double)GetWorld()->GetDeltaSeconds() - (double)FApp::GetDeltaTime());
			if (SpedUpPlaySeconds >= 1.0)
			{
				const int32 Whole = FMath::FloorToInt(SpedUpPlaySeconds);
				SpedUpPlaySeconds -= Whole;
				FPTGameAccess::AddPlayDurationWhenLoaded(GetWorld()->GetGameState<AFGGameState>(), -Whole);
			}
		}
	}
	if (!bWorldStarted)
	{
		// Loading things right away (icons, classes) while the engine still loads the level in the background is a
		// suspect for the rare loading crash (AsyncLoadingThread, IsAsyncLoadingPackages): wait until it is done
		// The give-up time only counts running frames: a loading frame can take several seconds (logs show 10 s in
		// one frame), and counting it fully made the 15 s run out while the engine was still loading on slow loads.
		StartWait += FApp::GetDeltaTime();
		StartWaitCapped += FMath::Min((float)FApp::GetDeltaTime(), 0.1f);
		if (IsAsyncLoading() && StartWaitCapped < 15.f) return;
		if (IsAsyncLoading()) UE_LOG(LogPioneerToolkit, Warning, TEXT("Background loading still running after a long wait, toolkit starts anyway"));
		StartWhenLoaded();
	}

	// FPS (real time, also while paused)
	const float RealDelta = FApp::GetDeltaTime();
	if (RealDelta > KINDA_SMALL_NUMBER)
	{
		const float Fps = 1.f / RealDelta;
		SmoothedFps = SmoothedFps <= 0.f ? Fps : FMath::Lerp(SmoothedFps, Fps, 0.1f);
	}

	PurchasedCacheTimer -= RealDelta;
	if (PurchasedCacheTimer <= 0.f)
	{
		PurchasedCacheTimer = 0.25f;
		RefreshPurchasedCache();
	}
	if (MamRefreshTimer > 0.f)
	{
		MamRefreshTimer -= RealDelta;
		if (MamRefreshTimer <= 0.f)
		{
			MamRefreshTimer = -1.f;
			RefreshOpenMamTree();
		}
	}
	GameUITimer -= RealDelta;
	if (GameUITimer <= 0.f)
	{
		GameUITimer = 0.5f;
		TickGameUIButtons();
	}
	TickNotices(RealDelta); // own notifications: a look at the game's panel every 0.2 s while switched on (PTGameNotices.cpp)
	TickInspect(RealDelta); // machine inspect: look trace every 0.15 s while switched on (PTInspect.cpp)
	TickGreeting(RealDelta); // Lunar New Year greeting, date checked once a minute (PTGreetings.cpp)

	TickPhotoMode(RealDelta); // photo mode / hidden game HUD: our widgets follow (PTPhotoMode.cpp)

	if (bPendingClose)
	{
		bPendingClose = false;
		CloseMenu();
		return;
	}

	APlayerController* PC = GetLocalPC();
	if (PendingOpenFrames > 0 && --PendingOpenFrames == 0)
	{
		if (!bMenuOpen && !bChatOpen) OpenMenu();
	}
	if (TickBringRequest(PC))
	{
		// a teleport request was answered with its key (PTPlayerTeleport.cpp): no other action for that key this frame
	}
	else if (PC && !bMenuOpen && WasBindingPressed(PTBind::Menu, PC))
	{
		OpenMenu();
	}
	else if (PC && !bMenuOpen && WasBindingPressed(PTBind::GameSpeed, PC))
	{
		SetGameSpeedActive(!IsGameSpeedActive()); // joined client: the server's state
	}
	else if (PC && !bMenuOpen && WasBindingPressed(PTBind::Stopwatch, PC))
	{
		ToggleStopwatch();
	}
	else if (PC && !bMenuOpen && WasBindingPressed(PTBind::AdminPanel, PC) && CanEditPermissions())
	{
		OpenMenu(); // the panel lives on top of the (hidden) menu
		OpenAdminPanel();
	}
	else if (PC && !bMenuOpen && WasBindingPressed(PTBind::Stats, PC))
	{
		OpenSessionStats(); // opens the (hidden) menu under it
	}
	else if (PC && !bMenuOpen && WasBindingPressed(PTBind::Heal, PC))
	{
		HealPlayer();
	}
	else if (PC && !bMenuOpen && WasBindingPressed(PTBind::Fly, PC))
	{
		SetFly(!IsFlyEnabled());
	}
	else if (PC && !bMenuOpen && WasBindingPressed(PTBind::HideHud, PC))
	{
		SetHideHudForShots(!bHideHudForShots);
	}
	else if (PC && !bMenuOpen && TickFlySpeedKeys(PC))
	{
		// one of the fly speed keys (PTKeys.cpp)
	}
	else if (PC && !bMenuOpen && Settings.bNodeUpgradeEnabled && Settings.NodeUpgradeKey.IsValid() && NodeKeyPressed(PC) && FSlateApplication::IsInitialized())
	{
		// Node Upgrade window key, only while playing (not while typing in the chat or with another window open)
		const TSharedPtr<SWidget> Focused = FSlateApplication::Get().GetKeyboardFocusedWidget();
		const bool bFree = !PC->ShouldShowMouseCursor() && (!Focused.IsValid() || Focused->GetType() == FName(TEXT("SViewport")))
			&& !UPTNodeUpgradeWindow::IsAnyOpen() && UPTNodeUpgradeWindow::SecondsSinceClose() > 0.3;
		AFGCharacterPlayer* Player = GetPlayer();
		AFGResourceNode* Node = bFree && Player ? APTNodeUpgradeSubsystem::FindLookedAtNode(Player) : nullptr;
		if (Node && BlockedByHost(EPTPerm::NodeUpgrade)) {}
		else if (Node) UPTNodeUpgradeWindow::Open(Cast<AFGPlayerController>(PC), Player, Node);
		else UE_LOG(LogPioneerToolkit, Display, TEXT("Node upgrade key: no node found (free %d, player %d)"), bFree ? 1 : 0, Player ? 1 : 0);
	}
	else if (bMenuOpen && Menu.IsValid())
	{
		// game popups (e.g. milestone completed) can steal the keyboard focus from the menu
		if (PC && (WasBindingPressed(PTBind::Menu, PC) || PC->WasInputKeyJustPressed(EKeys::Escape)))
		{
			CloseMenu();
			return;
		}
		// ...or switch back to game input (cursor hidden, character moves)
		// the "Alternate recipes" window above the menu is part of it (its search box, its scroll bar drag)
		const bool bAltHasInput = (AltRecipes.IsValid() && AltRecipes->OwnsInput()) || (AdminPanel.IsValid() && AdminPanel->OwnsInput()) || (SessionStats.IsValid() && SessionStats->OwnsInput()) || (PlayerList.IsValid() && PlayerList->OwnsInput()) || (ActivityLog.IsValid() && ActivityLog->OwnsInput()) || (ErrorReport.IsValid() && ErrorReport->OwnsInput());
		if (PC && FSlateApplication::IsInitialized() && !bAltHasInput && (!PC->ShouldShowMouseCursor() || !Menu->HasAnyUserFocusOrFocusedDescendants()))
		{
			FSlateApplication& App = FSlateApplication::Get();
			const TSharedPtr<SWidget> Focused = App.GetUserFocusedWidget(0);
			const bool bGameTookIt = !Focused.IsValid() || Focused->GetType() == FName(TEXT("SViewport"));
			// one of our windows above the menu was just closed (its X): the focus is still on its button. Not a game window:
			// closing the menu for it would leave the cursor on the screen
			auto HasFocus = [](const TSharedPtr<SWidget>& Widget) { return Widget.IsValid() && Widget->HasAnyUserFocusOrFocusedDescendants(); };
			const bool bOwnWindow = HasFocus(AltRecipes) || HasFocus(AdminPanel) || HasFocus(SessionStats) || HasFocus(PlayerList) || HasFocus(ActivityLog) || HasFocus(ErrorReport);
			if (bGameTookIt || bOwnWindow || Menu->HasAnyUserFocusOrFocusedDescendants())
			{
				// game input mode: take the menu input back
				ApplyMenuInputMode(PC);
			}
			else
			{
				// a game window or popup wants input (e.g. "Scan completed"): get out of its way
				CloseMenu(true);
				return;
			}
		}
	}

	TickFlyResume(FApp::GetDeltaTime());

	// double space while walking re-starts flying (like the UtilityMod)
	if (PC && !bMenuOpen && PC->WasInputKeyJustPressed(EKeys::SpaceBar))
	{
		const double Now = FPlatformTime::Seconds();
		if (Settings.bFlyEnabled && !IsFlying() && Now - LastSpacePressTime < 0.35)
		{
			StartFlying();
			LastSpacePressTime = 0.0;
		}
		else
		{
			LastSpacePressTime = Now;
		}
	}

	UpdateNoClip();
	TickServerState();
	TickPlayerExtras();
	WeatherTimer -= RealDelta;
	if (WeatherTimer <= 0.f)
	{
		WeatherTimer = 2.f;
		if (GetForcedWeather() > 0) ApplyWeather(false); // the game rolls new weather from time to time
	}
	GameSpeedTimer -= RealDelta;
	if (GameSpeedTimer <= 0.f)
	{
		GameSpeedTimer = 1.f;
		if (bGameSpeedActive) ApplyGameSpeed(); // in case the game resets it (loading, cutscenes)
		PushServerState(); // host: in case the server state was not there yet at the start (cheap compare)
		PushInfState(); // host: fill / trash jobs found after loading (only when the list changed)
		if (!IsJoinedClient() && GetWorld() && GetWorld()->GetGameState())
		{
			// a player joined: nodes are dormant and changed purities (loaded from the save) would not reach them
			const int32 Players = GetWorld()->GetGameState()->PlayerArray.Num();
			if (Players > KnownPlayerCount) FlushChangedNodes();
			KnownPlayerCount = Players;
		}
	}
	TickInf();
	TickSessionStats();
	TickLooks(RealDelta);
	TickNodeHint(RealDelta);
	TickUpgradeTool();
	RunEventChecks(RealDelta);
	if (bMenuRebuildPending) RebuildMenuNow(); // language changed
	// kept as a timer: these look at classes and tables of the game, and there is no safe event for "a class was
	// loaded" or "the sink built its table" (reacting inside the engine's loading is what the rare loading crash is about)
	SinkTimer -= RealDelta;
	if (SinkTimer <= 0.f)
	{
		SinkTimer = 5.f;
		if (Settings.bSinkEverything) ApplySinkEverything(); // the table is built a bit after loading
		if (Settings.bSinkEverything || Settings.bTrashEverything) ApplyDiscardOverride(); // items loaded since
		if (Settings.bBeltLengthUnlimited) ApplyBeltLength(); // hologram classes loaded since
	}
	TickCollectibles(RealDelta);
	ProcessChat();
	SyncChatLines();
	UpdateChatPreviewLayer();
	UpdateBarLayers();
	ChatLogTimer -= RealDelta;
	if (ChatLogTimer <= 0.f)
	{
		ChatLogTimer = 30.f;
		SaveChatLog();
	}
	TickChatFocus();
	GameChatTimer -= RealDelta;
	if (GameChatTimer <= 0.f)
	{
		GameChatTimer = 0.5f;
		UpdateGameChatVisibility();
	}
	EnforceGameChatHidden();

	if (!bResearchTimesApplied) ApplyResearchTimes();
	if (!bSavedCheatsApplied) bSavedCheatsApplied = ApplySavedCheats();
	if (!bNodePurityApplied && GetPlayer())
	{
		bNodePurityApplied = true;
		ApplyNodePurity(); // also when off: a save from while it was on gets its originals back
	}
	CheckNodePurityForget();

	// keep our fly speeds applied (the game may reset them, e.g. after loading)
	FlyReapplyTimer -= RealDelta;
	if (FlyReapplyTimer <= 0.f)
	{
		FlyReapplyTimer = 0.5f;
		if (IsFlying()) ApplyFlySpeed();
	}

	if (!HudContainer.IsValid()) CreateHud();
}

// ---------------------------------------------------------------- event checks

void APTSubsystem::MarkCheck(uint64& MarkFrame)
{
	MarkFrame = FMath::Max<uint64>(GFrameCounter, 1);
}

bool APTSubsystem::IsCheckDue(uint64& MarkFrame)
{
	if (MarkFrame == 0 || GFrameCounter <= MarkFrame) return false;
	MarkFrame = 0;
	return true;
}

void APTSubsystem::OnWorldActorSpawned(AActor* Actor)
{
	// only marks (cheap: this runs for every actor that is spawned, also thousands while a save loads)
	if (!Actor) return;
	if (Actor->IsA<AFGHologram>()) MarkCheck(HologramCheckFrame); // a lift hologram gets its limits when it is made
	else if (Actor->IsA<AFGHoverPack>()) MarkCheck(HoverpackCheckFrame); // hoverpack equipped
	else if (Actor->IsA<AFGVehiclePathSegment>()) MarkCheck(PathSplitCheckFrame); // vehicle path built
	else if (Actor->IsA<AFGBuildableRailroadTrack>()) MarkCheck(TrackSplitCheckFrame); // railway track built
	else if (Actor->IsA<AFGVehicle>()) MarkCheck(VehicleSpeedCheckFrame); // vehicle / train built or loaded
	else if (Actor->IsA<AFGResourceNodeBase>()) MarkCheck(ResourceRevealCheckFrame);
}

void APTSubsystem::RunEventChecks(float RealDelta)
{
	if (IsCheckDue(HologramCheckFrame))
	{
		if (Settings.bBeltLengthUnlimited) TickLengthHolograms();
		if (Settings.bStubbyLifts) TickStubbyLifts();
	}
	if (IsCheckDue(HoverpackCheckFrame)) ApplyHoverpack(); // also other players' (multiplayer host)
	if (IsCheckDue(VehicleSpeedCheckFrame)) ApplyVehicleSpeed(); // nothing to do when all options are off
	if (IsCheckDue(ResourceRevealCheckFrame) && Settings.bShowResourcesOnMap && !bDedicatedServer) ApplyResourceReveal();
	// long vehicle paths: a segment with a vehicle on it is split later, so this one is tried again every 0.5 s until done
	if (PathSplitCheckFrame != 0)
	{
		PathSplitTimer -= RealDelta;
		if (PathSplitTimer <= 0.f && IsCheckDue(PathSplitCheckFrame))
		{
			PathSplitTimer = 0.5f;
			if (IsLengthTypeOn(4) && TickLongPathSplit()) MarkCheck(PathSplitCheckFrame);
		}
	}
	// long railway tracks: same, a piece with a train on it is tried again every 0.5 s
	if (TrackSplitCheckFrame != 0)
	{
		TrackSplitTimer -= RealDelta;
		if (TrackSplitTimer <= 0.f && IsCheckDue(TrackSplitCheckFrame))
		{
			TrackSplitTimer = 0.5f;
			if (IsLengthTypeOn(5) && TickLongTrackSplit()) MarkCheck(TrackSplitCheckFrame);
		}
	}
	if (IsCheckDue(TrackRelinkCheckFrame)) RepairTrackRelinks(true); // one frame after a railway split
}

// ---------------------------------------------------------------- Getters (the server's values when joined)

bool APTSubsystem::IsTimeOfDayPaused() const
{
	const APTServerState* State = IsJoinedClient() ? GetServerState() : nullptr;
	return State ? State->bTimeOfDayPaused : Settings.bTimeOfDayPaused;
}

bool APTSubsystem::IsGameSpeedActive() const
{
	const APTServerState* State = IsJoinedClient() ? GetServerState() : nullptr;
	return State ? State->bGameSpeedActive : bGameSpeedActive;
}

float APTSubsystem::GetGameSpeed() const
{
	const APTServerState* State = IsJoinedClient() ? GetServerState() : nullptr;
	return State ? State->GameSpeed : Settings.GameSpeed;
}

int32 APTSubsystem::GetForcedWeather() const
{
	const APTServerState* State = IsJoinedClient() ? GetServerState() : nullptr;
	return State ? State->ForcedWeather : Settings.ForcedWeather;
}

bool APTSubsystem::GetNoResearchTime() const
{
	const APTServerState* State = IsJoinedClient() ? GetServerState() : nullptr;
	return State ? State->bNoResearchTime : Settings.bNoResearchTime;
}

float APTSubsystem::GetRawHardDriveTime() const
{
	const APTServerState* State = IsJoinedClient() ? GetServerState() : nullptr;
	return State ? State->HardDriveTime : Settings.HardDriveTime;
}

APlayerController* APTSubsystem::GetLocalPC() const
{
	UWorld* World = GetWorld();
	return World ? World->GetFirstPlayerController() : nullptr;
}

AFGCharacterPlayer* APTSubsystem::GetPlayer() const
{
	APlayerController* PC = GetLocalPC();
	return PC ? Cast<AFGCharacterPlayer>(PC->GetPawn()) : nullptr;
}

// ---------------------------------------------------------------- Menu


void APTSubsystem::OpenMenu()
{
	PTPerf::FScope PerfScope(PTPerf::MenuOpen);
	if (bMenuOpen) return;
	UWorld* World = GetWorld();
	UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
	APlayerController* PC = GetLocalPC();
	if (!Viewport || !PC) return;

	bCursorWasVisible = PC->ShouldShowMouseCursor(); // e.g. a game window like the MAM is open
	// the menu is built once and kept; built again only when it was built before the item / research lists were ready
	if (Menu.IsValid() && Menu->IsStale())
	{
		UE_LOG(LogPioneerToolkit, Display, TEXT("Menu: item / research list changed since it was built, building it again"));
		Menu.Reset();
		MenuContainer.Reset();
		MenuBackdrop.Reset();
	}
	if (!Menu.IsValid()) PrewarmMenu();
	if (!Menu.IsValid() || !MenuContainer.IsValid()) return;
	MenuContainer->SetVisibility(EVisibility::SelfHitTestInvisible); // hidden while the admin panel was open
	PutMenuOnScreen(Viewport, true);
	Menu->OnMenuShown();

	ApplyMenuInputMode(PC);
	bMenuOpen = true;
}

void APTSubsystem::PutMenuOnScreen(UGameViewportClient* Viewport, bool bShow)
{
	if (!Viewport || !MenuContainer.IsValid()) return;
	if (bShow)
	{
		// from bottom to top: backdrop, bars (UpdateBarLayers), menu
		if (MenuBackdrop.IsValid()) Viewport->AddViewportWidgetContent(MenuBackdrop.ToSharedRef(), 980);
		Viewport->AddViewportWidgetContent(MenuContainer.ToSharedRef(), 1000);
	}
	else
	{
		if (MenuBackdrop.IsValid()) Viewport->RemoveViewportWidgetContent(MenuBackdrop.ToSharedRef());
		Viewport->RemoveViewportWidgetContent(MenuContainer.ToSharedRef());
	}
}

void APTSubsystem::UpdateBarLayers()
{
	const bool bBelowMenu = Settings.MenuLayout != 0;
	const bool bPlacingIris = IrisBuddy.IsValid() && IrisBuddy->IsPlacing(); // "Place on screen": she can be dragged everywhere
	const struct { const TSharedPtr<SWidget>& Container; int32 ZOrder; bool bBelow; } Bars[] = {
		{ IrisBuddyContainer, 1005, bBelowMenu && !bPlacingIris },
		{ FavBarContainer, 1010, bBelowMenu },
		{ FlyBarContainer, 1011, bBelowMenu },
		{ TpBarContainer, 1012, bBelowMenu },
		{ StopwatchBarContainer, 1013, bBelowMenu },
		{ PerfBarContainer, 1014, bBelowMenu },
		{ ToggleBarContainer, 1015, bBelowMenu } };
	for (const auto& Bar : Bars)
	{
		if (!Bar.Container.IsValid()) continue;
		int32* ZOrder = OverlayZOrder.Find(Bar.Container);
		const int32 Wanted = Bar.ZOrder - (Bar.bBelow ? 20 : 0); // 985 - 995: between the backdrop and the menu
		if (!ZOrder || *ZOrder == Wanted) continue;
		*ZOrder = Wanted;
		if (bBehindPauseMenu) continue; // gets the new layer when the pause menu closes
		UWorld* World = GetWorld();
		UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
		if (!Viewport) continue;
		// not AddOverlay: hidden for a screenshot, the bar keeps the visibility it had before
		Viewport->RemoveViewportWidgetContent(Bar.Container.ToSharedRef());
		Viewport->AddViewportWidgetContent(Bar.Container.ToSharedRef(), Wanted);
	}
}

// Two stacks of screen layers: the viewport overlay (our widgets, always drawn above) and the player
// layer (the game's UI: HUD, inventory, pause menu). No z-order in the viewport overlay can go below the
// game's UI, so while the pause menu is open our widgets move into the player layer, right under BP_GameUI.

void APTSubsystem::AddOverlay(UGameViewportClient* Viewport, const TSharedRef<SWidget>& Container, int32 ZOrder)
{
	if (!Viewport) return;
	OverlayZOrder.Add(Container, ZOrder);
	if (bOverlaysHidden) // added during photo mode / hidden HUD
	{
		OverlayVisBeforeHide.Add(Container, Container->GetVisibility());
		Container->SetVisibility(EVisibility::Collapsed);
	}
	ULocalPlayer* LocalPlayer = GetLocalPC() ? GetLocalPC()->GetLocalPlayer() : nullptr;
	const TSharedPtr<IGameLayerManager> LayerManager = Viewport->GetGameLayerManager();
	if (bBehindPauseMenu && LocalPlayer && LayerManager.IsValid()) LayerManager->AddWidgetForPlayer(LocalPlayer, Container, PauseMenuLayer);
	else Viewport->AddViewportWidgetContent(Container, ZOrder);
}

void APTSubsystem::SetPauseMenuOpen(bool bOpen)
{
	if (bOpen == bBehindPauseMenu) return;
	if (bOpen) RememberBlueprintSorting(); // before saving / quitting, usually
	UWorld* World = GetWorld();
	UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
	const AFGPlayerController* PC = Cast<AFGPlayerController>(GetLocalPC());
	ULocalPlayer* LocalPlayer = PC ? PC->GetLocalPlayer() : nullptr;
	const TSharedPtr<IGameLayerManager> LayerManager = Viewport ? Viewport->GetGameLayerManager() : nullptr;
	if (!Viewport || !LocalPlayer || !LayerManager.IsValid()) return;

	if (bOpen)
	{
		// one below the game UI (which holds the pause menu) in the player layer
		UFGGameUI* GameUI = PC->GetGameUI();
		int32 FrontZ = 0;
		if (UGameViewportSubsystem* ViewportSubsystem = UGameViewportSubsystem::Get(World))
		{
			if (GameUI && GameUI->IsInViewport()) FrontZ = ViewportSubsystem->GetWidgetSlot(GameUI).ZOrder;
		}
		PauseMenuLayer = FrontZ - 1;
	}
	bBehindPauseMenu = bOpen;

	for (auto It = OverlayZOrder.CreateIterator(); It; ++It)
	{
		const TSharedPtr<SWidget> Container = It->Key.Pin();
		if (!Container.IsValid()) { It.RemoveCurrent(); continue; }
		if (bOpen)
		{
			Viewport->RemoveViewportWidgetContent(Container.ToSharedRef());
			LayerManager->AddWidgetForPlayer(LocalPlayer, Container.ToSharedRef(), PauseMenuLayer);
		}
		else
		{
			LayerManager->RemoveWidgetForPlayer(LocalPlayer, Container.ToSharedRef());
			Viewport->AddViewportWidgetContent(Container.ToSharedRef(), It->Value);
		}
	}
	if (!bOpen) ShowErrorReport(); // an error that came while the pause menu was open
}

void APTSubsystem::SetLanguage(const FString& Setting)
{
	if (Setting == Settings.Language) return;
	Settings.Language = Setting;
	Settings.Save();
	PTLoc::Apply(Setting);
	// texts built into the menu (info popups, lists) need a new menu; not inside the click that asked for it
	bOpenLanguagePanelOnBuild = true;
	bMenuRebuildPending = true;
}

void APTSubsystem::SetMenuLayout(int32 Layout)
{
	Layout = FMath::Clamp(Layout, 0, 2);
	if (Layout == Settings.MenuLayout) return;
	Settings.MenuLayout = Layout;
	Settings.Save();
	bMenuRebuildPending = true; // not inside the click that asked for it
}

void APTSubsystem::SetMenuEdgeRight(bool bRight)
{
	if (bRight == Settings.bMenuEdgeRight) return;
	Settings.bMenuEdgeRight = bRight;
	Settings.Save();
	bMenuRebuildPending = true;
}

void APTSubsystem::SetMenuTheme(int32 Theme)
{
	Theme = FMath::Clamp(Theme, 0, (int32)PTTheme::EId::Num - 1);
	if (Theme == Settings.MenuTheme) return;
	// every theme starts with its own menu color; a color the player picked stays
	if (Settings.Accent.Equals(PTTheme::StartAccent(Settings.MenuTheme), 0.01f)) Settings.Accent = PTTheme::StartAccent(Theme);
	Settings.MenuTheme = Theme;
	Settings.Save();
	bMenuRebuildPending = true; // not inside the click that asked for it
}

void APTSubsystem::RebuildMenuNow()
{
	bMenuRebuildPending = false;
	if ((int32)PTTheme::Current() != Settings.MenuTheme)
	{
		// the toolkit windows are made once and keep the colors they were made with
		RemoveToolWindows();
		PTTheme::Apply(Settings.MenuTheme);
		CreateToolWindows();
	}
	if (!Menu.IsValid()) return;
	UWorld* World = GetWorld();
	UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
	const bool bWasOpen = bMenuOpen;
	if (bWasOpen) PutMenuOnScreen(Viewport, false);
	const float SettingsScroll = Menu->GetSettingsScroll();
	Menu.Reset();
	MenuContainer.Reset();
	MenuBackdrop.Reset();
	PrewarmMenu();
	if (Menu.IsValid()) Menu->SetSettingsScroll(SettingsScroll);
	if (bWasOpen && Viewport && MenuContainer.IsValid())
	{
		PutMenuOnScreen(Viewport, true);
		Menu->OnMenuShown();
		ApplyMenuInputMode(GetLocalPC());
	}
}

void APTSubsystem::PrewarmMenu()
{
	if (Menu.IsValid()) return;
	const double Start = FPlatformTime::Seconds();
	PTTheme::Apply(Settings.MenuTheme);
	SAssignNew(Menu, SPTMenu).Subsystem(this);
	MenuContainer = SNew(SWeakWidget).PossiblyNullContent(Menu.ToSharedRef());
	if (Settings.MenuLayout != 0)
	{
		TWeakPtr<SPTMenu> WeakMenu = Menu;
		TWeakPtr<SWidget> WeakContainer = MenuContainer;
		MenuBackdrop = SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("NoBorder"))
			// away together with the menu (admin panel, statistics)
			.Visibility_Lambda([WeakContainer]()
			{
				const TSharedPtr<SWidget> Container = WeakContainer.Pin();
				return Container.IsValid() && Container->GetVisibility() != EVisibility::Collapsed ? EVisibility::Visible : EVisibility::Collapsed;
			})
			.OnMouseButtonDown_Lambda([WeakMenu](const FGeometry&, const FPointerEvent& Event)
			{
				const TSharedPtr<SPTMenu> M = WeakMenu.Pin();
				return M.IsValid() ? M->OnBackdropClicked(Event) : FReply::Handled();
			})
			.OnMouseButtonUp_Lambda([](const FGeometry&, const FPointerEvent&) { return FReply::Handled(); });
	}
	UE_LOG(LogPioneerToolkit, Display, TEXT("Menu built in %.1f ms (%s)"), (FPlatformTime::Seconds() - Start) * 1000.0, bMenuOpen ? TEXT("open") : TEXT("ahead, while loading"));
}

void APTSubsystem::ApplyMenuInputMode(APlayerController* PC)
{
	if (!PC || !Menu.IsValid()) return;
	// the admin panel hides the menu while it is open: it gets the keys (Esc, its key)
	TSharedPtr<SWidget> Target = AdminPanel.IsValid() && AdminPanel->IsOpen() ? StaticCastSharedPtr<SWidget>(AdminPanel) : StaticCastSharedPtr<SWidget>(Menu);
	if (SessionStats.IsValid() && SessionStats->IsOpen()) Target = SessionStats; // the same for the statistics window
	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(Target);
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	PC->SetInputMode(Mode);
	PC->SetShowMouseCursor(true);
	if (FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().SetKeyboardFocus(Target, EFocusCause::SetDirectly);
	}
}

void APTSubsystem::CloseMenu(bool bForPopup)
{
	PTPerf::FScope PerfScope(PTPerf::MenuClose);
	if (!bMenuOpen) return;
	bMenuOpen = false;
	if (IrisBuddy.IsValid()) IrisBuddy->SetPlacing(false); // placing Iris (test panel) ends with the menu
	if (Notices.IsValid()) Notices->SetPlacing(false); // moving the notifications ends with the menu

	UWorld* World = GetWorld();
	if (UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr)
	{
		PutMenuOnScreen(Viewport, false);
	}
	// kept for the next open (only taken off the screen)
	if (Menu.IsValid()) Menu->OnMenuHidden();

	APlayerController* PC = GetLocalPC();
	if (!PC) return;

	if (bForPopup || bCursorWasVisible)
	{
		// a game window is (still) open: keep the cursor and let the game UI keep its focus
		FInputModeGameAndUI Mode;
		Mode.SetHideCursorDuringCapture(false);
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(Mode);
		PC->SetShowMouseCursor(true);
		return;
	}

	PC->SetInputMode(FInputModeGameOnly());
	PC->SetShowMouseCursor(false);
	if (FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().SetAllUserFocusToGameViewport();
	}
}

// ---------------------------------------------------------------- Error report

void APTSubsystem::ShowErrorReport()
{
	// not yet: before the world runs (StartWhenLoaded calls it), behind the pause menu or in photo mode (called when they end)
	// (the handle is gone once the world ends: nothing pops up while it is taken down)
	if (bDedicatedServer || !bWorldStarted || !ErrorReportHandle.IsValid() || !ErrorReport.IsValid() || bBehindPauseMenu || bOverlaysHidden) return;
	if (!PTErrorReport::HasPending()) return;
	const ENetMode NetMode = GetWorld() ? GetWorld()->GetNetMode() : NM_Standalone;
	const FString Context = NetMode == NM_Client ? TEXT("Joined client") : NetMode == NM_ListenServer ? TEXT("Host (multiplayer)") : TEXT("Single player");
	bool bCrash = false;
	if (!PTErrorReport::ConsumeNew(bCrash))
	{
		// nothing new to pop up for (same error again), but an open report gets the new lines
		if (ErrorReport->IsOpen() && !ErrorReport->IsCrash()) ErrorReport->SetReport(PTErrorReport::BuildReport(false, Context));
		return;
	}
	if (ErrorReport->IsOpen() && ErrorReport->IsCrash() && !bCrash) return; // the crash stays; the new error is in the log

	APlayerController* PC = GetLocalPC();
	if (!ErrorReport->IsOpen()) bCursorWasVisibleForReport = PC && PC->ShouldShowMouseCursor();
	ErrorReport->Open(PTErrorReport::BuildReport(bCrash, Context), bCrash);
	UE_LOG(LogPioneerToolkit, Display, TEXT("Error report: popup shown (%s)"), bCrash ? TEXT("crash of the last session") : TEXT("error"));
	if (PC)
	{
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(ErrorReport);
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(Mode);
		PC->SetShowMouseCursor(true);
	}
	if (FSlateApplication::IsInitialized()) FSlateApplication::Get().SetKeyboardFocus(ErrorReport, EFocusCause::SetDirectly);
}

void APTSubsystem::OnErrorReportClosed()
{
	APlayerController* PC = GetLocalPC();
	if (!PC) return;
	if (bMenuOpen) { ApplyMenuInputMode(PC); return; }
	if (bCursorWasVisibleForReport)
	{
		// a game window was open under it: keep the cursor, like CloseMenu
		FInputModeGameAndUI Mode;
		Mode.SetHideCursorDuringCapture(false);
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(Mode);
		PC->SetShowMouseCursor(true);
		return;
	}
	PC->SetInputMode(FInputModeGameOnly());
	PC->SetShowMouseCursor(false);
	if (FSlateApplication::IsInitialized()) FSlateApplication::Get().SetAllUserFocusToGameViewport();
}

// ---------------------------------------------------------------- HUD

void APTSubsystem::CreateHud()
{
	UWorld* World = GetWorld();
	UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
	if (!Viewport) return;
	PTTheme::Apply(Settings.MenuTheme);

	SAssignNew(Hud, SPTHud).Subsystem(this);
	HudContainer = SNew(SWeakWidget).PossiblyNullContent(Hud.ToSharedRef());
	AddOverlay(Viewport, HudContainer.ToSharedRef(), 50);

	SAssignNew(EnemyHealth, SPTEnemyHealth).Subsystem(this);
	EnemyHealthContainer = SNew(SWeakWidget).PossiblyNullContent(EnemyHealth.ToSharedRef());
	AddOverlay(Viewport, EnemyHealthContainer.ToSharedRef(), 49);

	SAssignNew(GameButtons, SPTGameButtons).Subsystem(this);
	GameButtonsContainer = SNew(SWeakWidget).PossiblyNullContent(GameButtons.ToSharedRef());
	AddOverlay(Viewport, GameButtonsContainer.ToSharedRef(), 950);

	SAssignNew(InfButtons, SPTInfButtons).Subsystem(this);
	InfButtonsContainer = SNew(SWeakWidget).PossiblyNullContent(InfButtons.ToSharedRef());
	AddOverlay(Viewport, InfButtonsContainer.ToSharedRef(), 951);

	PT_CreateChat(this, Viewport, ChatWidget, ChatContainer);
	StartKeyInput();

	SAssignNew(FavBar, SPTFavBar).Subsystem(this);
	FavBarContainer = SNew(SWeakWidget).PossiblyNullContent(FavBar.ToSharedRef());
	AddOverlay(Viewport, FavBarContainer.ToSharedRef(), 1010); // above the menu, so it can be used while the menu is open (ring / edge bar: UpdateBarLayers)

	SAssignNew(FlyBar, SPTFlyBar).Subsystem(this);
	FlyBarContainer = SNew(SWeakWidget).PossiblyNullContent(FlyBar.ToSharedRef());
	AddOverlay(Viewport, FlyBarContainer.ToSharedRef(), 1011);

	SAssignNew(TpBar, SPTTeleportBar).Subsystem(this);
	TpBarContainer = SNew(SWeakWidget).PossiblyNullContent(TpBar.ToSharedRef());
	AddOverlay(Viewport, TpBarContainer.ToSharedRef(), 1012);

	SAssignNew(ToggleBar, SPTToggleBar).Subsystem(this);
	ToggleBarContainer = SNew(SWeakWidget).PossiblyNullContent(ToggleBar.ToSharedRef());
	AddOverlay(Viewport, ToggleBarContainer.ToSharedRef(), 1015);

	SAssignNew(StopwatchBar, SPTStopwatchBar).Subsystem(this);
	StopwatchBarContainer = SNew(SWeakWidget).PossiblyNullContent(StopwatchBar.ToSharedRef());
	AddOverlay(Viewport, StopwatchBarContainer.ToSharedRef(), 1013);

	SAssignNew(PerfBar, SPTPerfBar).Subsystem(this);
	PerfBarContainer = SNew(SWeakWidget).PossiblyNullContent(PerfBar.ToSharedRef());
	AddOverlay(Viewport, PerfBarContainer.ToSharedRef(), 1014);

	// easter egg: Iris in the game (collapsed while she is away); above the menu, so the test buttons can be seen working
	SAssignNew(IrisBuddy, SPTIrisBuddy).Accent_Lambda([this]() { return PTTheme::OnDark(Settings.Accent); })
		.Spot(Settings.IrisPos)
		.OnMoved([this](FVector2D Pos) { Settings.IrisPos = Pos; Settings.Save(); });
	IrisBuddyContainer = SNew(SWeakWidget).PossiblyNullContent(IrisBuddy.ToSharedRef());
	AddOverlay(Viewport, IrisBuddyContainer.ToSharedRef(), 1005);

	// own notifications: the game's top-left messages as toolkit toasts (empty and not ticking while none is shown)
	SAssignNew(Notices, SPTNotices).Accent_Lambda([this]() { return PTTheme::OnDark(Settings.Accent); })
		.Pos(Settings.NoticesPos)
		.OnMoved([this](FVector2D Pos) { Settings.NoticesPos = Pos; Settings.Save(); });
	NoticesContainer = SNew(SWeakWidget).PossiblyNullContent(Notices.ToSharedRef());
	// above the menu, so the stack can be dragged while the menu is open (toasts themselves let every click through)
	AddOverlay(Viewport, NoticesContainer.ToSharedRef(), 1004);

	// "Machine inspect" window (collapsed while no machine is looked at); above the menu, so it can be dragged there
	SAssignNew(Inspect, SPTInspect).Accent_Lambda([this]() { return PTTheme::OnDark(Settings.Accent); })
		.BgOpacity_Lambda([this]() { return Settings.InspectBgOpacity; })
		.Pos(Settings.InspectPos)
		.OnMoved([this](FVector2D Pos) { Settings.InspectPos = Pos; Settings.Save(); });
	bInspectPlacing = false;
	InspectContainer = SNew(SWeakWidget).PossiblyNullContent(Inspect.ToSharedRef());
	AddOverlay(Viewport, InspectContainer.ToSharedRef(), 1004);

	CreateToolWindows();
}

void APTSubsystem::CreateToolWindows()
{
	UWorld* World = GetWorld();
	UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
	if (!Viewport) return;

	// "Alternate recipes" window above the menu (collapsed until opened from the Research browser)
	SAssignNew(AltRecipes, SPTAltRecipes).Subsystem(this);
	AltRecipesContainer = SNew(SWeakWidget).PossiblyNullContent(AltRecipes.ToSharedRef());
	AddOverlay(Viewport, AltRecipesContainer.ToSharedRef(), 1003);

	// "Player permissions" (admin panel) above the menu, collapsed until the host opens it
	SAssignNew(AdminPanel, SPTAdminPanel).Subsystem(this);
	AdminPanelContainer = SNew(SWeakWidget).PossiblyNullContent(AdminPanel.ToSharedRef());
	AddOverlay(Viewport, AdminPanelContainer.ToSharedRef(), 1003);

	// "Session statistics" above the menu, collapsed until opened (World page, playtime popup, its key)
	SAssignNew(SessionStats, SPTSessionStats).Subsystem(this);
	SessionStatsContainer = SNew(SWeakWidget).PossiblyNullContent(SessionStats.ToSharedRef());
	AddOverlay(Viewport, SessionStatsContainer.ToSharedRef(), 1003);

	// "Players" window above the menu (multiplayer, collapsed until opened from the menu's title line)
	SAssignNew(PlayerList, SPTPlayerList).Subsystem(this);
	PlayerListContainer = SNew(SWeakWidget).PossiblyNullContent(PlayerList.ToSharedRef());
	AddOverlay(Viewport, PlayerListContainer.ToSharedRef(), 1003);

	// "Activity log" window above the menu (host / server admin, collapsed until opened from the admin line)
	SAssignNew(ActivityLog, SPTActivityLog).Subsystem(this);
	ActivityLogContainer = SNew(SWeakWidget).PossiblyNullContent(ActivityLog.ToSharedRef());
	AddOverlay(Viewport, ActivityLogContainer.ToSharedRef(), 1003);

	// error report popup above everything of the toolkit (collapsed until an error is caught)
	SAssignNew(ErrorReport, SPTErrorReport).Accent_Lambda([this]() { return Settings.Accent; })
		.OnClosed(FSimpleDelegate::CreateUObject(this, &APTSubsystem::OnErrorReportClosed));
	ErrorReportContainer = SNew(SWeakWidget).PossiblyNullContent(ErrorReport.ToSharedRef());
	AddOverlay(Viewport, ErrorReportContainer.ToSharedRef(), 1020);
}

void APTSubsystem::RemoveToolWindows()
{
	UWorld* World = GetWorld();
	UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
	auto Remove = [this, Viewport](TSharedPtr<SWidget> Container)
	{
		if (!Container.IsValid()) return;
		if (Viewport) Viewport->RemoveViewportWidgetContent(Container.ToSharedRef());
		OverlayZOrder.Remove(Container);
	};
	Remove(AltRecipesContainer);
	Remove(AdminPanelContainer);
	Remove(SessionStatsContainer);
	Remove(PlayerListContainer);
	Remove(ActivityLogContainer);
	Remove(ErrorReportContainer);
	AltRecipesContainer.Reset();
	AltRecipes.Reset();
	AdminPanelContainer.Reset();
	AdminPanel.Reset();
	SessionStatsContainer.Reset();
	SessionStats.Reset();
	PlayerListContainer.Reset();
	PlayerList.Reset();
	ActivityLogContainer.Reset();
	ActivityLog.Reset();
	ErrorReportContainer.Reset();
	ErrorReport.Reset();
}

void APTSubsystem::RemoveHud()
{
	SetPauseMenuOpen(false); // widgets moved under the pause menu go back first (removed from the viewport below)
	RemoveToolWindows();
	UWorld* World = GetWorld();
	if (UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr)
	{
		if (HudContainer.IsValid()) Viewport->RemoveViewportWidgetContent(HudContainer.ToSharedRef());
		if (GameButtonsContainer.IsValid()) Viewport->RemoveViewportWidgetContent(GameButtonsContainer.ToSharedRef());
		if (InfButtonsContainer.IsValid()) Viewport->RemoveViewportWidgetContent(InfButtonsContainer.ToSharedRef());
		if (EnemyHealthContainer.IsValid()) Viewport->RemoveViewportWidgetContent(EnemyHealthContainer.ToSharedRef());
		if (ChatContainer.IsValid()) Viewport->RemoveViewportWidgetContent(ChatContainer.ToSharedRef());
		if (FavBarContainer.IsValid()) Viewport->RemoveViewportWidgetContent(FavBarContainer.ToSharedRef());
		if (FlyBarContainer.IsValid()) Viewport->RemoveViewportWidgetContent(FlyBarContainer.ToSharedRef());
		if (TpBarContainer.IsValid()) Viewport->RemoveViewportWidgetContent(TpBarContainer.ToSharedRef());
		if (ToggleBarContainer.IsValid()) Viewport->RemoveViewportWidgetContent(ToggleBarContainer.ToSharedRef());
		if (StopwatchBarContainer.IsValid()) Viewport->RemoveViewportWidgetContent(StopwatchBarContainer.ToSharedRef());
		if (PerfBarContainer.IsValid()) Viewport->RemoveViewportWidgetContent(PerfBarContainer.ToSharedRef());
		if (IrisBuddyContainer.IsValid()) Viewport->RemoveViewportWidgetContent(IrisBuddyContainer.ToSharedRef());
		if (NoticesContainer.IsValid()) Viewport->RemoveViewportWidgetContent(NoticesContainer.ToSharedRef());
		if (InspectContainer.IsValid()) Viewport->RemoveViewportWidgetContent(InspectContainer.ToSharedRef());
	}
	NoticesContainer.Reset();
	Notices.Reset();
	InspectContainer.Reset();
	Inspect.Reset();
	IrisBuddyContainer.Reset();
	IrisBuddy.Reset();
	StopKeyInput();
	ChatContainer.Reset();
	bChatOnTop = false;
	bChatPreview = false;
	ChatWidget.Reset();
	FavBarContainer.Reset();
	FavBar.Reset();
	FlyBarContainer.Reset();
	FlyBar.Reset();
	TpBarContainer.Reset();
	TpBar.Reset();
	ToggleBarContainer.Reset();
	ToggleBar.Reset();
	StopwatchBarContainer.Reset();
	StopwatchBar.Reset();
	PerfBarContainer.Reset();
	PerfBar.Reset();
	PTPerf::GEnabled = false;
	GameButtonsContainer.Reset();
	GameButtons.Reset();
	InfButtonsContainer.Reset();
	InfButtons.Reset();
	EnemyHealthContainer.Reset();
	EnemyHealth.Reset();
	HudContainer.Reset();
	OverlayZOrder.Reset();
	bBehindPauseMenu = false;
	Hud.Reset();
}

// ---------------------------------------------------------------- Factory

static AFGGameState* PT_GetGameState(const UObject* Ctx)
{
	const UWorld* World = Ctx ? Ctx->GetWorld() : nullptr;
	return World ? World->GetGameState<AFGGameState>() : nullptr;
}

bool APTSubsystem::GetNoCost() const
{
	if (!IsJoinedClient() && IsNoCostOnlyMe()) return true;
	const AFGGameState* GS = PT_GetGameState(this);
	if (GS && GS->GetCheatNoCost()) return true;
	// dedicated server admin with No cost "only me": the own build cost rule
	const APlayerController* PC = IsJoinedClient() ? GetLocalPC() : nullptr;
	const AFGPlayerState* PS = PC ? PC->GetPlayerState<AFGPlayerState>() : nullptr;
	return PS && PS->IsServerAdmin() && PS->GetPlayerRules().NoBuildCost;
}
bool APTSubsystem::GetNoPower() const { const AFGGameState* GS = PT_GetGameState(this); return GS && GS->GetCheatNoPower(); }
bool APTSubsystem::GetNoFuel() const  { const AFGGameState* GS = PT_GetGameState(this); return GS && GS->GetCheatNoFuel(); }
void APTSubsystem::SetNoCost(bool b)
{
	if (ForwardGlobal(EPTGlobal::NoCost, b)) return;
	Settings.bNoCost = b;
	Settings.Save();
	if (AFGGameState* GS = PT_GetGameState(this)) if (!IsNoCostOnlyMe()) GS->SetCheatNoCost(b);
	ApplyNoCostScope();
}
void APTSubsystem::SetNoPower(bool b) { if (ForwardGlobal(EPTGlobal::NoPower, b)) return; Settings.bNoPower = b; Settings.Save(); if (AFGGameState* GS = PT_GetGameState(this)) GS->SetCheatNoPower(b); }
void APTSubsystem::SetNoFuel(bool b)  { if (ForwardGlobal(EPTGlobal::NoFuel, b)) return; Settings.bNoFuel = b;  Settings.Save(); if (AFGGameState* GS = PT_GetGameState(this)) GS->SetCheatNoFuel(b); }

bool APTSubsystem::ApplySavedCheats()
{
	AFGGameState* GS = PT_GetGameState(this);
	APlayerController* PC = GetLocalPC();
	AFGPlayerState* PS = PC ? PC->GetPlayerState<AFGPlayerState>() : nullptr;
	AFGTimeOfDaySubsystem* Time = AFGTimeOfDaySubsystem::Get(GetWorld());
	if (!GS || !PS || !Time || !GetPlayer()) return false; // not ready yet, try again next tick
	if (IsJoinedClient())
	{
		// the world-wide cheats belong to the server; only invincible is ours, asked from the server
		if (!Settings.bGod || FPTGameAccess::GetGodMode(PS)) return true;
		UPTRemoteCallObject* Rco = GetServerRco();
		if (!Rco) return false; // the bridge arrives a moment after joining
		Rco->Server_SetGod(true);
		return true;
	}

	if (IsNoCostOnlyMe()) ApplyNoCostScope();
	else if (GS->GetCheatNoCost() != Settings.bNoCost) GS->SetCheatNoCost(Settings.bNoCost);
	if (GS->GetCheatNoPower() != Settings.bNoPower) GS->SetCheatNoPower(Settings.bNoPower);
	if (GS->GetCheatNoFuel() != Settings.bNoFuel) GS->SetCheatNoFuel(Settings.bNoFuel);
	if (FPTGameAccess::GetGodMode(PS) != Settings.bGod) PS->SetGodMode(Settings.bGod);
	if (Settings.bTimeOfDayPaused) Time->SetTimeSpeedMultiplier(0.f);
	return true;
}

// ---------------------------------------------------------------- Display

void APTSubsystem::SetShowFps(bool bShow)
{
	Settings.bShowFps = bShow;
	Settings.Save();
}

void APTSubsystem::SetShowFlyHud(bool bShow)
{
	Settings.bShowFlyHud = bShow;
	Settings.Save();
}

void APTSubsystem::SetBlueprintTabButton(bool bShow)
{
	Settings.bBlueprintTabButton = bShow;
	Settings.Save();
}

void APTSubsystem::PlayToggleSound(bool bOn)
{
	// game speed: two tones, up when switched on, down when switched off
	if (bOn) PlayTones({ FVector2D(660.f, 0.07f), FVector2D(990.f, 0.07f) });
	else PlayTones({ FVector2D(990.f, 0.07f), FVector2D(660.f, 0.07f) });
}

void APTSubsystem::PlayTones(const TArray<FVector2D>& Tones)
{
	// generated sound (the game's own sounds live in Wwise and are not reachable by name)
	// each tone: X = frequency in Hz (0 = silence), Y = length in seconds
	constexpr int32 SampleRate = 44100;
	TArray<int16> Pcm;
	float Total = 0.f;
	for (const FVector2D& Tone : Tones)
	{
		const int32 Samples = FMath::Max(1, FMath::RoundToInt(Tone.Y * SampleRate));
		Total += Tone.Y;
		for (int32 i = 0; i < Samples; ++i)
		{
			if (Tone.X <= 0.f) { Pcm.Add(0); continue; }
			const float T = (float)i / SampleRate;
			const float Edge = FMath::Min(1.f, FMath::Min(i, Samples - 1 - i) / (0.008f * SampleRate)); // no clicks
			Pcm.Add((int16)(FMath::Sin(2.f * PI * Tone.X * T) * 0.22f * Edge * 32767.f));
		}
	}

	USoundWaveProcedural* Wave = NewObject<USoundWaveProcedural>(this);
	Wave->SetSampleRate(SampleRate);
	Wave->NumChannels = 1;
	Wave->Duration = Total;
	Wave->SoundGroup = SOUNDGROUP_Default;
	Wave->bLooping = false;
	Wave->QueueAudio(reinterpret_cast<const uint8*>(Pcm.GetData()), Pcm.Num() * sizeof(int16));
	ToggleSound = Wave; // keep it alive while it plays
	UGameplayStatics::PlaySound2D(this, Wave);
}

FString APTSubsystem::GetLocalPlayerName() const
{
	const APlayerController* PC = GetLocalPC();
	return PC && PC->PlayerState ? PC->PlayerState->GetPlayerName() : FString();
}

void APTSubsystem::SyncListWidgets()
{
	if (FavBar.IsValid()) FavBar->SyncNow();
	if (TpBar.IsValid()) TpBar->SyncNow();
	if (ToggleBar.IsValid()) ToggleBar->SyncNow();
	if (Menu.IsValid()) Menu->SyncTeleportList(false); // stars and names in place; added / deleted rows next frame
}

