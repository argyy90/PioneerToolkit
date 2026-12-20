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
#include "UI/SPTGameButtons.h"
#include "UI/SPTAltRecipes.h"
#include "UI/SPTAdminPanel.h"
#include "UI/SPTErrorReport.h"
#include "PTErrorReport.h"
#include "UI/SPTInfButtons.h"
#include "UI/SPTEnemyHealth.h"
#include "UI/SPTChat.h"
#include "UI/SPTFavBar.h"
#include "UI/SPTPerf.h"
#include "PTPerf.h"
#include "Framework/Application/IInputProcessor.h"

void PT_CreateChat(APTSubsystem* Self, UGameViewportClient* Viewport, TSharedPtr<SPTChat>& OutWidget, TSharedPtr<SWidget>& OutContainer, TSharedPtr<IInputProcessor>& OutProcessor);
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
	if (Settings.bDepotUploadFast) ApplyDepotUpload(true); // uploaders that read the time before the toolkit started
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
		Super::EndPlay(EndPlayReason);
		return;
	}
	StopIris();
	StopNotices(); // the game's panel visible again, autosave events unbound
	PTBuildMenuSearch::OnWorldEnd();
	GPTOwnChatActive = false; // main menu and the next world: game chat key works until our chat says otherwise
	if (bMenuOpen) CloseMenu();
	FInternationalization::Get().OnCultureChanged().Remove(CultureChangedHandle);
	Menu.Reset(); // the kept menu belongs to this world
	MenuContainer.Reset();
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
	if (PC && !bMenuOpen && PC->WasInputKeyJustPressed(Settings.MenuKey))
	{
		OpenMenu();
	}
	else if (PC && !bMenuOpen && Settings.GameSpeedKey.IsValid() && PC->WasInputKeyJustPressed(Settings.GameSpeedKey))
	{
		SetGameSpeedActive(!IsGameSpeedActive()); // joined client: the server's state
	}
	else if (PC && !bMenuOpen && Settings.StopwatchKey.IsValid() && PC->WasInputKeyJustPressed(Settings.StopwatchKey))
	{
		ToggleStopwatch();
	}
	else if (PC && !bMenuOpen && Settings.AdminPanelKey.IsValid() && PC->WasInputKeyJustPressed(Settings.AdminPanelKey) && CanEditPermissions())
	{
		OpenMenu(); // the panel lives on top of the (hidden) menu
		OpenAdminPanel();
	}
	else if (PC && !bMenuOpen && Settings.HealKey.IsValid() && PC->WasInputKeyJustPressed(Settings.HealKey))
	{
		HealPlayer();
	}
	else if (PC && !bMenuOpen && Settings.FlyKey.IsValid() && PC->WasInputKeyJustPressed(Settings.FlyKey))
	{
		SetFly(!IsFlyEnabled());
	}
	else if (PC && !bMenuOpen && Settings.HideHudKey.IsValid() && PC->WasInputKeyJustPressed(Settings.HideHudKey))
	{
		SetHideHudForShots(!bHideHudForShots);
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
		if (PC && (PC->WasInputKeyJustPressed(Settings.MenuKey) || PC->WasInputKeyJustPressed(EKeys::Escape)))
		{
			CloseMenu();
			return;
		}
		// ...or switch back to game input (cursor hidden, character moves)
		// the "Alternate recipes" window above the menu is part of it (its search box, its scroll bar drag)
		const bool bAltHasInput = (AltRecipes.IsValid() && AltRecipes->OwnsInput()) || (AdminPanel.IsValid() && AdminPanel->OwnsInput()) || (ErrorReport.IsValid() && ErrorReport->OwnsInput());
		if (PC && FSlateApplication::IsInitialized() && !bAltHasInput && (!PC->ShouldShowMouseCursor() || !Menu->HasAnyUserFocusOrFocusedDescendants()))
		{
			FSlateApplication& App = FSlateApplication::Get();
			const TSharedPtr<SWidget> Focused = App.GetUserFocusedWidget(0);
			const bool bGameTookIt = !Focused.IsValid() || Focused->GetType() == FName(TEXT("SViewport"));
			if (bGameTookIt || Menu->HasAnyUserFocusOrFocusedDescendants())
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

void APTSubsystem::TickDedicatedServer()
{
	// the server part only (see BeginPlay): no player, menu, HUD, chat or Iris here
	if (!bWorldStarted)
	{
		StartWaitCapped += FMath::Min((float)FApp::GetDeltaTime(), 0.1f);
		if (IsAsyncLoading() && StartWaitCapped < 15.f) return;
		bWorldStarted = true;
		PushServerState();
		if (Settings.bDepotUploadFast) ApplyDepotUpload(true);
		UE_LOG(LogPioneerToolkit, Display, TEXT("Dedicated server: world loaded, server part started"));
	}
	const float RealDelta = FApp::GetDeltaTime();
	GameSpeedTimer -= RealDelta;
	if (GameSpeedTimer <= 0.f)
	{
		GameSpeedTimer = 1.f;
		if (bGameSpeedActive) ApplyGameSpeed();
		PushServerState();
		PushInfState();
		if (GetWorld() && GetWorld()->GetGameState())
		{
			const int32 Players = GetWorld()->GetGameState()->PlayerArray.Num();
			if (Players > KnownPlayerCount) FlushChangedNodes();
			KnownPlayerCount = Players;
		}
	}
	TickInf();
	RunEventChecks(RealDelta);
	SinkTimer -= RealDelta;
	if (SinkTimer <= 0.f)
	{
		SinkTimer = 5.f;
		if (Settings.bSinkEverything) ApplySinkEverything();
		if (Settings.bSinkEverything || Settings.bTrashEverything) ApplyDiscardOverride();
		if (Settings.bBeltLengthUnlimited) ApplyBeltLength();
	}
	if (!bResearchTimesApplied) ApplyResearchTimes();
	if (!bSavedCheatsApplied)
	{
		// the world-wide toggles from the server's PioneerToolkit.json (ApplySavedCheats needs a local player)
		AFGGameState* GS = GetWorld() ? GetWorld()->GetGameState<AFGGameState>() : nullptr;
		AFGTimeOfDaySubsystem* Time = AFGTimeOfDaySubsystem::Get(GetWorld());
		if (GS && Time)
		{
			bSavedCheatsApplied = true;
			if (!IsNoCostOnlyMe() && GS->GetCheatNoCost() != Settings.bNoCost) GS->SetCheatNoCost(Settings.bNoCost); // "only me": PushServerState
			if (GS->GetCheatNoPower() != Settings.bNoPower) GS->SetCheatNoPower(Settings.bNoPower);
			if (GS->GetCheatNoFuel() != Settings.bNoFuel) GS->SetCheatNoFuel(Settings.bNoFuel);
			if (Settings.bTimeOfDayPaused) Time->SetTimeSpeedMultiplier(0.f);
			UE_LOG(LogPioneerToolkit, Display, TEXT("Dedicated server: world toggles applied (no cost %d, no power %d, no fuel %d, time paused %d)"),
				Settings.bNoCost, Settings.bNoPower, Settings.bNoFuel, Settings.bTimeOfDayPaused);
		}
	}
	if (!bNodePurityApplied)
	{
		bNodePurityApplied = true;
		ApplyNodePurity(); // also when off: a save from while it was on gets its originals back
	}
	CheckNodePurityForget();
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
	if (IsCheckDue(HoverpackCheckFrame)) ApplyHoverpackRange(); // also other players' (multiplayer host)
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

bool APTSubsystem::IsJoinedClient() const
{
	const UWorld* World = GetWorld();
	return World && World->GetNetMode() == NM_Client;
}

UPTRemoteCallObject* APTSubsystem::GetServerRco() const
{
	if (!IsJoinedClient()) return nullptr;
	AFGPlayerController* PC = Cast<AFGPlayerController>(GetLocalPC());
	return PC ? PC->GetRemoteCallObjectOfClass<UPTRemoteCallObject>() : nullptr;
}

FText APTSubsystem::NoServerModText()
{
	return NSLOCTEXT("PioneerToolkit", "T_NoServerMod", "The server does not have Pioneer Toolkit installed");
}

// ---------------------------------------------------------------- Multiplayer: world-wide settings

APTServerState* APTSubsystem::GetServerState() const
{
	if (!CachedServerState.IsValid()) CachedServerState = APTServerState::Get(this);
	return CachedServerState.Get();
}

bool APTSubsystem::ForwardGlobal(EPTGlobal Key, float Value)
{
	if (!IsJoinedClient()) return false;
	EPTPerm Perm = EPTPerm::Count;
	if (PTPerm::ForGlobal((uint8)Key, Perm) && BlockedByHost(Perm)) return true; // the host forbids it: nothing happens
	if (UPTRemoteCallObject* Rco = GetServerRco()) Rco->Server_SetGlobal((uint8)Key, Value);
	return true; // without the toolkit on the server nothing happens
}

void APTSubsystem::PushServerState()
{
	if (IsJoinedClient()) return;
	ApplyNoCostScope(); // every second: players who joined, admin logins
	APTServerState* State = GetServerState();
	if (!State) return; // single player: nobody to tell
	const bool bChanged = State->bGameSpeedActive != bGameSpeedActive || State->GameSpeed != Settings.GameSpeed
		|| State->ForcedWeather != Settings.ForcedWeather || State->bTimeOfDayPaused != Settings.bTimeOfDayPaused
		|| State->bNoResearchTime != Settings.bNoResearchTime || State->HardDriveTime != Settings.HardDriveTime
		|| State->World != FPTWorldSettings::From(Settings) || State->ClientDenied != Settings.ClientDenied;
	if (!bChanged) return;
	const bool bPermsChanged = State->ClientDenied != Settings.ClientDenied;
	State->ClientDenied = Settings.ClientDenied;
	State->bGameSpeedActive = bGameSpeedActive;
	State->GameSpeed = Settings.GameSpeed;
	State->ForcedWeather = Settings.ForcedWeather;
	State->bTimeOfDayPaused = Settings.bTimeOfDayPaused;
	State->bNoResearchTime = Settings.bNoResearchTime;
	State->HardDriveTime = Settings.HardDriveTime;
	State->World = FPTWorldSettings::From(Settings);
	++State->Revision;
	State->ForceNetUpdate();
	if (bPermsChanged) UPTRemoteCallObject::EnforcePermsForAll(this); // what a client has on now and may no longer use
}

void APTSubsystem::TickServerState()
{
	const APTServerState* State = IsJoinedClient() ? GetServerState() : nullptr;
	if (State && (State->InfRevision != SeenInfRevision || (InfPullRetryAt >= 0.0 && FPlatformTime::Seconds() >= InfPullRetryAt))) PullInfState();
	if (!State || State->Revision == SeenServerRevision) return;
	SeenServerRevision = State->Revision;
	if (State->ClientDenied != SeenClientDenied)
	{
		// the host set something to "only me": what we have on of it is switched off here too (the server already ignores it)
		const uint64 NewlyDenied = State->ClientDenied & ~SeenClientDenied;
		SeenClientDenied = State->ClientDenied;
		if (NewlyDenied && !IsLocalServerAdmin()) SwitchOffDeniedOwnCheats(NewlyDenied);
	}
	// what only shows on this screen: the weather, research times in the MAM / HUB
	if (State->ForcedWeather != SeenServerWeather)
	{
		const int32 Old = SeenServerWeather;
		SeenServerWeather = State->ForcedWeather;
		ApplyWeatherChange(Old);
	}
	ApplyResearchTimes(); // the menu reads the server's values itself (state colors refresh 4x per second)
	// factory / build limits / vehicles: Settings holds the server's values while we are here, our own are kept for the file
	const FPTWorldSettings Mine = FPTWorldSettings::From(Settings);
	if (Mine != State->World)
	{
		if (!Settings.OwnWorldValues.IsSet()) Settings.OwnWorldValues = Mine;
		State->World.To(Settings);
		ApplyWorldSettingsChange(Mine);
	}
}

void APTSubsystem::ApplyWorldSettingsChange(const FPTWorldSettings& Old)
{
	const FPTWorldSettings Now = FPTWorldSettings::From(Settings);
	UE_LOG(LogPioneerToolkit, Display, TEXT("Multiplayer: server world settings (sink %d, trash %d, length %d/0x%02x, stubby %d)"),
		Now.bSinkEverything, Now.bTrashEverything, Now.bBeltLengthUnlimited, Now.LengthTypes, Now.bStubbyLifts);
	if (Old.bSinkEverything != Now.bSinkEverything) ApplySinkEverything();
	if (Old.bSinkEverything != Now.bSinkEverything || Old.bTrashEverything != Now.bTrashEverything) ApplyDiscardOverride();
	if (Old.bBeltLengthUnlimited != Now.bBeltLengthUnlimited || Old.LengthTypes != Now.LengthTypes) ApplyBeltLength(); // holograms are ours
	if (Old.bStubbyLifts != Now.bStubbyLifts)
	{
		if (Now.bStubbyLifts) TickStubbyLifts();
		else RestoreStubbyLifts();
	}
	if (Old.AllNodesPurity != Now.AllNodesPurity || (Old.bNodeUpgradeEnabled && !Now.bNodeUpgradeEnabled)) UPTNodeUpgradeWindow::CloseAny(); // the server changes the nodes / turned it off
	// vehicles, the depot upload and the node purity run on the server only
}

void APTSubsystem::FlushChangedNodes()
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_Standalone) return;
	int32 Count = 0;
	for (TActorIterator<AFGResourceNode> It(World); It; ++It)
	{
		AFGResourceNode* Node = *It;
		if (!IsValid(Node) || FPTGameAccess::GetPurityOverride(Node) == (uint8)RP_MAX) continue;
		Node->FlushNetDormancy();
		Node->ForceNetUpdate();
		++Count;
	}
	UE_LOG(LogPioneerToolkit, Display, TEXT("Multiplayer: sent %d changed node purities"), Count);
}

void APTSubsystem::PushInfState()
{
	if (IsJoinedClient() || InfRevision == PushedInfRevision) return;
	APTServerState* State = GetServerState();
	if (!State) return;
	PushedInfRevision = InfRevision;
	State->Inf.Reset();
	for (const FPTInfEntry& Entry : InfEntries)
	{
		if (!Entry.Building.IsValid() || !Entry.Inventory.IsValid()) continue;
		FPTInfNet& Net = State->Inf.AddDefaulted_GetRef();
		Net.Building = Entry.Building.Get();
		Net.Inventory = Entry.Inventory.Get();
		Net.Slot = Entry.Slot;
		Net.Mode = (uint8)Entry.Mode;
		Net.Item = Entry.Item.Get();
		Net.bChosen = Entry.bChosen;
	}
	++State->InfRevision;
	State->ForceNetUpdate();
}

void APTSubsystem::PullInfState()
{
	const APTServerState* State = GetServerState();
	if (!State) return;
	const bool bRetry = SeenInfRevision == State->InfRevision; // same list, buildings that were missing may be here now
	const int32 OldNum = InfEntries.Num();
	SeenInfRevision = State->InfRevision;
	InfPullRetryAt = -1.0;
	InfEntries.Reset();
	InfChosen.Reset();
	for (const FPTInfNet& Net : State->Inf)
	{
		if (!Net.Building || !Net.Inventory)
		{
			InfPullRetryAt = FPlatformTime::Seconds() + 5.0; // not streamed in here yet: looked at again later
			continue;
		}
		FPTInfEntry& Entry = InfEntries.AddDefaulted_GetRef();
		Entry.Building = Net.Building.Get();
		Entry.Inventory = Net.Inventory.Get();
		Entry.Path = Net.Building->GetPathName();
		Entry.InventoryName = Net.Inventory->GetFName();
		Entry.Slot = Net.Slot;
		Entry.Mode = (EPTInfMode)FMath::Min<uint8>(Net.Mode, 2);
		Entry.Item = TSubclassOf<UFGItemDescriptor>(Net.Item.Get());
		Entry.bChosen = Net.bChosen;
		if (Net.bChosen && Net.Item) InfChosen.Add(TPair<TWeakObjectPtr<UFGInventoryComponent>, int32>(Net.Inventory.Get(), Net.Slot), TSubclassOf<UFGItemDescriptor>(Net.Item.Get()));
	}
	if (!bRetry || InfEntries.Num() != OldNum) ++InfRevision; // the panel is only rebuilt when something changed
}

void APTSubsystem::SetGlobalFromClient(EPTGlobal Key, float Value)
{
	const bool bOn = Value != 0.f;
	switch (Key)
	{
	case EPTGlobal::NoCost: SetNoCost(bOn); break;
	case EPTGlobal::NoPower: SetNoPower(bOn); break;
	case EPTGlobal::NoFuel: SetNoFuel(bOn); break;
	case EPTGlobal::GameSpeedActive: SetGameSpeedActive(bOn); break;
	case EPTGlobal::GameSpeed: SetGameSpeed(Value); break;
	case EPTGlobal::Weather: SetForcedWeather(FMath::RoundToInt(Value)); break;
	case EPTGlobal::TimeOfDayPaused: SetTimeOfDayPaused(bOn); break;
	case EPTGlobal::TimeOfDayHours: SetTimeOfDayHours(Value); break;
	case EPTGlobal::NoResearchTime: SetNoResearchTime(bOn); break;
	case EPTGlobal::HardDriveTime: SetHardDriveTime(Value); break;
	case EPTGlobal::SinkEverything: SetSinkEverything(bOn); break;
	case EPTGlobal::TrashEverything: SetTrashEverything(bOn); break;
	case EPTGlobal::BeltLengthUnlimited: SetBeltLengthUnlimited(bOn); break;
	case EPTGlobal::LengthType: { const int32 V = FMath::RoundToInt(Value); SetLengthTypeShown(V / 2, (V % 2) != 0); break; }
	case EPTGlobal::StubbyLifts: SetStubbyLifts(bOn); break;
	case EPTGlobal::DepotUploadFast: SetDepotUploadFast(bOn); break;
	case EPTGlobal::DepotUploadTier: SetDepotUploadTier(FMath::RoundToInt(Value)); break;
	case EPTGlobal::VehicleOption: { const int32 V = FMath::RoundToInt(Value); SetVehicleSpeedOption(V / 2, (V % 2) != 0); break; }
	case EPTGlobal::AllNodesPurity: { const int32 V = FMath::RoundToInt(Value); SetAllNodesPurity(V / 2, (V % 2) != 0); break; }
	case EPTGlobal::NodeUpgradeEnabled: SetNodeUpgradeEnabled(bOn); break;
	case EPTGlobal::InfButtons: SetInfButtons(bOn); break;
	case EPTGlobal::UnlockButtons: SetUnlockButtons(bOn); break;
	default: break;
	}
	PushServerState();
}

FText APTSubsystem::SendAction(EPTAction Action, UClass* Class, int32 Amount, const FText& Predicted)
{
	UPTRemoteCallObject* Rco = GetServerRco();
	if (!Rco) return NoServerModText();
	EPTPerm Perm = EPTPerm::Count;
	if (PTPerm::ForAction((uint8)Action, Perm) && BlockedByHost(Perm)) return NSLOCTEXT("PioneerToolkit", "PermDeniedTitle", "Turned off by the host");
	Rco->Server_Action((uint8)Action, Class, Amount);
	return Predicted;
}

AFGCharacterPlayer* APTSubsystem::GetActingPlayer() const
{
	return ActingPlayer.IsValid() ? ActingPlayer.Get() : GetPlayer();
}

int32 APTSubsystem::CountLockedOfTypes(const TArray<uint8>& Types) const
{
	AFGSchematicManager* Manager = AFGSchematicManager::Get(GetWorld());
	if (!Manager) return 0;
	TSet<UClass*> Locked;
	for (const uint8 Type : Types)
	{
		TArray<TSubclassOf<UFGSchematic>> OfType;
		Manager->GetAllSchematicsOfType((ESchematicType)Type, OfType);
		for (const TSubclassOf<UFGSchematic>& Class : OfType)
		{
			if (Class && !Manager->IsSchematicPurchased(Class)) Locked.Add(Class.Get());
		}
	}
	return Locked.Num();
}

FText APTSubsystem::DoActionForClient(EPTAction Action, UClass* Class, int32 Amount, AFGCharacterPlayer* Player)
{
	if (IsJoinedClient() || !Player) return FText::GetEmpty();
	TGuardValue<TWeakObjectPtr<AFGCharacterPlayer>> Acting(ActingPlayer, Player);
	switch (Action)
	{
	case EPTAction::CompleteMilestone: return CompleteCurrentMilestone();
	case EPTAction::AllMilestones: return UnlockAllMilestones();
	case EPTAction::AllResearch: return UnlockAllResearch();
	case EPTAction::AllAlternates: return UnlockAllAlternates();
	case EPTAction::AllAwesomeShop: return UnlockAllAwesomeShop();
	case EPTAction::BlueprintDesigners: return UnlockBlueprintDesigners();
	case EPTAction::UnlockSchematic: return (Class && Class->IsChildOf(UFGSchematic::StaticClass())) ? UnlockSchematic(Class) : FText::GetEmpty();
	case EPTAction::UnresearchSchematic: return (Class && Class->IsChildOf(UFGSchematic::StaticClass())) ? UnresearchSchematic(Class) : FText::GetEmpty();
	case EPTAction::UnlockResearchTree: return (Class && Class->IsChildOf(UFGResearchTree::StaticClass())) ? UnlockResearchTree(Class) : FText::GetEmpty();
	case EPTAction::GiveItem: return (Class && Class->IsChildOf(UFGItemDescriptor::StaticClass())) ? GiveItem(Class, FMath::Clamp(Amount, 1, 100000)) : FText::GetEmpty();
	case EPTAction::AddInventorySlots: return AddInventorySlots(FMath::Clamp(Amount, 1, 500));
	case EPTAction::ClearFillTrash: ClearInfAll(); return FText::GetEmpty();
	case EPTAction::ReloadBlueprints: return ReloadBlueprints();
	default: return FText::GetEmpty();
	}
}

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
	}
	if (!Menu.IsValid()) PrewarmMenu();
	if (!Menu.IsValid() || !MenuContainer.IsValid()) return;
	MenuContainer->SetVisibility(EVisibility::Visible); // hidden while the admin panel was open
	Viewport->AddViewportWidgetContent(MenuContainer.ToSharedRef(), 1000);
	Menu->OnMenuShown();

	ApplyMenuInputMode(PC);
	bMenuOpen = true;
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

