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
	if (Menu.IsValid()) Menu->SyncTeleportList(false); // stars and names in place; added / deleted rows next frame
}