void APTSubsystem::RebuildMenuNow()
{
	bMenuRebuildPending = false;
	if (!Menu.IsValid()) return;
	UWorld* World = GetWorld();
	UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
	const bool bWasOpen = bMenuOpen;
	if (bWasOpen && Viewport && MenuContainer.IsValid()) Viewport->RemoveViewportWidgetContent(MenuContainer.ToSharedRef());
	Menu.Reset();
	MenuContainer.Reset();
	PrewarmMenu();
	if (bWasOpen && Viewport && MenuContainer.IsValid())
	{
		Viewport->AddViewportWidgetContent(MenuContainer.ToSharedRef(), 1000);
		Menu->OnMenuShown();
		ApplyMenuInputMode(GetLocalPC());
	}
}

void APTSubsystem::PrewarmMenu()
{
	if (Menu.IsValid()) return;
	const double Start = FPlatformTime::Seconds();
	SAssignNew(Menu, SPTMenu).Subsystem(this);
	MenuContainer = SNew(SWeakWidget).PossiblyNullContent(Menu.ToSharedRef());
	UE_LOG(LogPioneerToolkit, Display, TEXT("Menu built in %.1f ms (%s)"), (FPlatformTime::Seconds() - Start) * 1000.0, bMenuOpen ? TEXT("open") : TEXT("ahead, while loading"));
}

void APTSubsystem::ApplyMenuInputMode(APlayerController* PC)
{
	if (!PC || !Menu.IsValid()) return;
	// the admin panel hides the menu while it is open: it gets the keys (Esc, its key)
	const TSharedPtr<SWidget> Target = AdminPanel.IsValid() && AdminPanel->IsOpen() ? StaticCastSharedPtr<SWidget>(AdminPanel) : StaticCastSharedPtr<SWidget>(Menu);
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
		if (MenuContainer.IsValid()) Viewport->RemoveViewportWidgetContent(MenuContainer.ToSharedRef());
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

	PT_CreateChat(this, Viewport, ChatWidget, ChatContainer, ChatInputProcessor);

	SAssignNew(FavBar, SPTFavBar).Subsystem(this);
	FavBarContainer = SNew(SWeakWidget).PossiblyNullContent(FavBar.ToSharedRef());
	AddOverlay(Viewport, FavBarContainer.ToSharedRef(), 1010); // above the menu, so it can be used while the menu is open

	SAssignNew(FlyBar, SPTFlyBar).Subsystem(this);
	FlyBarContainer = SNew(SWeakWidget).PossiblyNullContent(FlyBar.ToSharedRef());
	AddOverlay(Viewport, FlyBarContainer.ToSharedRef(), 1011);

	SAssignNew(TpBar, SPTTeleportBar).Subsystem(this);
	TpBarContainer = SNew(SWeakWidget).PossiblyNullContent(TpBar.ToSharedRef());
	AddOverlay(Viewport, TpBarContainer.ToSharedRef(), 1012);

	SAssignNew(StopwatchBar, SPTStopwatchBar).Subsystem(this);
	StopwatchBarContainer = SNew(SWeakWidget).PossiblyNullContent(StopwatchBar.ToSharedRef());
	AddOverlay(Viewport, StopwatchBarContainer.ToSharedRef(), 1013);

	SAssignNew(PerfBar, SPTPerfBar).Subsystem(this);
	PerfBarContainer = SNew(SWeakWidget).PossiblyNullContent(PerfBar.ToSharedRef());
	AddOverlay(Viewport, PerfBarContainer.ToSharedRef(), 1014);

	// easter egg: Iris in the game (collapsed while she is away); above the menu, so the test buttons can be seen working
	SAssignNew(IrisBuddy, SPTIrisBuddy).Accent_Lambda([this]() { return Settings.Accent; })
		.Spot(Settings.IrisPos)
		.OnMoved([this](FVector2D Pos) { Settings.IrisPos = Pos; Settings.Save(); });
	IrisBuddyContainer = SNew(SWeakWidget).PossiblyNullContent(IrisBuddy.ToSharedRef());
	AddOverlay(Viewport, IrisBuddyContainer.ToSharedRef(), 1005);

	// own notifications: the game's top-left messages as toolkit toasts (empty and not ticking while none is shown)
	SAssignNew(Notices, SPTNotices).Accent_Lambda([this]() { return Settings.Accent; })
		.Pos(Settings.NoticesPos)
		.OnMoved([this](FVector2D Pos) { Settings.NoticesPos = Pos; Settings.Save(); });
	NoticesContainer = SNew(SWeakWidget).PossiblyNullContent(Notices.ToSharedRef());
	// above the menu, so the stack can be dragged while the menu is open (toasts themselves let every click through)
	AddOverlay(Viewport, NoticesContainer.ToSharedRef(), 1004);

	// "Alternate recipes" window above the menu (collapsed until opened from the Research browser)
	SAssignNew(AltRecipes, SPTAltRecipes).Subsystem(this);
	AltRecipesContainer = SNew(SWeakWidget).PossiblyNullContent(AltRecipes.ToSharedRef());
	AddOverlay(Viewport, AltRecipesContainer.ToSharedRef(), 1003);

	// "Player permissions" (admin panel) above the menu, collapsed until the host opens it
	SAssignNew(AdminPanel, SPTAdminPanel).Subsystem(this);
	AdminPanelContainer = SNew(SWeakWidget).PossiblyNullContent(AdminPanel.ToSharedRef());
	AddOverlay(Viewport, AdminPanelContainer.ToSharedRef(), 1003);

	// error report popup above everything of the toolkit (collapsed until an error is caught)
	SAssignNew(ErrorReport, SPTErrorReport).Accent_Lambda([this]() { return Settings.Accent; })
		.OnClosed(FSimpleDelegate::CreateUObject(this, &APTSubsystem::OnErrorReportClosed));
	ErrorReportContainer = SNew(SWeakWidget).PossiblyNullContent(ErrorReport.ToSharedRef());
	AddOverlay(Viewport, ErrorReportContainer.ToSharedRef(), 1020);
}

void APTSubsystem::RemoveHud()
{
	SetPauseMenuOpen(false); // widgets moved under the pause menu go back first (removed from the viewport below)
	UWorld* World = GetWorld();
	if (UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr)
	{
		if (HudContainer.IsValid()) Viewport->RemoveViewportWidgetContent(HudContainer.ToSharedRef());
		if (GameButtonsContainer.IsValid()) Viewport->RemoveViewportWidgetContent(GameButtonsContainer.ToSharedRef());
		if (AltRecipesContainer.IsValid()) Viewport->RemoveViewportWidgetContent(AltRecipesContainer.ToSharedRef());
		if (AdminPanelContainer.IsValid()) Viewport->RemoveViewportWidgetContent(AdminPanelContainer.ToSharedRef());
		if (ErrorReportContainer.IsValid()) Viewport->RemoveViewportWidgetContent(ErrorReportContainer.ToSharedRef());
		if (InfButtonsContainer.IsValid()) Viewport->RemoveViewportWidgetContent(InfButtonsContainer.ToSharedRef());
		if (EnemyHealthContainer.IsValid()) Viewport->RemoveViewportWidgetContent(EnemyHealthContainer.ToSharedRef());
		if (ChatContainer.IsValid()) Viewport->RemoveViewportWidgetContent(ChatContainer.ToSharedRef());
		if (FavBarContainer.IsValid()) Viewport->RemoveViewportWidgetContent(FavBarContainer.ToSharedRef());
		if (FlyBarContainer.IsValid()) Viewport->RemoveViewportWidgetContent(FlyBarContainer.ToSharedRef());
		if (TpBarContainer.IsValid()) Viewport->RemoveViewportWidgetContent(TpBarContainer.ToSharedRef());
		if (StopwatchBarContainer.IsValid()) Viewport->RemoveViewportWidgetContent(StopwatchBarContainer.ToSharedRef());
		if (PerfBarContainer.IsValid()) Viewport->RemoveViewportWidgetContent(PerfBarContainer.ToSharedRef());
		if (IrisBuddyContainer.IsValid()) Viewport->RemoveViewportWidgetContent(IrisBuddyContainer.ToSharedRef());
		if (NoticesContainer.IsValid()) Viewport->RemoveViewportWidgetContent(NoticesContainer.ToSharedRef());
	}
	NoticesContainer.Reset();
	Notices.Reset();
	IrisBuddyContainer.Reset();
	IrisBuddy.Reset();
	if (ChatInputProcessor.IsValid() && FSlateApplication::IsInitialized()) FSlateApplication::Get().UnregisterInputPreProcessor(ChatInputProcessor);
	ChatInputProcessor.Reset();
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
	StopwatchBarContainer.Reset();
	StopwatchBar.Reset();
	PerfBarContainer.Reset();
	PerfBar.Reset();
	PTPerf::GEnabled = false;
	GameButtonsContainer.Reset();
	GameButtons.Reset();
	AltRecipesContainer.Reset();
	AltRecipes.Reset();
	AdminPanelContainer.Reset();
	AdminPanel.Reset();
	ErrorReportContainer.Reset();
	ErrorReport.Reset();
	InfButtonsContainer.Reset();
	InfButtons.Reset();
	EnemyHealthContainer.Reset();
	EnemyHealth.Reset();
	HudContainer.Reset();
	OverlayZOrder.Reset();
	bBehindPauseMenu = false;
	Hud.Reset();
}

// ---------------------------------------------------------------- Movement

bool APTSubsystem::IsFlying() const
{
	const AFGCharacterPlayer* Player = GetPlayer();
	const UCharacterMovementComponent* Move = Player ? Player->GetCharacterMovement() : nullptr;
	// the cheat flag alone is not enough: leaving a vehicle puts the player back to walking, but the flag stays set
	// (then double space and no clip thought we were still flying)
	if (!Move || Move->MovementMode != MOVE_Flying) return false;
	// joined client: the server's answer (ClientCheatFly) may leave the flag unset, fly switched on is enough there
	return Move->bCheatFlying || (IsJoinedClient() && Settings.bFlyEnabled);
}

void APTSubsystem::TickFlyResume(float RealDelta)
{
	// joined client: the server spawns the character where it was, but not flying (on a dedicated server our fly is
	// not part of the save): with fly on and the character in the air, start flying again once per character
	if (!IsJoinedClient() || !Settings.bFlyEnabled || IsPermDenied(EPTPerm::Fly)) return;
	AFGCharacterPlayer* Player = GetPlayer();
	if (!Player || FlyResumeChecked.Get() == Player) return;
	UFGCharacterMovementComponent* Move = Player->GetFGMovementComponent();
	if (!Move || !GetServerRco()) return;
	FlyResumeWait += RealDelta;
	if (Move->MovementMode == MOVE_Falling || (Move->MovementMode == MOVE_Flying && !Move->bCheatFlying))
	{
		FlyResumeChecked = Player;
		FlyResumeWait = 0.f;
		UE_LOG(LogPioneerToolkit, Display, TEXT("Multiplayer: spawned in the air with fly on, flying again"));
		StartFlying();
	}
	else if (FlyResumeWait > 3.f)
	{
		FlyResumeChecked = Player; // stood on the ground after spawning: nothing to do
		FlyResumeWait = 0.f;
	}
}

void APTSubsystem::StartFlying()
{
	AFGCharacterPlayer* Player = GetPlayer();
	if (!Player) return;
	if (IsJoinedClient())
	{
		if (BlockedByHost(EPTPerm::Fly)) return;
		// the game's Server_CheatFly is refused by the server: our RCO does it (only if the server has the toolkit)
		UPTRemoteCallObject* Rco = GetServerRco();
		const FPTFlyPreset* Preset = GetActiveFlyPreset();
		if (!Rco || !Preset) return;
		const float Speed = FMath::Max(1.f, Preset->Speed) * 100.f;
		const float Sprint = Speed * FMath::Max(1.f, Preset->SprintMultiplier);
		Rco->Server_SetFly(true, Speed, Sprint);
		// fly right away here too (like the engine's fly cheat does on the client); the game's ClientCheatFly
		// does not set bCheatFlying on the client, so IsFlying() stayed false and no clip never switched on
		if (UFGCharacterMovementComponent* Move = Player->GetFGMovementComponent())
		{
			Move->bCheatFlying = true;
			Move->SetMovementMode(MOVE_Flying);
			UPTRemoteCallObject::ApplyFlySpeeds(Move, Speed, Sprint);
		}
		SentFlySpeed = Speed;
		SentFlySprint = Sprint;
		SentCollision = -1; // collision is reset by the server when flying ends
		return; // the server answers with ClientCheatFly, the client then flies
	}
	Player->Server_CheatFly();
	ApplyFlySpeed();
}

void APTSubsystem::SetFly(bool bEnable)
{
	if (bEnable && BlockedByHost(EPTPerm::Fly)) return;
	Settings.bFlyEnabled = bEnable;
	Settings.Save();

	AFGCharacterPlayer* Player = GetPlayer();
	if (!Player) return;
	if (bEnable)
	{
		StartFlying();
	}
	else if (IsFlying())
	{
		if (IsJoinedClient())
		{
			if (UPTRemoteCallObject* Rco = GetServerRco()) Rco->Server_SetFly(false, 0.f, 0.f);
			SentCollision = -1;
		}
		else
		{
			Player->Server_CheatWalk();
		}
	}
}

void APTSubsystem::SetNoClip(bool bEnable)
{
	if (bEnable && BlockedByHost(EPTPerm::NoClip)) return;
	Settings.bNoClip = bEnable;
	Settings.Save();
	UpdateNoClip();
}

void APTSubsystem::UpdateNoClip()
{
	PTPerf::FScope PerfScope(PTPerf::NoClip);
	AFGCharacterPlayer* Player = GetPlayer();
	if (!Player) return;
	// no collision only while flying, otherwise we would fall through the ground
	const bool bWantCollision = !(Settings.bNoClip && IsFlying() && !IsPermDenied(EPTPerm::NoClip));
	if (IsJoinedClient())
	{
		// the server checks collision too: tell it once per change (both sides must agree)
		UPTRemoteCallObject* Rco = GetServerRco();
		if (!Rco) return;
		if (SentCollision != (bWantCollision ? 1 : 0))
		{
			SentCollision = bWantCollision ? 1 : 0;
			Rco->Server_SetCollision(bWantCollision);
			UE_LOG(LogPioneerToolkit, Display, TEXT("Multiplayer: asked the server for no clip %s (flying %d)"), bWantCollision ? TEXT("off") : TEXT("on"), IsFlying() ? 1 : 0);
		}
	}
	if (Player->GetActorEnableCollision() != bWantCollision)
	{
		Player->SetActorEnableCollision(bWantCollision);
	}
}

const FPTFlyPreset* APTSubsystem::GetActiveFlyPreset() const
{
	return Settings.FlyPresets.IsValidIndex(Settings.ActiveFlyPreset) ? &Settings.FlyPresets[Settings.ActiveFlyPreset] : nullptr;
}

void APTSubsystem::SetFlyPresetSpeed(int32 Index, float Speed)
{
	if (!Settings.FlyPresets.IsValidIndex(Index)) return;
	Settings.FlyPresets[Index].Speed = FMath::Clamp(Speed, FPTFlyPreset::MinSpeed, FPTFlyPreset::MaxSpeed);
	Settings.Save();
	if (Index == Settings.ActiveFlyPreset) ApplyFlySpeed();
}

void APTSubsystem::ResetFlyPresetSpeeds()
{
	FPTSettings Defaults;
	Defaults.SetDefaults();
	for (int32 i = 0; i < Settings.FlyPresets.Num(); ++i)
	{
		// same preset by its key ("s", "m", ...); presets added in the config file keep their speed
		for (const FPTFlyPreset& D : Defaults.FlyPresets)
		{
			if (D.Key == Settings.FlyPresets[i].Key) Settings.FlyPresets[i].Speed = D.Speed;
		}
	}
	Settings.Save();
	ApplyFlySpeed();
}

void APTSubsystem::SetFlyPresetIndex(int32 Index)
{
	if (!Settings.FlyPresets.IsValidIndex(Index)) return;
	Settings.ActiveFlyPreset = Index;
	Settings.Save();
	ApplyFlySpeed();
}

void APTSubsystem::ApplyFlySpeed()
{
	AFGCharacterPlayer* Player = GetPlayer();
	const FPTFlyPreset* Preset = GetActiveFlyPreset();
	if (!Player || !Preset) return;
	UFGCharacterMovementComponent* Move = Player->GetFGMovementComponent();
	if (!Move) return;

	const float Speed = FMath::Max(1.f, Preset->Speed) * 100.f; // m/s -> cm/s
	const float Sprint = Speed * FMath::Max(1.f, Preset->SprintMultiplier);
	if (IsJoinedClient())
	{
		// the server moves the player too: it needs the same speeds, or it pulls the player back
		UPTRemoteCallObject* Rco = GetServerRco();
		if (!Rco) return;
		if (Speed != SentFlySpeed || Sprint != SentFlySprint)
		{
			SentFlySpeed = Speed;
			SentFlySprint = Sprint;
			Rco->Server_SetFlySpeed(Speed, Sprint);
		}
	}
	UPTRemoteCallObject::ApplyFlySpeeds(Move, Speed, Sprint);
}

bool APTSubsystem::IsGod() const
{
	APlayerController* PC = GetLocalPC();
	return PC ? FPTGameAccess::GetGodMode(PC->GetPlayerState<AFGPlayerState>()) : false;
}

void APTSubsystem::SetGod(bool bEnable)
{
	if (bEnable && BlockedByHost(EPTPerm::Invincible)) return;
	APlayerController* PC = GetLocalPC();
	Settings.bGod = bEnable;
	Settings.Save();
	if (IsJoinedClient())
	{
		if (UPTRemoteCallObject* Rco = GetServerRco()) Rco->Server_SetGod(bEnable);
		return;
	}
	if (AFGPlayerState* PS = PC ? PC->GetPlayerState<AFGPlayerState>() : nullptr)
	{
		PS->SetGodMode(bEnable);
	}
}

void APTSubsystem::HealPlayer()
{
	if (BlockedByHost(EPTPerm::Heal)) return;
	AFGCharacterPlayer* Player = GetPlayer();
	if (UFGHealthComponent* Health = Player ? Player->GetHealthComponent() : nullptr)
	{
		Health->Heal(Health->GetMaxHealth());
	}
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

// ---------------------------------------------------------------- World

bool APTSubsystem::IsGamePausedPT() const
{
	return UGameplayStatics::IsGamePaused(this);
}

void APTSubsystem::SetGamePausedPT(bool bPause)
{
	UGameplayStatics::SetGamePaused(this, bPause);
}

void APTSubsystem::SetTimeOfDayPaused(bool bPause)
{
	if (ForwardGlobal(EPTGlobal::TimeOfDayPaused, bPause)) return;
	if (AFGTimeOfDaySubsystem* Time = AFGTimeOfDaySubsystem::Get(GetWorld()))
	{
		Time->SetTimeSpeedMultiplier(bPause ? 0.f : 1.f);
	}
	Settings.bTimeOfDayPaused = bPause;
	Settings.Save();
	PushServerState();
}

float APTSubsystem::GetTimeOfDayHours() const
{
	const AFGTimeOfDaySubsystem* Time = AFGTimeOfDaySubsystem::Get(GetWorld());
	return Time ? Time->GetTimeOfDayHours() : 12.f;
}

// ---------------------------------------------------------------- playtime popup (time bar, click on Session)

int32 APTSubsystem::GetSavePlaySeconds() const
{
	// playtime at load + real time since: steady every second. The game's own counter runs in game time and is
	// corrected for Game speed in whole seconds (Tick), so it would jump back and forth while Game speed is on.
	return FMath::Max(0, PlayAtLoad) + GetSessionPlaySeconds();
}

int32 APTSubsystem::GetSessionPlaySeconds() const
{
	return FMath::FloorToInt(RealPlaySinceLoad);
}

int32 PT_ReadSteamPlayMinutes(); // PTSteamPlaytime.cpp

int32 APTSubsystem::GetSteamPlaySeconds() const
{
	if (SteamPlayMinutes == -2) SteamPlayMinutes = PT_ReadSteamPlayMinutes(); // once, when the popup opens first
	if (SteamPlayMinutes < 0) return -1;
	// Steam adds this run when the game quits: until then it is added here (real time since the game started)
	return SteamPlayMinutes * 60 + FMath::FloorToInt(FPlatformTime::Seconds() - GStartTime);
}

float APTSubsystem::GetSecondsSinceSave() const
{
	return GPTLastSaveTime > 0.0 ? (float)(FPlatformTime::Seconds() - GPTLastSaveTime) : -1.f;
}

float APTSubsystem::GetSecondsToAutosave() const
{
	return FPTGameAccess::GetSecondsToAutosave(GetWorld());
}

APTSubsystem::FSaveStats APTSubsystem::GetSaveStats() const
{
	FSaveStats Stats;
	UWorld* World = GetWorld();
	if (!World) return Stats;
	if (const AFGGamePhaseManager* Phases = AFGGamePhaseManager::Get(World))
	{
		if (const UFGGamePhase* Phase = Phases->GetCurrentGamePhase()) Stats.Phase = Phase->mDisplayName;
	}
	if (const AFGSchematicManager* Schematics = AFGSchematicManager::Get(World))
	{
		TArray<TSubclassOf<UFGSchematic>> Milestones;
		Schematics->GetPurchasedSchematicsOfTypes({ ESchematicType::EST_Milestone }, Milestones);
		Stats.Milestones = Milestones.Num();
	}
	if (const AFGBuildableSubsystem* Buildables = AFGBuildableSubsystem::Get(World))
	{
		Stats.Buildings = Buildables->GetAllBuildablesRef().Num();
	}
	// foundations, walls, beams ... are no actors: counted from the lightweight lists (removed ones are left empty there)
	if (const AFGLightweightBuildableSubsystem* Light = AFGLightweightBuildableSubsystem::Get(World))
	{
		for (const auto& Pair : Light->GetAllLightweightBuildableInstances())
		{
			for (const FRuntimeBuildableInstanceData& Instance : Pair.Value)
			{
				if (Instance.BuiltWithRecipe) ++Stats.Buildings;
			}
		}
	}
	return Stats;
}

bool APTSubsystem::HandleTimeBarClick(const FVector2D& ScreenPos)
{
	return Hud.IsValid() && Hud->HandleClickAt(ScreenPos);
}

void APTSubsystem::SetTimeOfDayHours(float Hours)
{
	if (ForwardGlobal(EPTGlobal::TimeOfDayHours, Hours)) return;
	if (AFGTimeOfDaySubsystem* Time = AFGTimeOfDaySubsystem::Get(GetWorld()))
	{
		Time->SetDaySeconds(FMath::Clamp(Hours, 0.f, 23.99f) * 3600.f);
		Time->ForceReplicateTimeToClients();
	}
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

// ---------------------------------------------------------------- Chat commands (!fly, !fly <speed>, !flyspeeds)

int32 APTSubsystem::FindFlyPreset(const FString& Name) const
{
	for (int32 i = 0; i < Settings.FlyPresets.Num(); ++i)
	{
		const FPTFlyPreset& P = Settings.FlyPresets[i];
		if (P.Key.Equals(Name, ESearchCase::IgnoreCase) || P.Label.Equals(Name, ESearchCase::IgnoreCase)) return i;
	}
	return INDEX_NONE;
}

void APTSubsystem::ChatReply(const FString& Text)
{
	if (AFGChatManager* Chat = AFGChatManager::Get(GetWorld()))
	{
		FChatMessageStruct Msg;
		Msg.MessageText = FText::FromString(Text);
		Msg.MessageType = EFGChatMessageType::CMT_SystemMessage;
		// right after the command, so the chat window sorts it in correctly
		Msg.ServerTimeStamp = CurrentCommandTimestamp + 0.001f;
		Msg.bIsLocalPlayerMessage = false;
		Chat->AddChatMessageToReceived(Msg);
	}
}

void APTSubsystem::ProcessChat()
{
	PTPerf::FScope PerfScope(PTPerf::ChatProcess);
	AFGChatManager* Chat = AFGChatManager::Get(GetWorld());
	if (!Chat) return;

	TArray<FChatMessageStruct> Messages;
	Chat->GetReceivedChatMessages(Messages);

	float Newest = LastChatTimestamp;
	for (const FChatMessageStruct& Msg : Messages)
	{
		Newest = FMath::Max(Newest, Msg.ServerTimeStamp);
	}

	if (LastChatTimestamp < 0.f)
	{
		// first look: do not replay old messages from the history
		LastChatTimestamp = FMath::Max(0.f, Newest);
		return;
	}

	// the same message can show up twice in the history (local copy + broadcast), handle each one once
	TSet<FString> Handled;
	for (const FChatMessageStruct& Msg : Messages)
	{
		if (Msg.ServerTimeStamp > LastChatTimestamp && Msg.bIsLocalPlayerMessage)
		{
			const FString Text = Msg.MessageText.ToString().TrimStartAndEnd();
			const FString& Id = Text; // one command per text and frame
			if (Handled.Contains(Id)) continue;
			Handled.Add(Id);
			// the copy may also arrive a few frames later
			const double Now = FPlatformTime::Seconds();
			if (Text == LastChatCommand && Now - LastChatCommandTime < 1.0) continue;
			LastChatCommand = Text;
			LastChatCommandTime = Now;
			CurrentCommandTimestamp = Msg.ServerTimeStamp;
			HandleChatCommand(Text);
		}
	}
	LastChatTimestamp = FMath::Max(Newest, CurrentCommandTimestamp + 0.001f);
}

void APTSubsystem::HandleChatCommand(const FString& Message)
{
	if (HandleToolkitChatCommand(Message)) return;
	if (!Message.StartsWith(TEXT("!fly"), ESearchCase::IgnoreCase)) return;

	TArray<FString> Parts;
	Message.ParseIntoArrayWS(Parts);
	if (Parts.Num() == 0) return;
	const FString Cmd = Parts[0].ToLower();

	if (Cmd == TEXT("!flyspeed") || Cmd == TEXT("!flyspeeds"))
	{
		FString List;
		for (const FPTFlyPreset& P : Settings.FlyPresets)
		{
			List += FString::Printf(TEXT("%s%s (%s, %.0f m/s)"), List.IsEmpty() ? TEXT("") : TEXT(", "), *P.Key, *P.Label, P.Speed);
		}
		const FPTFlyPreset* Active = GetActiveFlyPreset();
		ChatReply(FString::Printf(TEXT("Fly speed: %s. Available: %s"), Active ? *Active->Label : TEXT("-"), *List));
		return;
	}

	if (Cmd != TEXT("!fly")) return;

	if (Parts.Num() == 1)
	{
		SetFly(!Settings.bFlyEnabled);
		ChatReply(Settings.bFlyEnabled ? TEXT("Fly enabled") : TEXT("Fly disabled"));
		return;
	}

	const FString Arg = Parts[1].ToLower();
	if (Arg == TEXT("on") || Arg == TEXT("off"))
	{
		SetFly(Arg == TEXT("on"));
		ChatReply(Settings.bFlyEnabled ? TEXT("Fly enabled") : TEXT("Fly disabled"));
		return;
	}

	const int32 Index = FindFlyPreset(Parts[1]);
	if (Index == INDEX_NONE)
	{
		ChatReply(FString::Printf(TEXT("Unknown fly speed '%s'. Use !flyspeeds"), *Parts[1]));
		return;
	}
	const FPTFlyPreset* Old = GetActiveFlyPreset();
	const FString OldLabel = Old ? Old->Label : FString(TEXT("-"));
	SetFlyPresetIndex(Index);
	ChatReply(FString::Printf(TEXT("Changed fly speed from %s to %s"), *OldLabel, *Settings.FlyPresets[Index].Label));
}

// ---------------------------------------------------------------- Research

static bool PT_IsHardDriveResearch(const UClass* Class)
{
	return Class && Class->GetName().Contains(TEXT("Research_HardDrive"));
}

void APTSubsystem::ApplyResearchTimes()
{
	AFGSchematicManager* Manager = AFGSchematicManager::Get(GetWorld());
	if (!Manager) return;

	TArray<TSubclassOf<UFGSchematic>> All;
	Manager->GetAllSchematics(All);
	if (All.Num() == 0) return;

	for (const TSubclassOf<UFGSchematic>& Class : All)
	{
		UFGSchematic* CDO = Class ? Class->GetDefaultObject<UFGSchematic>() : nullptr;
		if (!CDO) continue;

		float* Original = OriginalResearchTimes.Find(Class.Get());
		if (!Original)
		{
			Original = &OriginalResearchTimes.Add(Class.Get(), FPTGameAccess::GetTimeToComplete(CDO));
		}

		float Time = GetNoResearchTime() ? 0.f : *Original;
		if (PT_IsHardDriveResearch(Class.Get()))
		{
			// hard drives always use the slider (min 3 s, the alternate choice needs a moment)
			HardDriveDefaultTime = *Original;
			const float Raw = GetRawHardDriveTime();
			Time = Raw >= 0.f ? FMath::Max(3.f, Raw) : *Original;
		}

		FPTGameAccess::SetTimeToComplete(CDO, Time);
	}
	bResearchTimesApplied = true;
}

void APTSubsystem::SetNoResearchTime(bool bEnable)
{
	if (ForwardGlobal(EPTGlobal::NoResearchTime, bEnable)) return;
	Settings.bNoResearchTime = bEnable;
	Settings.Save();
	ApplyResearchTimes();
	PushServerState();
}

float APTSubsystem::GetHardDriveTime() const
{
	const float Raw = GetRawHardDriveTime();
	return Raw >= 0.f ? Raw : HardDriveDefaultTime;
}

void APTSubsystem::SetHardDriveTime(float Seconds)
{
	if (ForwardGlobal(EPTGlobal::HardDriveTime, Seconds)) return;
	Settings.HardDriveTime = FMath::RoundToFloat(FMath::Max(3.f, Seconds));
	Settings.Save();
	ApplyResearchTimes();
	PushServerState();
}

FText APTSubsystem::CompleteCurrentMilestone()
{
	AFGSchematicManager* Manager = AFGSchematicManager::Get(GetWorld());
	AFGCharacterPlayer* Player = GetActingPlayer();
	if (!Manager || !Player) return NSLOCTEXT("PioneerToolkit", "T_Not_available", "Not available");

	const TSubclassOf<UFGSchematic> Active = Manager->GetActiveSchematic();
	if (!Active) return NSLOCTEXT("PioneerToolkit", "T_No_milestone_selected_in_the_HUB", "No milestone selected in the HUB");
	if (Manager->IsSchematicPurchased(Active)) return NSLOCTEXT("PioneerToolkit", "T_Milestone_already_completed", "Milestone already completed");

	const FText Done = FText::Format(NSLOCTEXT("PioneerToolkit", "T_Completed_N", "Completed: {0}"), UFGSchematic::GetSchematicDisplayName(Active));
	if (IsJoinedClient()) return SendAction(EPTAction::CompleteMilestone, nullptr, 0, Done);
	Manager->GiveAccessToSchematic(Active, Player);
	return Done;
}

FText APTSubsystem::UnlockSchematicsOfTypes(const TArray<uint8>& Types, const FText& What)
{
	AFGSchematicManager* Manager = AFGSchematicManager::Get(GetWorld());
	AFGCharacterPlayer* Player = GetActingPlayer();
	if (!Manager || !Player) return NSLOCTEXT("PioneerToolkit", "T_Not_available", "Not available");

	TArray<TSubclassOf<UFGSchematic>> ToGive;
	for (const uint8 Type : Types)
	{
		TArray<TSubclassOf<UFGSchematic>> OfType;
		Manager->GetAllSchematicsOfType((ESchematicType)Type, OfType);
		for (const TSubclassOf<UFGSchematic>& Class : OfType)
		{
			if (Class && !Manager->IsSchematicPurchased(Class)) ToGive.AddUnique(Class);
		}
	}
	if (ToGive.Num() > 0) Manager->GiveAccessToSchematics(ToGive, Player);
	return FText::Format(NSLOCTEXT("PioneerToolkit", "T_N_N_unlocked", "{0}: {1} unlocked"), What, FText::AsNumber(ToGive.Num()));
}

FText APTSubsystem::UnlockAllMilestones()
{
	if (IsJoinedClient())
	{
		const int32 N = CountLockedOfTypes({ (uint8)ESchematicType::EST_Tutorial, (uint8)ESchematicType::EST_Milestone });
		return SendAction(EPTAction::AllMilestones, nullptr, 0, FText::Format(NSLOCTEXT("PioneerToolkit", "T_N_N_unlocked", "{0}: {1} unlocked"), NSLOCTEXT("PioneerToolkit", "T_Milestones", "Milestones"), FText::AsNumber(N)));
	}
	// tiers 3+ stay locked in the HUB until the Space Elevator reaches their phase: unlock the phases too
	if (AFGGamePhaseManager* Phases = AFGGamePhaseManager::Get(GetWorld())) Phases->UnlockAllGamePhases();
	return UnlockSchematicsOfTypes({ (uint8)ESchematicType::EST_Tutorial, (uint8)ESchematicType::EST_Milestone }, NSLOCTEXT("PioneerToolkit", "T_Milestones", "Milestones"));
}

FText APTSubsystem::UnlockBlueprintDesigners()
{
	if (IsJoinedClient()) return SendAction(EPTAction::BlueprintDesigners, nullptr, 0, FText::FromString(TEXT("Blueprint Designer unlocked")));
	// only the Blueprint Designer recipes (Mk.1 - Mk.3) and the blueprint feature, not the milestones they are in
	AFGRecipeManager* Recipes = AFGRecipeManager::Get(GetWorld());
	if (!Recipes) return NSLOCTEXT("PioneerToolkit", "T_Recipe_manager_not_available", "Recipe manager not available");
	if (AFGUnlockSubsystem* Unlocks = AFGUnlockSubsystem::Get(GetWorld())) Unlocks->UnlockBlueprints();

	TSet<UClass*> Done;
	for (const FPTSchematicEntry& Entry : GetSchematicList())
	{
		for (UFGUnlock* Unlock : UFGSchematic::GetUnlocks(Entry.Class))
		{
			const UFGUnlockRecipe* RecipeUnlock = Cast<UFGUnlockRecipe>(Unlock);
			if (!RecipeUnlock) continue;
			for (const TSubclassOf<UFGRecipe>& Recipe : RecipeUnlock->GetRecipesToUnlock())
			{
				if (!Recipe || Done.Contains(Recipe.Get())) continue;
				for (const FItemAmount& Product : UFGRecipe::GetProducts(Recipe))
				{
					const TSubclassOf<UFGBuildingDescriptor> Building(Product.ItemClass.Get());
					if (!Building || !Product.ItemClass->IsChildOf(UFGBuildingDescriptor::StaticClass())) continue;
					const TSubclassOf<AFGBuildable> Buildable = UFGBuildingDescriptor::GetBuildableClass(Building);
					if (Buildable && Buildable->IsChildOf(AFGBuildableBlueprintDesigner::StaticClass()))
					{
						Recipes->AddAvailableRecipe(Recipe);
						Done.Add(Recipe.Get());
					}
				}
			}
		}
	}
	UE_LOG(LogPioneerToolkit, Display, TEXT("Blueprint Designer: %d recipes unlocked"), Done.Num());
	return FText::FromString(Done.Num() > 0 ? FString::Printf(TEXT("Blueprint Designer unlocked (%d)"), Done.Num()) : TEXT("No Blueprint Designer recipe found"));
}

FText APTSubsystem::UnlockAllResearch()
{
	if (IsJoinedClient())
	{
		const int32 N = CountLockedOfTypes({ (uint8)ESchematicType::EST_MAM });
		return SendAction(EPTAction::AllResearch, nullptr, 0, FText::Format(NSLOCTEXT("PioneerToolkit", "T_N_N_unlocked", "{0}: {1} unlocked"), NSLOCTEXT("PioneerToolkit", "T_MAM_research", "MAM research"), FText::AsNumber(N)));
	}
	if (AFGResearchManager* Research = AFGResearchManager::Get(GetWorld())) Research->UnlockAllResearchTrees();
	return UnlockSchematicsOfTypes({ (uint8)ESchematicType::EST_MAM }, NSLOCTEXT("PioneerToolkit", "T_MAM_research", "MAM research"));
}

FText APTSubsystem::UnlockAllAwesomeShop()
{
	if (IsJoinedClient())
	{
		const int32 N = CountLockedOfTypes({ (uint8)ESchematicType::EST_ResourceSink });
		return SendAction(EPTAction::AllAwesomeShop, nullptr, 0, FText::Format(NSLOCTEXT("PioneerToolkit", "T_N_N_unlocked", "{0}: {1} unlocked"), NSLOCTEXT("PioneerToolkit", "T_AWESOME_Shop_items", "AWESOME Shop items"), FText::AsNumber(N)));
	}
	return UnlockSchematicsOfTypes({ (uint8)ESchematicType::EST_ResourceSink }, NSLOCTEXT("PioneerToolkit", "T_AWESOME_Shop_items", "AWESOME Shop items"));
}

FText APTSubsystem::RevealMap()
{
	AFGMapManager* Map = AFGMapManager::Get(GetWorld());
	if (!Map) return NSLOCTEXT("PioneerToolkit", "T_Map_not_available", "Map not available");
	Map->ReplaceFogOfWarData(0xFF); // 0xFF = fully revealed
	return NSLOCTEXT("PioneerToolkit", "T_Map_revealed", "Map revealed");
}

FText APTSubsystem::UnlockAllAlternates()
{
	if (IsJoinedClient())
	{
		const int32 N = CountLockedOfTypes({ (uint8)ESchematicType::EST_Alternate });
		return SendAction(EPTAction::AllAlternates, nullptr, 0, FText::Format(NSLOCTEXT("PioneerToolkit", "T_N_N_unlocked", "{0}: {1} unlocked"), NSLOCTEXT("PioneerToolkit", "T_Alternate_recipes", "Alternate recipes"), FText::AsNumber(N)));
	}
	return UnlockSchematicsOfTypes({ (uint8)ESchematicType::EST_Alternate }, NSLOCTEXT("PioneerToolkit", "T_Alternate_recipes", "Alternate recipes"));
}

// ---------------------------------------------------------------- Items

static bool PT_IsGivableItem(UClass* Class)
{
	if (!Class || !Class->IsChildOf(UFGItemDescriptor::StaticClass())) return false;
	if (Class->IsChildOf(UPTUpgradeToolDescriptor::StaticClass())) return false; // added by GetItemList when "Mass upgrade tool" is on
	if (Class->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists)) return false;
	const FString ClassName = Class->GetName();
	if (ClassName.StartsWith(TEXT("SKEL_")) || ClassName.StartsWith(TEXT("REINST_")) || ClassName.StartsWith(TEXT("TRASHCLASS"))) return false;
	if (Class->IsChildOf(UFGBuildDescriptor::StaticClass())
		|| Class->IsChildOf(UFGFactoryCustomizationDescriptor::StaticClass())
		|| Class->IsChildOf(UFGResourceSinkCreditDescriptor::StaticClass())
		|| Class->IsChildOf(UFGAnyUndefinedDescriptor::StaticClass())
		|| Class->IsChildOf(UFGNoneDescriptor::StaticClass())
		|| Class->IsChildOf(UFGOverflowDescriptor::StaticClass())
		|| Class->IsChildOf(UFGWildCardDescriptor::StaticClass())
		|| Class->IsChildOf(UFGVisualizationModeDescriptor::StaticClass())
		|| Class->IsChildOf(UFGCreatureDescriptor::StaticClass()))
	{
		return false;
	}
	const TSubclassOf<UFGItemDescriptor> Item(Class);
	if (UFGItemDescriptor::GetForm(Item) != EResourceForm::RF_SOLID) return false;
	if (UFGItemDescriptor::GetStackSize(Item) <= 0) return false;
	return true;
}

void APTSubsystem::CollectGivableItemPaths(TArray<FString>& OutPaths)
{
	for (TObjectIterator<UClass> It; It; ++It) if (PT_IsGivableItem(*It)) OutPaths.Add(It->GetPathName());
}

void APTSubsystem::ReceiveItemPaths(const TArray<FString>& Paths, bool bLast)
{
	int32 Loaded = 0;
	for (const FString& Path : Paths)
	{
		if (Path.IsEmpty() || FindObject<UClass>(nullptr, *Path)) continue;
		if (UClass* Class = LoadObject<UClass>(nullptr, *Path)) { ItemClasses.Add(Class); ++Loaded; }
	}
	if (Loaded > 0 || bLast) ItemList.Reset(); // built again with them
	UE_LOG(LogPioneerToolkit, Display, TEXT("Multiplayer: item list from the host: %d paths, %d loaded here"), Paths.Num(), Loaded);
}

const TArray<FPTItemEntry>& APTSubsystem::GetItemList()
{
	if (!bItemPathsRequested && IsJoinedClient())
	{
		// the host has every item loaded; here only what was seen so far: ask for its list once
		if (UPTRemoteCallObject* Rco = GetServerRco()) { Rco->Server_RequestItemList(); bItemPathsRequested = true; }
	}
	if (ItemList.Num() > 0) return ItemList;

	ItemIcons.Reset(); // only the list keeps these alive: filled again below
	TSet<FString> SeenNames;
	for (TObjectIterator<UClass> It; It; ++It)
	{
		UClass* Class = *It;
		if (!PT_IsGivableItem(Class)) continue;

		const TSubclassOf<UFGItemDescriptor> Item(Class);
		const FText Name = UFGItemDescriptor::GetItemName(Item);
		UTexture2D* Icon = UFGItemDescriptor::GetSmallIcon(Item);
		if (Name.IsEmpty() || !Icon) continue;

		const FString NameString = Name.ToString();
		if (SeenNames.Contains(NameString)) continue;
		SeenNames.Add(NameString);

		FPTItemEntry Entry;
		Entry.Class = Item;
		Entry.Name = Name;
		Entry.SearchName = NameString.ToLower();
		Entry.ClassName = Class->GetName();
		Entry.Icon = Icon;
		ItemList.Add(Entry);
		ItemIcons.Add(Icon);
		ItemClasses.AddUnique(Class); // also holds classes loaded for the host's list and the research browser
	}
	if (Settings.bMassUpgradeTool)
	{
		const TSubclassOf<UFGItemDescriptor> Tool = UPTUpgradeToolDescriptor::StaticClass();
		FPTItemEntry Entry;
		Entry.Class = Tool;
		Entry.Name = UFGItemDescriptor::GetItemName(Tool);
		Entry.SearchName = Entry.Name.ToString().ToLower();
		Entry.ClassName = UPTUpgradeToolDescriptor::StaticClass()->GetName();
		Entry.Icon = UFGItemDescriptor::GetSmallIcon(Tool);
		if (Entry.Icon) ItemList.Add(Entry);
	}
	ItemList.Sort([](const FPTItemEntry& A, const FPTItemEntry& B) { return A.SearchName < B.SearchName; });
	return ItemList;
}

FText APTSubsystem::GiveItem(TSubclassOf<UFGItemDescriptor> ItemClass, int32 Amount)
{
	if (IsJoinedClient())
	{
		if (!ItemClass || Amount <= 0) return NSLOCTEXT("PioneerToolkit", "T_Not_available", "Not available");
		return SendAction(EPTAction::GiveItem, ItemClass, Amount, FText::Format(NSLOCTEXT("PioneerToolkit", "T_Nx_N_added", "{0}x {1} added"), FText::AsNumber(Amount), UFGItemDescriptor::GetItemName(ItemClass)));
	}
	AFGCharacterPlayer* Player = GetActingPlayer();
	UFGInventoryComponent* Inventory = Player ? Player->GetInventory() : nullptr;
	if (!Inventory || !ItemClass || Amount <= 0) return NSLOCTEXT("PioneerToolkit", "T_Not_available", "Not available");

	const int32 Added = Inventory->AddStack(FInventoryStack(Amount, ItemClass), true);
	const FText Name = UFGItemDescriptor::GetItemName(ItemClass);
	if (Added < Amount)
	{
		return FText::Format(NSLOCTEXT("PioneerToolkit", "T_Nx_N_added_inventory_full_N_did_not_fit", "{0}x {1} added (inventory full, {2} did not fit)"),
			FText::AsNumber(Added), Name, FText::AsNumber(Amount - Added));
	}
	return FText::Format(NSLOCTEXT("PioneerToolkit", "T_Nx_N_added", "{0}x {1} added"), FText::AsNumber(Added), Name);
}


FText APTSubsystem::AddInventorySlots(int32 Amount)
{
	if (IsJoinedClient())
	{
		if (Amount <= 0) return NSLOCTEXT("PioneerToolkit", "T_Not_available", "Not available");
		return SendAction(EPTAction::AddInventorySlots, nullptr, Amount, FText::Format(NSLOCTEXT("PioneerToolkit", "T_N_inventory_slots", "+{0} inventory slots"), FText::AsNumber(Amount)));
	}
	AFGUnlockSubsystem* Unlocks = AFGUnlockSubsystem::Get(GetWorld());
	if (!Unlocks || Amount <= 0) return NSLOCTEXT("PioneerToolkit", "T_Not_available", "Not available");
	Unlocks->UnlockInventorySlots(Amount);
	return FText::Format(NSLOCTEXT("PioneerToolkit", "T_N_inventory_slots", "+{0} inventory slots"), FText::AsNumber(Amount));
}

int32 APTSubsystem::GetInventorySlotCount() const
{
	const AFGCharacterPlayer* Player = GetPlayer();
	const UFGInventoryComponent* Inventory = Player ? Player->GetInventory() : nullptr;
	return Inventory ? Inventory->GetSizeLinear() : 0;
}

// ---------------------------------------------------------------- Fog

void APTSubsystem::SetNoFog(bool bEnable)
{
	Settings.bNoFog = bEnable;
	Settings.Save();
	ApplyFog();
}

void APTSubsystem::ApplyFog()
{
	PTPerf::FScope PerfScope(PTPerf::Fog);
	// same as the console command "r.Fog 0": the renderer skips all fog, whatever the weather does
	IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Fog"));
	if (!CVar)
	{
		UE_LOG(LogPioneerToolkit, Warning, TEXT("No fog: console variable r.Fog not found"));
		return;
	}
	// on: r.Fog 0, off: r.Fog 1
	CVar->Set(Settings.bNoFog ? 0 : 1, ECVF_SetByCode);
}

// ---------------------------------------------------------------- Key bindings

FKey APTSubsystem::GetBinding(int32 Index) const
{
	switch (Index)
	{
	case 0: return Settings.MenuKey;
	case 1: return Settings.NodeUpgradeKey;
	case 2: return Settings.ChatKey;
	case 3: return Settings.GameSpeedKey;
	case 4: return Settings.StopwatchKey;
	case 5: return Settings.HealKey;
	case 6: return Settings.FlyKey;
	case 7: return Settings.HideHudKey;
	default: return Settings.AdminPanelKey;
	}
}

FText APTSubsystem::GetBindingName(int32 Index)
{
	switch (Index)
	{
	case 0: return NSLOCTEXT("PioneerToolkit", "BindMenu", "Open menu");
	case 1: return NSLOCTEXT("PioneerToolkit", "BindNode", "Node Upgrade");
	case 2: return NSLOCTEXT("PioneerToolkit", "BindChat", "Open chat");
	case 3: return NSLOCTEXT("PioneerToolkit", "BindSpeed", "Game speed");
	case 4: return NSLOCTEXT("PioneerToolkit", "BindStopwatch", "Stopwatch");
	case 5: return NSLOCTEXT("PioneerToolkit", "BindHeal", "Heal me");
	case 6: return NSLOCTEXT("PioneerToolkit", "BindFly", "Fly on / off");
	case 7: return NSLOCTEXT("PioneerToolkit", "BindHideHud", "Hide HUD");
	default: return NSLOCTEXT("PioneerToolkit", "BindAdminPanel", "Player permissions");
	}
}

FText APTSubsystem::SetBinding(int32 Index, const FKey& Key)
{
	FKey* Keys[] = { &Settings.MenuKey, &Settings.NodeUpgradeKey, &Settings.ChatKey, &Settings.GameSpeedKey, &Settings.StopwatchKey, &Settings.HealKey, &Settings.FlyKey, &Settings.HideHudKey, &Settings.AdminPanelKey };
	constexpr int32 NumKeys = UE_ARRAY_COUNT(Keys);
	Index = FMath::Clamp(Index, 0, NumKeys - 1);
	if (Index >= 3 && (Key == EKeys::BackSpace || Key == EKeys::Delete))
	{
		*Keys[Index] = FKey(); // game speed, stopwatch, heal and fly keys may be empty
		Settings.Save();
		return FText::GetEmpty();
	}
	if (!Key.IsValid() || Key == EKeys::Escape) return FText::GetEmpty();
	// key already used: menu, Node Upgrade and chat (0..2) must always have a key, so it is refused with a note
	// (change that one first); any other action simply loses it
	for (int32 i = 0; i < NumKeys; ++i)
	{
		if (i != Index && i < 3 && *Keys[i] == Key)
		{
			return FText::Format(NSLOCTEXT("PioneerToolkit", "KeyTaken", "{0} is already used by \"{1}\". Give \"{1}\" another key first."),
				Key.GetDisplayName(), GetBindingName(i));
		}
	}
	for (int32 i = 0; i < NumKeys; ++i)
	{
		if (i != Index && *Keys[i] == Key) *Keys[i] = FKey();
	}
	*Keys[Index] = Key;
	Settings.Save();
	NodeHintTimer = 0.f; // "Press [key]" line with the new key
	return FText::GetEmpty();
}

void APTSubsystem::SetGameSpeedActive(bool bActive)
{
	if (IsGameSpeedActive() != bActive) PlayToggleSound(bActive);
	if (ForwardGlobal(EPTGlobal::GameSpeedActive, bActive)) return;
	bGameSpeedActive = bActive;
	ApplyGameSpeed();
	PushServerState();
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

void APTSubsystem::SetGameSpeed(float Speed)
{
	if (ForwardGlobal(EPTGlobal::GameSpeed, Speed)) return;
	Settings.GameSpeed = FMath::Clamp(FMath::RoundToFloat(Speed * 2.f) / 2.f, 1.f, 10.f); // steps of 0.5
	Settings.Save();
	ApplyGameSpeed();
	PushServerState();
}

void APTSubsystem::ApplyGameSpeed()
{
	PTPerf::FScope PerfScope(PTPerf::GameSpeed);
	UWorld* World = GetWorld();
	if (!World || IsJoinedClient()) return; // the server's game speed comes to the clients by itself
	const float Wanted = bGameSpeedActive ? Settings.GameSpeed : 1.f;
	if (!FMath::IsNearlyEqual(UGameplayStatics::GetGlobalTimeDilation(World), Wanted)) UGameplayStatics::SetGlobalTimeDilation(World, Wanted);
}

namespace
{
	struct FPTWeather { const TCHAR* Name; const TCHAR* Icon; const TCHAR* Class; };
	const FPTWeather PTWeathers[] =
	{
		{ TEXT("Game default"), TEXT("w_default"),    nullptr },
		{ TEXT("Clear"),        TEXT("w_clear"),      TEXT("BP_Weather_Clear") },
		{ TEXT("Overcast"),     TEXT("w_overcast"),   TEXT("BP_Weather_Overcast") },
		{ TEXT("Light rain"),   TEXT("w_rain_light"), TEXT("BP_Weather_Rain_Light") },
		{ TEXT("Heavy rain"),   TEXT("w_rain_heavy"), TEXT("BP_Weather_Rain_Heavy") },
		{ TEXT("Thunderstorm"), TEXT("w_thunder"),    TEXT("BP_Weather_Thunderstorm") },
		{ TEXT("Windy"),        TEXT("w_windy"),      TEXT("BP_Weather_Windy_Strong") },
		{ TEXT("Rainbow"),      TEXT("w_rainbow"),    TEXT("BP_Weather_Rainbow") },
		{ TEXT("Aurora"),       TEXT("w_aurora"),     TEXT("BP_Weather_Clear_aurora") },
	};

	AFGSkySphere* PT_FindSky(UWorld* World)
	{
		if (!World) return nullptr;
		for (TActorIterator<AFGSkySphere> It(World); It; ++It) return *It;
		return nullptr;
	}
}

int32 APTSubsystem::GetWeatherCount() { return UE_ARRAY_COUNT(PTWeathers); }
FString APTSubsystem::GetWeatherName(int32 Index) { return PTWeathers[FMath::Clamp(Index, 0, GetWeatherCount() - 1)].Name; }
FString APTSubsystem::GetWeatherIcon(int32 Index) { return PTWeathers[FMath::Clamp(Index, 0, GetWeatherCount() - 1)].Icon; }

void APTSubsystem::SetForcedWeather(int32 Index)
{
	Index = FMath::Clamp(Index, 0, GetWeatherCount() - 1);
	if (ForwardGlobal(EPTGlobal::Weather, (float)Index)) return;
	const int32 Old = Settings.ForcedWeather;
	Settings.ForcedWeather = Index;
	Settings.Save();
	ApplyWeatherChange(Old);
	PushServerState();
}

void APTSubsystem::ApplyWeatherChange(int32 OldIndex)
{
	if (GetForcedWeather() == 0)
	{
		// back to the game's own weather: let the current preset roll a new state
		if (OldIndex > 0)
		{
			if (AFGSkySphere* Sky = PT_FindSky(GetWorld())) Sky->SetWeatherPreset(Sky->mCurrentWeatherPreset);
		}
		return;
	}
	ApplyWeather(true);
}

void APTSubsystem::ApplyWeather(bool bForce)
{
	PTPerf::FScope PerfScope(PTPerf::Weather);
	const int32 Index = GetForcedWeather();
	if (Index <= 0 || Index >= GetWeatherCount()) return;

	if (WeatherClasses.Num() != GetWeatherCount())
	{
		WeatherClasses.SetNum(GetWeatherCount());
		for (int32 i = 1; i < GetWeatherCount(); ++i)
		{
			const FString Path = FString::Printf(TEXT("/Game/FactoryGame/World/Environment/Weather/%s.%s_C"), PTWeathers[i].Class, PTWeathers[i].Class);
			WeatherClasses[i] = StaticLoadClass(AFGWeatherReaction::StaticClass(), nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (!WeatherClasses[i]) UE_LOG(LogPioneerToolkit, Display, TEXT("Weather class not found: %s"), *Path);
		}
	}
	UClass* Wanted = WeatherClasses[Index];
	AFGSkySphere* Sky = PT_FindSky(GetWorld());
	if (!Wanted || !Sky) return;
	// the running weather object tells the truth (CurrentWeatherReactionClass is not updated by ForceSetWeather);
	// re-forcing the same weather restarts its fade-in, so only do it when the game switched to something else
	const UClass* Current = Sky->CurrentWeatherReaction ? Sky->CurrentWeatherReaction->GetClass() : Sky->CurrentWeatherReactionClass.Get();
	if (bForce ? Current != Wanted || !Sky->CurrentWeatherReaction : Current != Wanted)
	{
		// fast switch: the old weather fades out and the new one fades in within about a second
		// (TransitionTime is protected, set through reflection; only the forced switch is shortened)
		constexpr float FastTransition = 1.f;
		FFloatProperty* TransitionProp = FindFProperty<FFloatProperty>(AFGWeatherReaction::StaticClass(), TEXT("TransitionTime"));
		if (TransitionProp && Sky->CurrentWeatherReaction)
		{
			TransitionProp->SetPropertyValue_InContainer(Sky->CurrentWeatherReaction.Get(), FastTransition);
		}
		UObject* WantedDefaults = Wanted->GetDefaultObject();
		const float OriginalTransition = TransitionProp ? TransitionProp->GetPropertyValue_InContainer(WantedDefaults) : 0.f;
		if (TransitionProp) TransitionProp->SetPropertyValue_InContainer(WantedDefaults, FastTransition);

		Sky->ForceSetWeather(Wanted);

		if (TransitionProp) TransitionProp->SetPropertyValue_InContainer(WantedDefaults, OriginalTransition); // natural weather keeps its slow fade
	}
}

void APTSubsystem::SetShowResourcesOnMap(bool bShow)
{
	Settings.bShowResourcesOnMap = bShow;
	Settings.Save();
	ApplyResourceReveal();
}

void APTSubsystem::ApplyResourceReveal()
{
	PTPerf::FScope PerfScope(PTPerf::ResReveal);
	UWorld* World = GetWorld();
	if (!World) return;
	int32 Added = 0, Removed = 0, Shown = 0, Deposits = 0, Satellites = 0, Cores = 0, Nodes = 0;
	for (TActorIterator<AFGResourceNodeBase> It(World); It; ++It)
	{
		AFGResourceNodeBase* Node = *It;
		if (!IsValid(Node)) continue;
		// resource deposits (the small rock piles) are not shown, like with radar towers: hundreds of extra map icons
		// that the game builds every time the map opens
		const bool bDeposit = Node->IsA<AFGResourceDeposit>();
		if (bDeposit) ++Deposits;
		else if (Node->IsA<AFGResourceNodeFrackingSatellite>()) ++Satellites;
		else if (Node->IsA<AFGResourceNodeFrackingCore>()) ++Cores;
		else ++Nodes;
		const UClass* Resource = Node->GetResourceClass();
		bool bPurityOk = true;
		if (const AFGResourceNode* WithPurity = Cast<AFGResourceNode>(Node))
		{
			const int32 Purity = (int32)WithPurity->GetResourcePurity(); // RP_Inpure, RP_Normal, RP_Pure
			bPurityOk = Purity < 0 || Purity > 2 || Settings.bResPurity[Purity];
		}
		const bool bWanted = Settings.bShowResourcesOnMap && !bDeposit && Resource && bPurityOk && !Settings.HiddenResources.Contains(Resource->GetName());
		if (bWanted) ++Shown;
		const bool bRevealed = RevealedNodes.Contains(Node);
		if (bWanted && !bRevealed)
		{
			Node->ScanResourceNodeScan_Server(); // same reveal a radar tower does
			RevealedNodes.Add(Node);
			++Added;
		}
		else if (!bWanted && bRevealed)
		{
			Node->RemoveResourceNodeScan_Server();
			RevealedNodes.Remove(Node);
			++Removed;
		}
	}
	for (auto It = RevealedNodes.CreateIterator(); It; ++It)
	{
		if (!It->IsValid()) It.RemoveCurrent();
	}
	if (Added > 0 || Removed > 0)
	{
		UE_LOG(LogPioneerToolkit, Display, TEXT("Resources on map: %d shown (+%d -%d) | in the world: %d nodes, %d wells, %d well cores, %d deposits (never shown)"),
			Shown, Added, Removed, Nodes, Satellites, Cores, Deposits);
	}
}

TArray<FPTResourceType> APTSubsystem::GetResourceTypes()
{
	// best possible extraction at 100 %, normal purity, per minute; x2.5 overclock, x0.5 / x1 / x2 by purity
	constexpr float SolidBase = 240.f;     // Miner Mk.3
	constexpr float OilBase = 120.f;       // Oil Extractor (m³)
	constexpr float WellBase = 60.f;       // Resource Well Extractor (m³)
	constexpr float MaxClock = 2.5f;
	const float PurityMult[3] = { 0.5f, 1.f, 2.f };

	TMap<FString, FPTResourceType> Found;
	UWorld* World = GetWorld();
	if (World)
	{
		for (TActorIterator<AFGResourceNodeBase> It(World); It; ++It)
		{
			TSubclassOf<UFGResourceDescriptor> Resource = IsValid(*It) ? It->GetResourceClass() : nullptr;
			if (!Resource) continue;
			FPTResourceType& Type = Found.FindOrAdd(Resource->GetName());
			if (Type.Count == 0)
			{
				Type.ClassName = Resource->GetName();
				Type.Name = UFGItemDescriptor::GetItemName(Resource);
				Type.Icon = UFGItemDescriptor::GetSmallIcon(Resource);
				Type.bFluid = UFGItemDescriptor::GetForm(Resource) != EResourceForm::RF_SOLID;
				if (Type.Icon) ResourceIcons.AddUnique(Type.Icon); // keep alive for the filter window
			}
			++Type.Count;
			if (It->IsOccupied()) ++Type.Used;

			// geysers give power, not items: no rate
			if (Resource->IsChildOf(UFGResourceDescriptorGeyser::StaticClass())) continue;
			const AFGResourceNode* Node = Cast<AFGResourceNode>(*It);
			if (!Node) continue; // fracking cores: their satellites count
			const int32 Purity = FMath::Clamp((int32)Node->GetResourcePurity(), 0, 2);
			const float Base = It->IsA<AFGResourceNodeFrackingSatellite>() ? WellBase : (Type.bFluid ? OilBase : SolidBase);
			Type.MaxRate += Base * PurityMult[Purity] * MaxClock;
		}

		// what is mined right now (extractors standing on a node; water pumps on lakes have no node)
		for (TActorIterator<AFGBuildableResourceExtractor> It(World); It; ++It)
		{
			const AFGResourceNodeBase* Node = IsValid(*It) ? Cast<AFGResourceNodeBase>(It->GetExtractableResource().GetObject()) : nullptr;
			const UClass* Resource = Node ? Node->GetResourceClass().Get() : nullptr;
			if (FPTResourceType* Type = Resource ? Found.Find(Resource->GetName()) : nullptr)
			{
				Type->CurrentRate += It->GetExtractionPerMinute(); // already m³ for fluids
			}
		}
	}
	TArray<FPTResourceType> Result;
	Found.GenerateValueArray(Result);
	Result.Sort([](const FPTResourceType& A, const FPTResourceType& B) { return A.Name.ToString() < B.Name.ToString(); });
	return Result;
}

void APTSubsystem::SetResourceTypeShown(const FString& ClassName, bool bShown)
{
	if (bShown) Settings.HiddenResources.Remove(ClassName);
	else Settings.HiddenResources.AddUnique(ClassName);
	Settings.Save();
	ApplyResourceReveal();
}

void APTSubsystem::SetResourcePurityShown(int32 Purity, bool bShown)
{
	Settings.bResPurity[FMath::Clamp(Purity, 0, 2)] = bShown;
	Settings.Save();
	ApplyResourceReveal();
}

void APTSubsystem::SetAllResourceTypesShown(bool bShown)
{
	Settings.HiddenResources.Reset();
	if (!bShown)
	{
		for (const FPTResourceType& Type : GetResourceTypes()) Settings.HiddenResources.Add(Type.ClassName);
	}
	Settings.Save();
	ApplyResourceReveal();
}

bool APTSubsystem::HandleToolkitChatCommand(const FString& Message)
{
	TArray<FString> Parts;
	Message.ParseIntoArrayWS(Parts);
	if (Parts.Num() == 0) return false;
	const FString Cmd = Parts[0].ToLower();
	const FString Rest = Message.TrimStartAndEnd().Mid(Parts[0].Len()).TrimStartAndEnd();

	if (Cmd == TEXT("!menu"))
	{
		PendingOpenFrames = 3;
		return true;
	}
	if (Cmd == TEXT("!tp"))
	{
		if (Rest.IsEmpty())
		{
			FString Names;
			for (const FPTTeleport& T : Teleports) Names += (Names.IsEmpty() ? TEXT("") : TEXT(", ")) + T.Name;
			ChatReply(Names.IsEmpty() ? TEXT("No saved locations. Save some on the Teleport page.") : FString::Printf(TEXT("Locations: %s. Use !tp <name> or !tp back"), *Names));
			return true;
		}
		if (Rest.Equals(TEXT("back"), ESearchCase::IgnoreCase))
		{
			ChatReply(TeleportBack().ToString());
			return true;
		}
		// exact name first, then the first name that starts with / contains the text
		const FPTTeleport* Found = Teleports.FindByPredicate([&Rest](const FPTTeleport& T) { return T.Name.Equals(Rest, ESearchCase::IgnoreCase); });
		if (!Found) Found = Teleports.FindByPredicate([&Rest](const FPTTeleport& T) { return T.Name.StartsWith(Rest, ESearchCase::IgnoreCase); });
		if (!Found) Found = Teleports.FindByPredicate([&Rest](const FPTTeleport& T) { return T.Name.Contains(Rest, ESearchCase::IgnoreCase); });
		ChatReply(Found ? TeleportToLocation(Found->Id).ToString() : FString::Printf(TEXT("No saved location '%s'. Use !tp to list them"), *Rest));
		return true;
	}
	if (Cmd == TEXT("!speed"))
	{
		if (Rest.IsEmpty() || Rest.Equals(TEXT("off"), ESearchCase::IgnoreCase) || Rest == TEXT("1"))
		{
			SetGameSpeedActive(false);
			ChatReply(TEXT("Game speed 1x"));
			return true;
		}
		const float Speed = FCString::Atof(*Rest.Replace(TEXT("x"), TEXT("")));
		if (Speed < 1.f || Speed > 10.f)
		{
			ChatReply(TEXT("Use !speed <1-10> or !speed off"));
			return true;
		}
		SetGameSpeed(Speed);
		SetGameSpeedActive(true);
		ChatReply(FString::Printf(TEXT("Game speed %gx"), Speed)); // joined client: Settings follows the server a moment later
		return true;
	}
	if (Cmd == TEXT("!day") || Cmd == TEXT("!night") || Cmd == TEXT("!time"))
	{
		float Hours = Cmd == TEXT("!day") ? 12.f : 0.f;
		if (Cmd == TEXT("!time"))
		{
			if (Rest.IsEmpty()) { ChatReply(TEXT("Use !time <0-23> or !time <hh:mm>")); return true; }
			FString H, M;
			if (Rest.Split(TEXT(":"), &H, &M)) Hours = FCString::Atof(*H) + FCString::Atof(*M) / 60.f;
			else Hours = FCString::Atof(*Rest);
			Hours = FMath::Fmod(FMath::Max(0.f, Hours), 24.f);
		}
		SetTimeOfDayHours(Hours);
		const int32 Minutes = FMath::RoundToInt(Hours * 60.f);
		ChatReply(FString::Printf(TEXT("Time set to %02d:%02d"), (Minutes / 60) % 24, Minutes % 60));
		return true;
	}
	return false;
}

void APTSubsystem::ToggleStopwatch()
{
	const double Now = FPlatformTime::Seconds();
	if (bStopwatchRunning)
	{
		StopwatchElapsed = Now - StopwatchStartTime;
		StopwatchStopTime = Now;
		bStopwatchRunning = false;
	}
	else
	{
		StopwatchStartTime = Now; // every start begins at 0
		StopwatchElapsed = 0.0;
		bStopwatchRunning = true;
		bStopwatchUsed = true;
	}
	// stopwatch: two short high beeps on start, one longer low beep on stop
	if (bStopwatchRunning) PlayTones({ FVector2D(1320.f, 0.05f), FVector2D(0.f, 0.04f), FVector2D(1320.f, 0.05f) });
	else PlayTones({ FVector2D(784.f, 0.18f) });
}

void APTSubsystem::ResetStopwatch()
{
	bStopwatchRunning = false;
	bStopwatchUsed = false;
	StopwatchElapsed = 0.0;
	StopwatchStopTime = -1000.0;
}

double APTSubsystem::GetStopwatchSeconds() const
{
	return bStopwatchRunning ? FPlatformTime::Seconds() - StopwatchStartTime : StopwatchElapsed;
}

bool APTSubsystem::ShouldShowStopwatch() const
{
	if (bStopwatchRunning) return true;
	if (!bStopwatchUsed) return false;
	if (Settings.StopwatchShowSeconds >= 61.f) return true; // "always"
	return FPlatformTime::Seconds() - StopwatchStopTime < Settings.StopwatchShowSeconds;
}

FString APTSubsystem::GetLocalPlayerName() const
{
	const APlayerController* PC = GetLocalPC();
	return PC && PC->PlayerState ? PC->PlayerState->GetPlayerName() : FString();
}

void APTSubsystem::ToggleFavoriteItem(const FString& ClassName)
{
	if (ClassName.IsEmpty()) return;
	if (Settings.FavoriteItems.Remove(ClassName) == 0) Settings.FavoriteItems.Add(ClassName);
	++FavoritesRevision;
	Settings.Save();
	SyncListWidgets();
}

bool APTSubsystem::SetFavoriteItemOrder(const TArray<FString>& Order)
{
	// only favorites, each once; any not in Order stay at the end
	TArray<FString> Sorted;
	for (const FString& ClassName : Order)
	{
		if (Settings.FavoriteItems.Contains(ClassName)) Sorted.AddUnique(ClassName);
	}
	for (const FString& ClassName : Settings.FavoriteItems) Sorted.AddUnique(ClassName);
	if (Sorted == Settings.FavoriteItems) return false;
	Settings.FavoriteItems = MoveTemp(Sorted);
	++FavoritesRevision;
	Settings.Save();
	SyncListWidgets();
	return true;
}

void APTSubsystem::SyncListWidgets()
{
	if (FavBar.IsValid()) FavBar->SyncNow();
	if (TpBar.IsValid()) TpBar->SyncNow();
	if (Menu.IsValid()) Menu->SyncTeleportList(false); // stars and names in place; added / deleted rows next frame
}

bool APTSubsystem::NodeKeyPressed(APlayerController* PC)
{
	// own edge detection on the key state: works even when the game's input did not report "just pressed"
	const bool bDown = PC && PC->IsInputKeyDown(Settings.NodeUpgradeKey);
	const bool bPressed = bDown && !bNodeKeyWasDown;
	bNodeKeyWasDown = bDown;
	return bPressed || (PC && PC->WasInputKeyJustPressed(Settings.NodeUpgradeKey) && !bDown);
}

void APTSubsystem::TickNodeHint(float RealDelta)
{
	// "Press [Y] to upgrade this node" under the game's look-at prompt: only for nodes that can still go up
	NodeHintTimer -= RealDelta;
	if (NodeHintTimer > 0.f) return;
	NodeHintTimer = 0.1f;
	PTPerf::FScope PerfScope(PTPerf::NodeHint);
	FText Key;
	AFGCharacterPlayer* Player = GetPlayer();
	if (Settings.bNodeUpgradeEnabled && Settings.AllNodesPurity < 0 && Player && Settings.NodeUpgradeKey.IsValid() && !IsPermDenied(EPTPerm::NodeUpgrade))
	{
		const AFGResourceNode* Node = APTNodeUpgradeSubsystem::ResolveNode(Player->GetBestUsableActor());
		const APTNodeUpgradeSubsystem* NodeSub = APTNodeUpgradeSubsystem::Get(this);
		// a joined client has no node upgrade subsystem (server only, it holds the prices): show the line for every
		// node that can still go up, the window then asks the server for the price
		const bool bHasCost = IsJoinedClient() ? true : (NodeSub && NodeSub->HasCost(Node));
		if (Node && Node->GetResourcePurity() != RP_Pure && bHasCost) Key = Settings.NodeUpgradeKey.GetDisplayName();
	}
	UPTNodeHintRow::SetKey(Key);
}

void APTSubsystem::SetMassUpgradeTool(bool bEnable)
{
	if (bEnable && BlockedByHost(EPTPerm::MassUpgrade)) return; // admin panel: switching off always works
	Settings.bMassUpgradeTool = bEnable;
	Settings.Save();
	ItemList.Reset(); // the tool shows up in / leaves the item list
	if (bEnable) return;
	// off: take the tool away again (inventory and hands)
	if (AFGCharacterPlayer* Player = GetPlayer())
	{
		const TSubclassOf<UFGItemDescriptor> Tool = UPTUpgradeToolDescriptor::StaticClass();
		if (UFGInventoryComponent* Inv = Player->GetInventory())
		{
			const int32 Num = Inv->GetNumItems(Tool);
			if (Num > 0) Inv->Remove(Tool, Num);
		}
		if (UFGInventoryComponentEquipment* Arms = Player->GetEquipmentSlot(EEquipmentSlot::ES_ARMS))
		{
			const int32 Num = Arms->GetNumItems(Tool);
			if (Num > 0) Arms->Remove(Tool, Num);
		}
	}
}

FText APTSubsystem::GiveUpgradeTool()
{
	if (BlockedByHost(EPTPerm::MassUpgrade)) return NSLOCTEXT("PioneerToolkit", "PermDeniedTitle", "Turned off by the host");
	if (!Settings.bMassUpgradeTool) return NSLOCTEXT("PioneerToolkit", "T_Turn_on_the_mass_upgrade_tool_first", "Turn on the mass upgrade tool first");
	UPTUpgradeToolDescriptor::Setup(nullptr); // in case the game item was not loaded yet at start
	if (!UPTUpgradeToolDescriptor::IsUsable()) return NSLOCTEXT("PioneerToolkit", "T_No_game_hand_tool_found_to_use_see_the_log", "No game hand tool found to use, see the log");
	return GiveItem(UPTUpgradeToolDescriptor::StaticClass(), 1);
}

bool APTSubsystem::IsUpgradeToolInHands() const
{
	const AFGCharacterPlayer* Player = GetPlayer();
	// the hand tool is a borrowed game one: our item must be the active one AND its tool must really be in the hands
	// (with the build gun out, the item stays "active" in the hands slot)
	if (!Player || Player->GetActiveEquipmentItem(EEquipmentSlot::ES_ARMS).GetItemClass() != UPTUpgradeToolDescriptor::StaticClass()) return false;
	const AFGEquipment* Held = Player->GetEquipmentInSlot(EEquipmentSlot::ES_ARMS);
	const UClass* ToolClass = UFGEquipmentDescriptor::GetEquipmentClass(UPTUpgradeToolDescriptor::StaticClass());
	const AFGBuildGun* BuildGun = Player->GetBuildGun();
	if (BuildGun && BuildGun->IsEquipped()) return false; // building / dismantling: the click belongs to the build gun
	return Held && ToolClass && Held->GetClass() == ToolClass && Held->IsEquipped();
}

FText APTSubsystem::GetUpgradeToolHint() const
{
	if (!Settings.bMassUpgradeTool || !IsUpgradeToolInHands()) return FText::GetEmpty();
	if (FPlatformTime::Seconds() - UpgradeToolMessageTime < 2.5) return UpgradeToolMessage;
	if (const AFGBuildable* Target = Cast<AFGBuildable>(UpgradeToolTarget.Get()))
	{
		return FText::Format(NSLOCTEXT("PioneerToolkit", "T_Mass_upgrade_N_left_click", "Mass upgrade: {0}  -  left click"), PTMassUpgrade::PartName(Target));
	}
	return NSLOCTEXT("PioneerToolkit", "T_Mass_upgrade_aim_at_a_belt_lift_pipe_pump_or_pow", "Mass upgrade: aim at a belt, lift, pipe, pump or power pole and left click");
}

void APTSubsystem::SetUpgradeToolTarget(AActor* Target)
{
	// shown by a marker in the HUD (the game's outline does not draw belts and instanced parts)
	UpgradeToolTarget = Target;
}

void APTSubsystem::TickUpgradeTool()
{
	APlayerController* PC = GetLocalPC(); // joined client: the window sends the change to the server
	const bool bActive = Settings.bMassUpgradeTool && !bMenuOpen && !UPTMassUpgradeWindow::IsAnyOpen()
		&& PC && !PC->ShouldShowMouseCursor() && IsUpgradeToolInHands();
	if (!bActive)
	{
		SetUpgradeToolTarget(nullptr);
		return;
	}
	AFGCharacterPlayer* Player = GetPlayer();
	// outline what the crosshair is on (a few times per second)
	UpgradeToolTraceTimer -= FApp::GetDeltaTime();
	if (UpgradeToolTraceTimer <= 0.f)
	{
		UpgradeToolTraceTimer = 0.08f;
		SetUpgradeToolTarget(PTMassUpgrade::FindTarget(Player, &UpgradeToolHit));
	}
	if (!PC->WasInputKeyJustPressed(EKeys::LeftMouseButton)) return;
	AFGBuildable* Target = PTMassUpgrade::FindTarget(Player);
	if (!Target)
	{
		UE_LOG(LogPioneerToolkit, Display, TEXT("Mass upgrade tool: nothing found, hits %s"), *PTMassUpgrade::DescribeHits(Player));
		UpgradeToolMessage = NSLOCTEXT("PioneerToolkit", "T_Nothing_to_upgrade_here_aim_at_a_belt_lift_pipe_", "Nothing to upgrade here: aim at a belt, lift, pipe, pump or power pole");
		UpgradeToolMessageTime = FPlatformTime::Seconds();
		return;
	}
	SetUpgradeToolTarget(nullptr);
	if (BlockedByHost(EPTPerm::MassUpgrade)) return;
	UPTMassUpgradeWindow::Open(Cast<AFGPlayerController>(PC), Player, Target);
}

void APTSubsystem::SetNodeUpgradeEnabled(bool bEnable)
{
	if (ForwardGlobal(EPTGlobal::NodeUpgradeEnabled, bEnable ? 1.f : 0.f)) return;
	Settings.bNodeUpgradeEnabled = bEnable;
	Settings.Save();
	NodeHintTimer = 0.f; // show / hide the "Press Y" line
	if (!bEnable) UPTNodeUpgradeWindow::CloseAny();
	PushServerState();
}

void APTSubsystem::SetInfButtons(bool bEnable)
{
	if (ForwardGlobal(EPTGlobal::InfButtons, bEnable ? 1.f : 0.f)) return;
	Settings.bInfButtons = bEnable;
	Settings.Save();
	PushServerState();
}

void APTSubsystem::SetUnlockButtons(bool bEnable)
{
	if (ForwardGlobal(EPTGlobal::UnlockButtons, bEnable ? 1.f : 0.f)) return;
	Settings.bUnlockButtons = bEnable;
	Settings.Save();
	PushServerState();
}

// ---------------------------------------------------------------- All nodes impure / normal / pure

void APTSubsystem::SetAllNodesPurity(int32 Purity, bool bEnable)
{
	if (Purity < 0 || Purity > 2) return;
	if (ForwardGlobal(EPTGlobal::AllNodesPurity, (float)(Purity * 2 + (bEnable ? 1 : 0)))) return;
	// safeguard: a single setting, so switching one on switches the others off; switching off one that is
	// not on (e.g. a second click on a stale menu) changes nothing
	int32 New = Settings.AllNodesPurity;
	if (bEnable) New = Purity;
	else if (Settings.AllNodesPurity == Purity) New = -1;
	if (New == Settings.AllNodesPurity) return;
	Settings.AllNodesPurity = New;
	if (New >= 0) Settings.NodePurityChoice = New;
	Settings.Save();
	// Node Upgrade is paused while one is on (see APTNodeUpgradeSubsystem): close its window, update the hint
	UPTNodeUpgradeWindow::CloseAny();
	NodeHintTimer = 0.f;
	ApplyNodePurity();
}

void APTSubsystem::SetNodePurityChoice(int32 Purity)
{
	if (Purity < 0 || Purity > 2) return;
	if (Settings.AllNodesPurity >= 0) { SetAllNodesPurity(Purity, true); return; } // on: switch the nodes now
	if (Settings.NodePurityChoice == Purity) return;
	Settings.NodePurityChoice = Purity;
	Settings.Save();
}

// The original purity overrides are kept in Saved/PioneerToolkit_NodePurity.json per save session while one of
// all nodes impure / normal / pure is on, because the override itself is saved with the game. They are recorded
// once, when the first mode goes on; switching directly to another mode keeps them, only "off" restores them.
// After "off" they stay in the file until the game was saved with the restored nodes: a save from while it was on
// (loaded without saving in between) still has the forced purities, and gets the originals back when it is loaded.
static FString PT_NodePurityFile()
{
	return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("PioneerToolkit_NodePurity.json"));
}

void APTSubsystem::ApplyNodePurity()
{
	if (IsJoinedClient()) return; // node purity lives on the server
	PTPerf::FScope PerfScope(PTPerf::NodePurity);
	UWorld* World = GetWorld();
	AFGGameState* GS = PT_GetGameState(this);
	if (!World || !GS) return;

	// load the stored originals (every session's): if the file can not be read now, nothing is changed, so no
	// original gets lost; a broken file is kept as a copy
	TSharedPtr<FJsonObject> Root;
	switch (PTSafeFile::LoadJsonObject(PT_NodePurityFile(), Root))
	{
	case PTSafeFile::EResult::Ok: break;
	case PTSafeFile::EResult::Unreadable:
		UE_LOG(LogPioneerToolkit, Warning, TEXT("Node purity: originals file could not be read, nodes left as they are"));
		return;
	default: Root = MakeShared<FJsonObject>(); break;
	}
	const FString Session = GS->GetSessionName().IsEmpty() ? FString(TEXT("default")) : GS->GetSessionName();
	TSharedPtr<FJsonObject> Originals;
	{
		const TSharedPtr<FJsonObject>* Found = nullptr;
		if (Root->TryGetObjectField(Session, Found) && Found && Found->IsValid()) Originals = *Found;
		else Originals = MakeShared<FJsonObject>();
	}

	const int32 Mode = Settings.AllNodesPurity; // -1 off, else the purity every node gets
	if (Mode < 0 && !Root->HasField(Session)) return; // off and nothing to restore
	auto SaveRoot = [&Root]()
	{
		FString Out;
		FJsonSerializer::Serialize(Root.ToSharedRef(), TJsonWriterFactory<>::Create(&Out));
		return PTSafeFile::SaveText(PT_NodePurityFile(), Out);
	};
	if (Mode >= 0)
	{
		// first the originals into the file, only then the nodes are changed: without a saved original nothing is forced
		bool bNewOriginals = false;
		for (TActorIterator<AFGResourceNode> It(World); It; ++It)
		{
			AFGResourceNode* Node = *It;
			if (!IsValid(Node)) continue;
			// only the first time: a node already forced by another mode keeps its real original
			const FString Key = Node->GetName();
			if (Originals->HasField(Key)) continue;
			Originals->SetNumberField(Key, FPTGameAccess::GetPurityOverride(Node));
			bNewOriginals = true;
		}
		if (bNewOriginals || !Root->HasField(Session))
		{
			Root->SetObjectField(Session, Originals);
			if (!SaveRoot())
			{
				UE_LOG(LogPioneerToolkit, Warning, TEXT("Node purity: originals could not be saved, nodes left as they are"));
				return;
			}
		}
	}

	bool bChanged = false;
	for (TActorIterator<AFGResourceNode> It(World); It; ++It)
	{
		AFGResourceNode* Node = *It;
		if (!IsValid(Node)) continue;
		const FString Key = Node->GetName();
		const uint8 Current = FPTGameAccess::GetPurityOverride(Node);

		if (Mode >= 0)
		{
			if (!Originals->HasField(Key)) continue; // appeared after the originals were saved: left alone
			if (Current != (uint8)Mode)
			{
				Node->SetResourcePurityOverride((EResourcePurity)Mode);
				Node->FlushNetDormancy(); // multiplayer: nodes are dormant, send the new purity
				Node->ForceNetUpdate();
				bChanged = true;
			}
		}
		else
		{
			double Original = 0.0;
			if (Originals->TryGetNumberField(Key, Original))
			{
				if (Current != (uint8)Original)
				{
					Node->SetResourcePurityOverride((EResourcePurity)(uint8)Original);
					Node->FlushNetDormancy(); // multiplayer: nodes are dormant, send the new purity
					Node->ForceNetUpdate();
					bChanged = true;
				}
			}
		}
	}

	// while on: the originals stay in the file (saved above). Off: restored, and forgotten once the game is saved
	// (CheckNodePurityForget); until then a reload of an older save restores them again
	if (Mode < 0) NodePurityForgetAfter = FPlatformTime::Seconds();
	else NodePurityForgetAfter = -1.0;

	if (bChanged) FPTGameAccess::RefreshAllExtractors(World);
}

void APTSubsystem::CheckNodePurityForget()
{
	// cheap: one comparison per tick until the game saved after "off"
	if (NodePurityForgetAfter < 0.0 || GPTLastSaveTime <= NodePurityForgetAfter) return;
	NodePurityForgetAfter = -1.0;
	if (Settings.AllNodesPurity >= 0 || IsJoinedClient()) return; // switched on again: the originals are needed
	const AFGGameState* GS = PT_GetGameState(this);
	if (!GS) return;
	TSharedPtr<FJsonObject> Root;
	if (PTSafeFile::LoadJsonObject(PT_NodePurityFile(), Root) != PTSafeFile::EResult::Ok) return; // kept: restoring again is harmless
	const FString Session = GS->GetSessionName().IsEmpty() ? FString(TEXT("default")) : GS->GetSessionName();
	if (!Root->HasField(Session)) return;
	Root->RemoveField(Session);
	FString Out;
	FJsonSerializer::Serialize(Root.ToSharedRef(), TJsonWriterFactory<>::Create(&Out));
	if (PTSafeFile::SaveText(PT_NodePurityFile(), Out)) UE_LOG(LogPioneerToolkit, Display, TEXT("Node purity: game saved with the original purities, stored originals of '%s' removed"), *Session);
}

// ---------------------------------------------------------------- Research browser

static FString PT_SchematicTypeName(ESchematicType Type)
{
	switch (Type)
	{
	case ESchematicType::EST_Milestone:     return TEXT("Milestone");
	case ESchematicType::EST_Tutorial:      return TEXT("HUB upgrade");
	case ESchematicType::EST_MAM:           return TEXT("MAM");
	case ESchematicType::EST_Alternate:     return TEXT("Alternate");
	case ESchematicType::EST_ResourceSink:  return TEXT("AWESOME Shop");
	case ESchematicType::EST_HardDrive:     return TEXT("Hard drive");
	case ESchematicType::EST_Story:         return TEXT("Story");
	case ESchematicType::EST_Customization: return TEXT("Customization");
	case ESchematicType::EST_Prototype:     return TEXT("Prototype");
	case ESchematicType::EST_Custom:        return TEXT("Custom");
	default:                                return TEXT("Other");
	}
}

const TArray<FPTSchematicEntry>& APTSubsystem::GetSchematicList()
{
	if (SchematicList.Num() > 0) return SchematicList;

	AFGSchematicManager* Manager = AFGSchematicManager::Get(GetWorld());
	if (!Manager) return SchematicList;

	TArray<TSubclassOf<UFGSchematic>> All;
	Manager->GetAllSchematics(All);
	for (const TSubclassOf<UFGSchematic>& Class : All)
	{
		if (!Class) continue;
		const ESchematicType Type = UFGSchematic::GetType(Class);
		if (Type == ESchematicType::EST_Cheat) continue;

		const FText Name = UFGSchematic::GetSchematicDisplayName(Class);
		if (Name.IsEmpty()) continue;

		// rewards: names of the recipes it unlocks (so "Miner Mk.3" finds its milestone)
		FString Rewards;
		for (UFGUnlock* Unlock : UFGSchematic::GetUnlocks(Class))
		{
			if (const UFGUnlockRecipe* RecipeUnlock = Cast<UFGUnlockRecipe>(Unlock))
			{
				for (const TSubclassOf<UFGRecipe>& Recipe : RecipeUnlock->GetRecipesToUnlock())
				{
					if (!Recipe) continue;
					const FString RecipeName = UFGRecipe::GetRecipeName(Recipe).ToString();
					if (RecipeName.IsEmpty()) continue;
					Rewards += Rewards.IsEmpty() ? RecipeName : FString(TEXT(", ")) + RecipeName;
				}
			}
		}

		FPTSchematicEntry Entry;
		Entry.Class = Class;
		Entry.Name = Name;
		FString Info = FString::Printf(TEXT("%s  ·  Tier %d"), *PT_SchematicTypeName(Type), UFGSchematic::GetTechTier(Class));
		if (!Rewards.IsEmpty()) Info += TEXT("  ·  ") + Rewards;
		Entry.Info = FText::FromString(Info);
		Entry.SearchText = (Name.ToString() + TEXT(" ") + Rewards + TEXT(" ") + PT_SchematicTypeName(Type)).ToLower();

		UTexture2D* Icon = UFGSchematic::GetSmallIcon(Class);
		if (!Icon) Icon = Cast<UTexture2D>(UFGSchematic::GetItemIcon(Class).GetResourceObject());
		Entry.Icon = Icon;
		Entry.Type = (uint8)Type;
		if (Icon) SchematicIcons.Add(Icon);
		ItemClasses.Add(Class.Get()); // keep the class alive too

		SchematicList.Add(Entry);
	}
	SchematicList.Sort([](const FPTSchematicEntry& A, const FPTSchematicEntry& B) { return A.SearchText < B.SearchText; });
	return SchematicList;
}

void APTSubsystem::UnlockResearchTreeOf(TSubclassOf<UFGSchematic> Schematic)
{
	// MAM research: the game only shows the node icons of unlocked trees
	if (!Schematic || UFGSchematic::GetType(Schematic) != ESchematicType::EST_MAM) return;
	AFGResearchManager* Research = AFGResearchManager::Get(GetWorld());
	if (!Research) return;

	TArray<TSubclassOf<UFGResearchTree>> Trees;
	Research->GetAllResearchTrees(Trees);
	for (const TSubclassOf<UFGResearchTree>& Tree : Trees)
	{
		if (!Tree || Research->IsResesearchTreeUnlocked(Tree)) continue;
		for (UFGResearchTreeNode* Node : UFGResearchTree::GetNodes(Tree))
		{
			if (Node && Node->GetNodeSchematic() == Schematic)
			{
				Research->UnlockResearchTree(Tree);
				MamRefreshTimer = 0.15f;
				UE_LOG(LogPioneerToolkit, Display, TEXT("Research tree unlocked: %s"), *UFGResearchTree::GetDisplayName(Tree).ToString());
				break;
			}
		}
	}
}

bool APTSubsystem::IsSchematicUnlocked(TSubclassOf<UFGSchematic> Schematic) const
{
	// cached: the research browser asks this for every row every frame
	return Schematic && PurchasedCache.Contains(Schematic.Get());
}

void APTSubsystem::RefreshPurchasedCache()
{
	PTPerf::FScope PerfScope(PTPerf::PurchasedCache);
	TSet<const UClass*> Now;
	if (AFGSchematicManager* Manager = AFGSchematicManager::Get(GetWorld()))
	{
		TArray<TSubclassOf<UFGSchematic>> Purchased;
		Manager->GetAllPurchasedSchematics(Purchased);
		for (const TSubclassOf<UFGSchematic>& Class : Purchased)
		{
			if (Class) Now.Add(Class.Get());
		}
	}
	if (Now.Num() == PurchasedCache.Num() && Now.Includes(PurchasedCache)) return; // nothing changed
	PurchasedCache = MoveTemp(Now);
	++PurchasedRevision;
}

static void PT_CollectRecipes(TSubclassOf<UFGSchematic> Schematic, TArray<TSubclassOf<UFGRecipe>>& Out)
{
	for (UFGUnlock* Unlock : UFGSchematic::GetUnlocks(Schematic))
	{
		if (const UFGUnlockRecipe* RecipeUnlock = Cast<UFGUnlockRecipe>(Unlock))
		{
			for (const TSubclassOf<UFGRecipe>& Recipe : RecipeUnlock->GetRecipesToUnlock())
			{
				if (Recipe) Out.AddUnique(Recipe);
			}
		}
	}
}

FText APTSubsystem::UnresearchSchematic(TSubclassOf<UFGSchematic> Schematic)
{
	AFGSchematicManager* Manager = AFGSchematicManager::Get(GetWorld());
	if (!Manager || !Schematic) return NSLOCTEXT("PioneerToolkit", "T_Not_available", "Not available");
	const FText Name = UFGSchematic::GetSchematicDisplayName(Schematic);
	if (!Manager->IsSchematicPurchased(Schematic)) return FText::Format(NSLOCTEXT("PioneerToolkit", "T_Not_unlocked_N", "Not unlocked: {0}"), Name);
	if (IsJoinedClient()) return SendAction(EPTAction::UnresearchSchematic, Schematic, 0, FText::Format(NSLOCTEXT("PioneerToolkit", "T_Unresearched_N", "Unresearched: {0}"), Name));

	TArray<TSubclassOf<UFGRecipe>> ToRemove;
	PT_CollectRecipes(Schematic, ToRemove);

	// the game resets the schematic but keeps what it unlocked
	Manager->ResetPurchasedSchematics({ Schematic });

	if (ToRemove.Num() > 0)
	{
		TArray<TSubclassOf<UFGSchematic>> StillPurchased;
		Manager->GetAllPurchasedSchematics(StillPurchased);
		TArray<TSubclassOf<UFGRecipe>> StillGranted;
		for (const TSubclassOf<UFGSchematic>& Other : StillPurchased)
		{
			if (Other && Other != Schematic) PT_CollectRecipes(Other, StillGranted);
		}
		ToRemove.RemoveAll([&StillGranted](const TSubclassOf<UFGRecipe>& R) { return StillGranted.Contains(R); });
		if (AFGRecipeManager* Recipes = AFGRecipeManager::Get(GetWorld()))
		{
			if (ToRemove.Num() > 0) Recipes->RemoveAvailableRecipes(ToRemove);
		}
	}

	RefreshPurchasedCache();
	return FText::Format(NSLOCTEXT("PioneerToolkit", "T_Unresearched_N", "Unresearched: {0}"), Name);
}

void APTSubsystem::OpenAltRecipes()
{
	if (AltRecipes.IsValid()) AltRecipes->Open();
}

void APTSubsystem::CloseAltRecipes()
{
	if (AltRecipes.IsValid()) AltRecipes->Close();
	// the keyboard focus was in the window: back to the menu, else the focus check takes the menu for a game popup
	// and closes it without giving the game its input back (cursor stays)
	if (bMenuOpen) ApplyMenuInputMode(GetLocalPC());
}

bool APTSubsystem::IsAltRecipesOpen() const
{
	return AltRecipes.IsValid() && AltRecipes->IsOpen();
}

FText APTSubsystem::UnlockSchematic(TSubclassOf<UFGSchematic> Schematic)
{
	AFGSchematicManager* Manager = AFGSchematicManager::Get(GetWorld());
	AFGCharacterPlayer* Player = GetActingPlayer();
	if (!Manager || !Player || !Schematic) return NSLOCTEXT("PioneerToolkit", "T_Not_available", "Not available");
	const FText Name = UFGSchematic::GetSchematicDisplayName(Schematic);
	if (Manager->IsSchematicPurchased(Schematic)) return FText::Format(NSLOCTEXT("PioneerToolkit", "T_Already_unlocked_N", "Already unlocked: {0}"), Name);
	if (IsJoinedClient()) return SendAction(EPTAction::UnlockSchematic, Schematic, 0, FText::Format(NSLOCTEXT("PioneerToolkit", "T_Unlocked_N", "Unlocked: {0}"), Name));
	Manager->GiveAccessToSchematic(Schematic, Player);
	UnlockResearchTreeOf(Schematic);
	RefreshPurchasedCache();
	return FText::Format(NSLOCTEXT("PioneerToolkit", "T_Unlocked_N", "Unlocked: {0}"), Name);
}
