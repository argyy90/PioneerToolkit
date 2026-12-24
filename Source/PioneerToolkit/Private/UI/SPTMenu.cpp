// The main toolkit window: frame, sidebar, animations, side panel frame and the shared building blocks (cards, toggles,
// sliders, buttons). The pages are in SPTMenu_<Page>.cpp (Movement, Lists = teleports + favorites, Factory, Research,
// Items, Panels = side panels, World = World / Display / Chat, Settings), shared helpers in SPTMenuInternal.h.
// Menu layouts: the window is here, the other two in SPTMenu_Ring.cpp and SPTMenu_Edge.cpp.
#include "UI/SPTMenu.h"
#include "UI/SPTMenuInternal.h"
#include "UI/SPTChristmas.h"
#include "UI/SPTIrisBuddy.h"
#include "PTServerState.h"
#include "PTPermissions.h"
#include "PTCompat.h"
#include "Internationalization/Text.h"
#include "Dev/PTDev.h"
// SPTDoggo.h holds TStrongObjectPtr members of these types: complete them for non-unity builds
#include "AkAudioEvent.h"
#include "Animation/AnimSequenceBase.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/TextureRenderTarget2D.h"

#define LOCTEXT_NAMESPACE "PioneerToolkit"

using namespace PTStyle;
using namespace PTMenuUtil;

namespace
{
	/** size of the main window; the side panels are as tall as the window and lie right next to it */
	constexpr float WindowWidth = 900.f;
	constexpr float WindowHeight = 660.f;
	constexpr float SidePanelWidth = 270.f;
	constexpr float SidePanelGap = 8.f;
	constexpr float DevWindowWidth = 490.f; // still fits next to the window on a 1920 wide screen

	/** the easter egg rose was found: logo and faint rose stay until the game is closed (not saved) */
	bool GRoseFound = false;

	/** how see-through the cards are (slider next to the title, only there once the rose was found; not saved) */
	constexpr float CardMaxSeeThrough = 1.f;
	float GCardSeeThrough = 0.f;

	/** height of Iris (mascot, shows up with the rose). set in the rose bar at the bottom of the window */
	constexpr float IrisMinHeight = 120.f;
	constexpr float IrisMaxHeight = WindowHeight;
	float GIrisHeight = 335.f;

	/** the player's choices in the rose bar at the bottom of the window (not saved, like the rose itself) */
	bool GIrisHidden = false;   // Iris switched off
	bool GRoseLookOff = false;  // back to the normal look: no rose behind the cards, normal logo
	bool RoseLookOn() { return GRoseFound && !GRoseLookOff; }
	/** Christmas look (1 Dec - 15 Jan, local date): on for everybody unless switched off with the tree button next to the flag */
	bool ChristmasLookOn(const APTSubsystem* S) { return PTChristmas::IsSeason() && !(S && S->GetSettings().bChristmasOff); }
	/** Iris waves now and then when the menu opens (not every time) */
	constexpr float IrisWaveChance = 0.25f;
	constexpr double IrisWaveGap = 120.0;
	double GLastIrisWave = -1.0e9;

	/** longest player name in the title line, spaces included; longer names are cut and end in an ellipsis (counted in) */
	constexpr int32 MaxTitleNameLength = 20;
	FString ShortTitleName(const FString& Name)
	{
		if (Name.Len() <= MaxTitleNameLength) return Name;
		FString Short = Name.Left(MaxTitleNameLength - 1);
		// never cut an emoji (two UTF-16 units) in half
		if (Short[Short.Len() - 1] >= 0xD800 && Short[Short.Len() - 1] <= 0xDBFF) Short.LeftChopInline(1);
		return Short.TrimEnd() + TEXT("\u2026");
	}

	FSlateColor CardColor(const FLinearColor& C)
	{
		FLinearColor Out = C;
		Out.A *= 1.f - GCardSeeThrough;
		return FSlateColor(Out);
	}
}

SPTMenu::~SPTMenu()
{
	if (PreTickHandle.IsValid() && FSlateApplication::IsInitialized()) FSlateApplication::Get().OnPreTick().Remove(PreTickHandle);
}

void SPTMenu::OnSlatePreTick(float DeltaTime)
{
	const FRoundScope RoundLook(Layout == EPTMenuLayout::Ring); // rows that are made here
	bPanelOpen = false;
	for (const FPTMenuPanel& Panel : SidePanels)
	{
		if (Panel.IsOpen()) { bPanelOpen = true; break; }
	}
	// menu color moved in the color picker: everything in the accent color follows before this frame is drawn
	if (bAccentRefreshPending)
	{
		bAccentRefreshPending = false;
		RefreshStateVisuals();
	}
	// a location was added, deleted or moved: put the rows in place here, not in Tick (Tick runs while the frame is drawn,
	// which showed one frame with empty / squashed rows)
	// a row is dragged by its grip: follow the cursor, move rows, save on release (all before layout and drawing)
	if (TeleportDragId != INDEX_NONE) TickTeleportDrag(DeltaTime);
	if (!FavoriteDragKey.IsEmpty()) TickFavoriteDrag(DeltaTime);
	// tab change / hover animations: only while one runs
	if (bAnimating) TickAnim(DeltaTime);
	if (const APTSubsystem* S = Sub())
	{
		if (S->GetTeleportRevision() != TeleportBuiltRevision) SyncTeleportList(true);
		// favorites panel: rows for new / removed favorites (only while it is open; opened = filled before it is drawn)
		if ((bFavoritesPanelOpen || IsPanelInPage(TEXT("ItemFavorites"))) && S->GetFavoritesRevision() != FavoriteListRevision) SyncFavoriteList();
		// fill / trash list: rebuilt only when a job was added, removed or got another item
		if (bInfListPanelOpen && S->GetInfRevision() != InfListRevision) RebuildInfList();
		// players panel: rows for players who joined / left (a look twice a second, only while it is open)
		if ((bPlayersPanelOpen || IsPanelInPage(TEXT("Players"))) && ActiveTab == 7) SyncPlayerList();
		// Quick page: favorites added / removed / sorted, "most used" when the page was opened
		if (ActiveTab == QuickTab && (S->GetToggleRevision() != QuickRevision || bQuickUsedDirty)) SyncQuickPage();
	}
	if (!QuickDragKey.IsEmpty()) TickQuickDrag(DeltaTime);
	// Active page: filled when it was opened, rows added when something was switched on elsewhere
	if (ActiveTab == ActivePage && (bActiveDirty || bActiveGrown)) SyncActivePage();
}

void SPTMenu::Construct(const FArguments& InArgs)
{
	Subsystem = InArgs._Subsystem;
	if (FSlateApplication::IsInitialized()) PreTickHandle = FSlateApplication::Get().OnPreTick().AddSP(this, &SPTMenu::OnSlatePreTick);
	if (APTSubsystem* S = Sub())
	{
		ActiveTab = FMath::Clamp(S->GetSettings().LastTab, 0, SkinsPage);
		if (S->bOpenLanguagePanelOnBuild) { bLanguagePanelOpen = true; S->bOpenLanguagePanelOnBuild = false; }
		WindowOffset = S->GetSettings().WindowOffset;
		Layout = (EPTMenuLayout)FMath::Clamp(S->GetSettings().MenuLayout, 0, 2);
		bEdgeRight = S->GetSettings().bMenuEdgeRight;
		bEdgeCollapsed = S->GetSettings().bMenuEdgeCollapsed;
	}
	const FRoundScope RoundLook(Layout == EPTMenuLayout::Ring);
	// the window takes every click on the screen itself; the others only what is on them (the rest: OnBackdropClicked)
	if (Layout != EPTMenuLayout::Window) SetVisibility(EVisibility::SelfHitTestInvisible);

	SAssignNew(Pages, SWidgetSwitcher)
		.WidgetIndex_Lambda([this]() { return ActiveTab; });
	// time of every part, written to the log once per build (to see where "Menu built in .. ms" goes)
	FString Timing;
	double PartStart = FPlatformTime::Seconds();
	auto Took = [&Timing, &PartStart](const TCHAR* Name)
	{
		const double Now = FPlatformTime::Seconds();
		Timing += FString::Printf(TEXT("%s%s %.1f"), Timing.IsEmpty() ? TEXT("") : TEXT(", "), Name, (Now - PartStart) * 1000.0);
		PartStart = Now;
	};
	if (APTSubsystem* S = Sub())
	{
		// the game data behind the lists (made once per world, kept in the subsystem)
		S->GetItemList();
		Took(TEXT("item list"));
		S->GetSchematicList();
		Took(TEXT("research list"));
	}
	// side panels first: the ring layout puts some of them into its pages as cards (IsPanelInPage)
	AddSidePanels();
	PendingSwitches.Reset(); // switches outside of a card
	Took(TEXT("side panels"));
	BuildingPage = 0;
	Pages->AddSlot()[Layout == EPTMenuLayout::Edge ? MakePageScroll(MakeMovementPage()) : MakeMovementPage()];
	Took(TEXT("movement"));
	BuildingPage = 1;
	Pages->AddSlot()[Layout == EPTMenuLayout::Edge ? MakePageScroll(MakeFactoryPage()) : MakeFactoryPage()];
	Took(TEXT("factory"));
	BuildingPage = 2;
	Pages->AddSlot()[Layout == EPTMenuLayout::Edge ? MakePageScroll(MakeResearchPage()) : MakeResearchPage()];
	Took(TEXT("research"));
	BuildingPage = 3;
	Pages->AddSlot()[Layout == EPTMenuLayout::Edge ? MakePageScroll(MakeItemsPage()) : MakeItemsPage()];
	Took(TEXT("items"));
	BuildingPage = 4;
	Pages->AddSlot()[Layout == EPTMenuLayout::Edge ? MakePageScroll(MakeWorldPage()) : MakeWorldPage()];
	Took(TEXT("world"));
	BuildingPage = 5;
	Pages->AddSlot()[Layout == EPTMenuLayout::Edge ? MakePageScroll(MakeChatPage()) : MakeChatPage()];
	Took(TEXT("chat"));
	BuildingPage = 6;
	Pages->AddSlot()[Layout == EPTMenuLayout::Edge ? MakePageScroll(MakeSettingsPage(), &SettingsScroll) : MakeSettingsPage()];
	Took(TEXT("settings"));
	BuildingPage = 7;
	Pages->AddSlot()[Layout == EPTMenuLayout::Edge ? MakePageScroll(MakeTeleportPage()) : MakeTeleportPage()]; // index 7, shown second in the sidebar
	Took(TEXT("teleport"));
	BuildingPage = 8;
	Pages->AddSlot()[Layout == EPTMenuLayout::Edge ? MakePageScroll(MakeDisplayPage()) : MakeDisplayPage()]; // index 8, after World
	Took(TEXT("display"));
	BuildingPage = 9;
	Pages->AddSlot()[MakeIrisPage()]; // index 9, no sidebar button: the Iris button at the top opens it
	Took(TEXT("iris"));
	BuildingPage = QuickTab;
	Pages->AddSlot()[MakeQuickPage()]; // index 10, first in the sidebar; its rows are made before the page is first drawn
	Took(TEXT("quick"));
	BuildingPage = -1;
	Pages->AddSlot()[MakeActivePage()]; // index 11, no sidebar button: the "N active" button at the top opens it; filled when shown
	Took(TEXT("active"));
	PendingSwitches.Reset();
	Pages->AddSlot()[MakeSkinsPage()]; // index 12, only reachable while a skin is installed
	if (ActiveTab == SkinsPage && !bHasSkins) ActiveTab = 0; // the skin mod was removed since the last time
	Took(TEXT("skins"));
	if (APTSubsystem* S = Sub())
	{
		BuiltItemCount = S->GetItemList().Num();
		BuiltSchematicCount = S->GetSchematicList().Num();
	}

	ChildSlot
	[
		SNew(SOverlay)
		// menu theme: strip along the bar, the side panels open on top of it
		+ SOverlay::Slot()
		[
			Layout == EPTMenuLayout::Edge ? MakeThemeEdgeStrip() : SNullWidget::NullWidget
		]
		+ SOverlay::Slot()
		[
			Layout == EPTMenuLayout::Window ? MakeBelowWindow() : SNullWidget::NullWidget
		]
		// side panels: right next to the window or the bar, only one is open at a time (CloseSidePanels); the ring has them in its middle
		+ SOverlay::Slot()
		[
			Layout == EPTMenuLayout::Ring ? SNullWidget::NullWidget : MakeSidePanelLayer()
		]
		// easter egg: Iris stands left of the window once the rose was found (feet on the window's bottom line, clicks go through)
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SAssignNew(Iris, SPTIris)
			.Height_Lambda([this]() { return GetIrisHeight(); })
			.RenderTransform_Lambda([this]() { return TOptional<FSlateRenderTransform>(FSlateRenderTransform(GetIrisOffset())); })
		]
		+ SOverlay::Slot()
		[
			Layout == EPTMenuLayout::Edge ? MakeEdgeFrame() : Layout == EPTMenuLayout::Ring ? MakeRingFrame() : MakeWindowFrame()
		]
		// Christmas look: snow on the window's top edge, a light chain along it, a tree and a snowman standing on it (clicks go through)
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SPTChristmas).Part(SPTChristmas::EPart::Roof).Width(WindowWidth)
			.Visibility_Lambda([this]() { return Layout == EPTMenuLayout::Window && ChristmasLookOn(Sub()) ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
			.RenderTransform_Lambda([this]() { return TOptional<FSlateRenderTransform>(FSlateRenderTransform(WindowOffset
				+ FVector2D(0.f, -WindowHeight * 0.5f + SPTChristmas::RoofOverlap - (SPTChristmas::RoofHeight + SPTChristmas::RoofOverlap) * 0.5f))); })
		]
		// help popup of an "i" button (like a game tooltip): next to the button, clicks go through it
		+ SOverlay::Slot()
		.HAlign(HAlign_Left)
		.VAlign(VAlign_Top)
		[
			SAssignNew(InfoPopup, SBox)
			.Visibility_Lambda([this]() { return InfoOpenId != INDEX_NONE && InfoAnchor.IsValid() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
			.RenderTransform_Lambda([this]() { return TOptional<FSlateRenderTransform>(FSlateRenderTransform(GetInfoPopupPosition())); })
			[
				SNew(SBorder).BorderImage(White()).BorderBackgroundColor_Lambda([this]() { return FSlateColor(GetAccent()); }).Padding(1.f)
				[
					// always solid: with the see-through cards (rose reward) the accent outline behind it filled the whole popup
					SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(GroupBg)).Padding(FMargin(12.f, 9.f, 12.f, 11.f))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Block)
						[
							SNew(STextBlock).Font(Font(FontSize::Body, true)).ColorAndOpacity(FSlateColor(TextTitle))
							.Text_Lambda([this]() { return InfoTitle; })
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SAssignNew(InfoBodyBox, SBox)
						]
					]
				]
			]
		]
		// dev tools window (developer only, UI/SPTMenu_Dev.cpp), floats on its own above everything
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			MakeDevWindow()
		]
	];
	Took(TEXT("window"));
	OnPageShown();
	// saved menu colors (Settings card and color panel) get their colors; before, this call sat after a return and never ran
	SyncCustomSwatches();
	UpdateActiveCount();
	// the player chose to start with the rose (Iris panel): found right away, no 5 clicks needed
	if (const APTSubsystem* S = Sub())
	{
		if (!GRoseFound && S->GetSettings().bIrisUnlocked && S->GetSettings().bRoseOnStart) GRoseFound = true;
	}
	if (Rose.IsValid()) Rose->MatchTo(RoseBack); // the bloom ends exactly where the backdrop rose lies
	if (RoseLookOn() && RoseBack.IsValid()) RoseBack->ShowAsBackdrop(); // menu built again after the rose was found
	// the logo was picked further up, before "start with the rose" set GRoseFound
	if (RoseLookOn() && LogoImage.IsValid()) LogoImage->SetImage(Icon(TEXT("rose_logo")));
	if (GRoseFound && !GIrisHidden && Iris.IsValid()) Iris->Show(false);
	UE_LOG(LogPioneerToolkit, Display, TEXT("Menu parts (ms): %s"), *Timing);
}

TSharedRef<SWidget> SPTMenu::MakeLogo()
{
	// 5 quick clicks: easter egg
	return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("NoBorder")).Padding(0.f)
	.OnMouseButtonDown_Lambda([this](const FGeometry&, const FPointerEvent& E)
		{ return E.GetEffectingButton() == EKeys::LeftMouseButton ? OnLogoClicked() : FReply::Unhandled(); })
	// quick clicks arrive as double clicks (every 2nd one): count them too
	.OnMouseDoubleClick_Lambda([this](const FGeometry&, const FPointerEvent& E)
		{ return E.GetEffectingButton() == EKeys::LeftMouseButton ? OnLogoClicked() : FReply::Unhandled(); })
	[
		SAssignNew(LogoImage, SImage).Image(Icon(RoseLookOn() ? TEXT("rose_logo") : TEXT("logo"))).DesiredSizeOverride(FVector2D(20.f, 20.f))
	];
}

TSharedRef<SWidget> SPTMenu::MakeIrisButton()
{
	// shortcut to the Iris page (for everyone; the rose settings there only once the rose was found)
	const FText Tooltip = LOCTEXT("RoseBarIrisTestTip", "Iris settings and animations");
	auto OnClick = [this]() { CloseSidePanels(); SetActiveTab(ActiveTab == 9 ? IrisReturnTab : 9); RefreshStateVisuals(); };
	if (Layout == EPTMenuLayout::Ring) return MakeTitleButton(LOCTEXT("RoseBarIrisTest", "Iris"), Tooltip, OnClick);
	return SNew(SBox).WidthOverride(54.f).HeightOverride(20.f)
	.ToolTipText(Tooltip)
	[
		MakeButton(LOCTEXT("RoseBarIrisTest", "Iris"), OnClick)
	];
}

TSharedRef<SWidget> SPTMenu::MakeSkinsButton()
{
	return SNew(SBox).Visibility_Lambda([this]() { return bHasSkins ? EVisibility::Visible : EVisibility::Collapsed; })
	[
		MakeTitleButton(LOCTEXT("TabSkins", "Skins"), FText::GetEmpty(), [this]() { CloseSidePanels(); SetActiveTab(SkinsPage); RefreshStateVisuals(); })
	];
}

TSharedRef<SWidget> SPTMenu::MakePlayerName()
{
	// developer: a double click on the name opens / closes the dev tools window (nothing to see or click for
	// anybody else); a single click goes on to the window, so it can be dragged by the name too
	return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("NoBorder")).Padding(0.f)
	.Visibility_Lambda([]() { return DevTools && PTDev::IsDeveloper() ? EVisibility::Visible : EVisibility::HitTestInvisible; })
	.OnMouseDoubleClick_Lambda([this](const FGeometry&, const FPointerEvent& E)
	{
		if (E.GetEffectingButton() != EKeys::LeftMouseButton || !DevTools || !PTDev::IsDeveloper()) return FReply::Unhandled();
		bDevWindowOpen = !bDevWindowOpen;
		return FReply::Handled();
	})
	[
		SNew(STextBlock)
		.Font(Font(FontSize::Large, true))
		.ColorAndOpacity_Lambda([this]() { return FSlateColor(GetAccent()); })
		.Text_Lambda([this]() { const APTSubsystem* S = Sub(); return FText::FromString(S ? ShortTitleName(S->GetLocalPlayerName()) : FString()); })
	];
}

TSharedRef<SWidget> SPTMenu::MakePlayersButton()
{
	// multiplayer: the "Players" window (who is online, state, distance, ping; go to / bring)
	const FText Tooltip = LOCTEXT("PlayerListBtnTip", "Who is in this game: state, health, distance, ping and online time. Go to or bring a player");
	auto OnClick = [this]()
	{
		APTSubsystem* S = Sub();
		if (!S) return;
		if (S->IsPlayerListOpen()) S->ClosePlayerList();
		else { CloseSidePanels(); S->OpenPlayerList(); }
	};
	const TAttribute<EVisibility> Shown = TAttribute<EVisibility>::CreateLambda([this]() { return IsMultiplayer() ? EVisibility::Visible : EVisibility::Collapsed; });
	if (Layout == EPTMenuLayout::Ring) return SNew(SBox).Visibility(Shown)[MakeTitleButton(LOCTEXT("PlayerListBtn", "Players"), Tooltip, OnClick)];
	return SNew(SBox).WidthOverride(64.f).HeightOverride(20.f)
	.Visibility(Shown)
	.ToolTipText(Tooltip)
	[
		MakeButton(LOCTEXT("PlayerListBtn", "Players"), OnClick)
	];
}

TSharedRef<SWidget> SPTMenu::MakeWindowCloseButton()
{
	return SNew(SBox).MinDesiredWidth(22.f).HeightOverride(22.f).VAlign(VAlign_Center)
	[
		MakeCloseButton([this]() { if (APTSubsystem* S = Sub()) S->RequestCloseMenu(); }, LOCTEXT("Close", "Close (Esc)"), FontSize::Title)
	];
}

TSharedRef<SWidget> SPTMenu::MakeWelcome()
{
	return SNew(SHorizontalBox)
		.Visibility(EVisibility::SelfHitTestInvisible) // only the name takes clicks (developer)
		+ SHorizontalBox::Slot().AutoWidth()
		[
			// FICSIT orange
			SNew(STextBlock).Visibility(EVisibility::HitTestInvisible).Font(Font(FontSize::Large, true)).ColorAndOpacity(FSlateColor(FicsitOrange))
			.Text(LOCTEXT("Welcome", "Welcome "))
		]
		+ SHorizontalBox::Slot().AutoWidth()
		[
			MakePlayerName()
		];
}

TSharedRef<SWidget> SPTMenu::MakeBackLayer(float RoseSize)
{
	return SNew(SOverlay)
		.Visibility(EVisibility::HitTestInvisible)
		// easter egg: the found rose, faint behind the cards (static)
		+ SOverlay::Slot()
		[
			SAssignNew(RoseBack, SPTRose).SizeFactor(RoseSize).BackdropAlpha(0.22f)
		]
		// Christmas look: snow falls behind the cards, a snow drift lies along the bottom
		+ SOverlay::Slot()
		[
			SNew(SPTChristmas).Part(SPTChristmas::EPart::Backdrop)
			.Visibility_Lambda([this]() { return ChristmasLookOn(Sub()) ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
		];
}

TSharedRef<SWidget> SPTMenu::MakeFrontLayer()
{
	return SNew(SOverlay)
		.Visibility(EVisibility::HitTestInvisible)
		// easter egg: the rose blooms in front of the menu, then fades out
		+ SOverlay::Slot()
		[
			SAssignNew(Rose, SPTRose)
		]
		// easter egg: walks along the bottom edge
		+ SOverlay::Slot().VAlign(VAlign_Bottom)
		[
			SAssignNew(Doggo, SPTDoggo)
		];
}

TSharedRef<SWidget> SPTMenu::MakeBelowWindow()
{
	// multiplayer: what the purple options mean; game update protection: what the red ones mean. Below the window, so the
	// pages keep their whole height. The box is as tall as the window and hangs under it, the lines are at its top
	return SNew(SBox)
	.Visibility(EVisibility::SelfHitTestInvisible)
	.HAlign(HAlign_Center)
	.VAlign(VAlign_Center)
	[
		SNew(SBox)
		.Visibility(EVisibility::SelfHitTestInvisible)
		.WidthOverride(WindowWidth)
		.HeightOverride(WindowHeight)
		.VAlign(VAlign_Top)
		.RenderTransform_Lambda([this]() { return TOptional<FSlateRenderTransform>(FSlateRenderTransform(WindowOffset + FVector2D(0.f, WindowHeight))); })
		[
			SAssignNew(BelowWindow, SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(WindowOutline)).Padding(FMargin(1.f, 0.f, 1.f, 1.f))
			.Visibility_Lambda([this]() { return IsMultiplayer() || PTCompat::AnyOff() ? EVisibility::Visible : EVisibility::Collapsed; })
			[
				SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(ContentBg)).Padding(0.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[MakeHostOnlyBar()]
					+ SVerticalBox::Slot().AutoHeight()[MakeCompatBar()]
				]
			]
		]
	];
}

bool SPTMenu::IsOnWindow(const FVector2D& ScreenPosition) const
{
	if (Window.IsValid() && Window->GetPaintSpaceGeometry().IsUnderLocation(ScreenPosition)) return true;
	return BelowWindow.IsValid() && BelowWindow->GetVisibility().IsVisible() && BelowWindow->GetPaintSpaceGeometry().IsUnderLocation(ScreenPosition);
}

TSharedRef<SWidget> SPTMenu::MakeWindowFrame()
{
	TSharedRef<SWidget> TopLine = MakeThemeTopLine(); // thin multicolor line on top of the window
	return SNew(SBox)
	.Visibility(EVisibility::SelfHitTestInvisible) // full-screen wrapper must not cover the filter panel
	.HAlign(HAlign_Center)
	.VAlign(VAlign_Center)
	[
		SAssignNew(Window, SBox)
		.WidthOverride(WindowWidth)
		.HeightOverride(WindowHeight)
		.RenderTransform_Lambda([this]() { return TOptional<FSlateRenderTransform>(FSlateRenderTransform(WindowOffset)); })
		[
			SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(WindowOutline)).Padding(1.f)
			[
				SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(WindowBg)).Padding(0.f)
				[
					SNew(SOverlay)
					+ SOverlay::Slot()
					[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						TopLine
					]
					+ SVerticalBox::Slot().FillHeight(1.f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth()
						[
							MakeSidebar()
						]
						+ SHorizontalBox::Slot().FillWidth(1.f)
						[
							SNew(SOverlay)
							+ SOverlay::Slot()
							[
								SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(ContentBg)).Padding(0.f)
								[
									SNew(SOverlay)
									+ SOverlay::Slot()
									[
										MakeThemePattern(false)
									]
									+ SOverlay::Slot()
									[
										MakeBackLayer(1.45f)
									]
									+ SOverlay::Slot()
									[
										SNew(SVerticalBox)
										+ SVerticalBox::Slot().FillHeight(1.f).Padding(24.f, 30.f, 24.f, 20.f)
										[
											Pages.ToSharedRef()
										]
									]
								]
							]
							+ SOverlay::Slot()
							.HAlign(HAlign_Left)
							.VAlign(VAlign_Top)
							.Padding(10.f, 5.f, 0.f, 0.f)
							[
								SNew(SHorizontalBox)
								.Visibility(EVisibility::SelfHitTestInvisible) // only the logo takes clicks (easter egg)
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
								[
									MakeLogo()
								]
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
								[
									SNew(STextBlock).Visibility(EVisibility::HitTestInvisible).Font(Font(FontSize::Body, true)).ColorAndOpacity(FSlateColor(TextMuted))
									.Text(TitleWithVersion())
								]
								// shortcut to the Iris page (for everyone; the rose settings there only once the rose was found)
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f, 0.f, 0.f)
								[
									MakeIrisButton()
								]
							]
							+ SOverlay::Slot()
							.HAlign(HAlign_Center)
							.VAlign(VAlign_Top)
							.Padding(0.f, Spacing::Block, 0.f, 0.f)
							[
								MakeWelcome()
							]
							// multiplayer: the "Players" window (who is online, state, distance, ping; go to / bring),
							// left of the Christmas tree (in its place when the tree is not shown)
							+ SOverlay::Slot()
							.HAlign(HAlign_Right)
							.VAlign(VAlign_Top)
							.Padding(TAttribute<FMargin>::CreateLambda([]() { return FMargin(0.f, 4.f, PTChristmas::IsSeason() ? 100.f : 72.f, 0.f); }))
							[
								MakePlayersButton()
							]
							// "N active": how many switches are on, opens the Active page; left of the tree and the "Players" button
							+ SOverlay::Slot()
							.HAlign(HAlign_Right)
							.VAlign(VAlign_Top)
							.Padding(TAttribute<FMargin>::CreateLambda([this]() { return FMargin(0.f, 4.f, (PTChristmas::IsSeason() ? 100.f : 72.f) + (IsMultiplayer() ? 70.f : 0.f), 0.f); }))
							[
								MakeActiveButton()
							]
							// Christmas look on / off (tree left of the flag, only there from 1 Dec to 15 Jan)
							+ SOverlay::Slot()
							.HAlign(HAlign_Right)
							.VAlign(VAlign_Top)
							.Padding(0.f, 5.f, 72.f, 0.f)
							[
								MakeChristmasButton()
							]
							+ SOverlay::Slot()
							.HAlign(HAlign_Right)
							.VAlign(VAlign_Top)
							.Padding(0.f, 5.f, 38.f, 0.f)
							[
								MakeLanguageButton()
							]
							+ SOverlay::Slot()
							.HAlign(HAlign_Right)
							.VAlign(VAlign_Top)
							.Padding(0.f, 3.f, 8.f, 0.f)
							[
								MakeWindowCloseButton()
							]
						]
					]
					]
					+ SOverlay::Slot()
					[
						MakeFrontLayer()
					]
				]
			]
		]
	];
}

float SPTMenu::GetIrisHeight() const
{
	// ring: she stands below the ring, there is less room
	return Layout == EPTMenuLayout::Ring ? FMath::Min(GIrisHeight, 220.f) : GIrisHeight;
}

FVector2D SPTMenu::GetIrisOffset() const
{
	// from the middle of the screen: left of the window, next to the edge bar, or at the bottom below the ring
	const float Height = GetIrisHeight();
	const float Half = SPTIris::WidthFor(Height) * 0.5f;
	if (Layout == EPTMenuLayout::Window) return WindowOffset + FVector2D(-WindowWidth * 0.5f - 6.f - Half, WindowHeight * 0.5f - Height * 0.5f);
	const FVector2D Screen = GetScreenSize();
	const float Bottom = Screen.Y * 0.5f - Height * 0.5f;
	if (Layout == EPTMenuLayout::Ring) return FVector2D(0.f, Bottom);
	const float Side = Screen.X * 0.5f - GetEdgeWidth() - 6.f - Half;
	return FVector2D(bEdgeRight ? Side : -Side, Bottom);
}

FVector2D SPTMenu::GetScreenSize() const
{
	const FVector2D Size = GetPaintSpaceGeometry().GetLocalSize();
	return Size.X > 100.f && Size.Y > 100.f ? Size : FVector2D(1920.f, 1080.f); // not drawn yet
}

FReply SPTMenu::OnLogoClicked()
{
	// 5 clicks, each within 1 s of the one before
	const double Now = FPlatformTime::Seconds();
	LogoClicks = Now - LastLogoClick <= 1.0 ? LogoClicks + 1 : 1;
	LastLogoClick = Now;
	if (LogoClicks >= 5)
	{
		LogoClicks = 0;
		// Shift held on the 5th click always brings the rose (only told in the Iris panel, after it was found)
		const bool bForceRose = FSlateApplication::Get().GetModifierKeys().IsShiftDown();
		// 20 % rose, 80 % doggo; once the rose was found (until the game is closed) always the doggo
		if (Rose.IsValid() && (bForceRose || (!GRoseFound && FMath::FRand() < 0.2f)))
		{
			GRoseFound = true;
			GRoseLookOff = false; // a new rose brings everything back
			GIrisHidden = false;
			if (APTSubsystem* S = Sub()) S->UnlockIris(); // from now on she also shows up in the game (saved)
			GLastIrisWave = FPlatformTime::Seconds();
			TWeakPtr<SImage> WeakLogo = LogoImage;
			TWeakPtr<SPTRose> WeakBack = RoseBack;
			TWeakPtr<SPTIris> WeakIris = Iris;
			Rose->Bloom([WeakLogo, WeakBack, WeakIris]()
			{
				if (TSharedPtr<SPTIris> I = WeakIris.Pin()) { I->Show(true); I->Wave(); } // waves right after her entrance
				if (TSharedPtr<SPTRose> B = WeakBack.Pin()) B->ShowAsBackdrop();
				if (TSharedPtr<SImage> L = WeakLogo.Pin()) L->SetImage(Icon(TEXT("rose_logo")));
			});
		}
		else if (Doggo.IsValid() && !(Rose.IsValid() && Rose->IsBlooming())) Doggo->Play(Sub() ? Sub()->GetWorld() : nullptr);
	}
	return FReply::Unhandled(); // the window still gets the click (focus, drag) like before
}

FReply SPTMenu::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (APTSubsystem* S = Sub())
	{
		const FKey Key = InKeyEvent.GetKey();
		if (Key == EKeys::Escape || S->IsBindingFor(PTBind::Menu, FPTKeyCombo(Key, InKeyEvent.GetModifierKeys())))
		{
			S->RequestCloseMenu();
		}
	}
	return FReply::Handled();
}

TSharedRef<SWidget> SPTMenu::MakeKeyRow(int32 Index, const FText& Label)
{
	return SNew(SBox)
		.Padding(FMargin(0.f, 3.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(21.f, 0.f, 8.f, 0.f)
			[
				FitText(SNew(STextBlock).Text(Label).Font(Font(FontSize::Body)).ColorAndOpacity(FSlateColor(TextNormal)), HAlign_Left)
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox).WidthOverride(150.f).HeightOverride(30.f)
				[
					SNew(SBorder)
					.BorderImage(ControlFrame())
					.Padding(1.f)
					.BorderBackgroundColor_Lambda([this, Index]() { const APTSubsystem* S = Sub(); return FSlateColor(S && S->IsCapturingKey(Index) ? GetAccent() : ControlOutline); })
					[
						SNew(SButton)
						.ButtonStyle(&DarkButton())
						.ContentPadding(FMargin(6.f, 0.f)) // the style's padding cut the key name off at the bottom
						.HAlign(HAlign_Center)
						.VAlign(VAlign_Center)
						.OnClicked_Lambda([this, Index]()
						{
							if (APTSubsystem* S = Sub()) S->ToggleKeyCapture(Index);
							return FReply::Handled().SetUserFocus(SharedThis(this), EFocusCause::SetDirectly);
						})
						[
							FitText(SNew(STextBlock) // combinations can be long
							.Font(Font(FontSize::Body, true))
							.ColorAndOpacity_Lambda([this, Index]() { const APTSubsystem* S = Sub(); return FSlateColor(S && S->IsCapturingKey(Index) ? GetAccent() : TextTitle); })
							.Text_Lambda([this, Index]() { const APTSubsystem* S = Sub(); return S ? S->GetKeyButtonText(Index) : FText::GetEmpty(); }))
						]
					]
				]
			]
			]
			// "Y is already used by ..." under the row, for a few seconds
			+ SVerticalBox::Slot().AutoHeight().Padding(21.f, 3.f, 0.f, 0.f)
			[
				SNew(STextBlock)
				.Font(Font(FontSize::Small)).ColorAndOpacity(FSlateColor(Warning))
				.WrapTextAt(330.f)
				.Visibility_Lambda([this, Index]() { const APTSubsystem* S = Sub(); return S && !S->GetKeyMessage(Index).IsEmpty() ? EVisibility::Visible : EVisibility::Collapsed; })
				.Text_Lambda([this, Index]() { const APTSubsystem* S = Sub(); return S ? S->GetKeyMessage(Index) : FText::GetEmpty(); })
			]
		];
}

FReply SPTMenu::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	FReply Reply = FReply::Handled().SetUserFocus(SharedThis(this), EFocusCause::Mouse);
	const bool bInfoWasOpen = InfoOpenId != INDEX_NONE;
	CloseInfoPopup(); // a click next to the controls closes the help popup
	// the time bar lies under the menu: a click on it (outside the window) opens the playtime popup
	// (ring / edge bar: only clicks on the menu itself come here, see OnBackdropClicked)
	if (Layout == EPTMenuLayout::Window && MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton
		&& !IsOnWindow(MouseEvent.GetScreenSpacePosition()))
	{
		if (APTSubsystem* S = Sub())
		{
			if (S->HandleTimeBarClick(MouseEvent.GetScreenSpacePosition())) return Reply;
		}
	}
	// the dev tools window lies above the menu window: drag it first
	if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton && bDevWindowOpen && DevWindow.IsValid()
		&& DevWindow->GetPaintSpaceGeometry().IsUnderLocation(MouseEvent.GetScreenSpacePosition()))
	{
		bDraggingDev = true;
		Reply.CaptureMouse(SharedThis(this));
		return Reply;
	}
	if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton) ClosePanelOnOutsideClick(MouseEvent.GetScreenSpacePosition(), bInfoWasOpen);
	// clicks that no control used land here: drag the window if they are on it (the other layouts stay where they are)
	if (Layout == EPTMenuLayout::Window && MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton && IsOnWindow(MouseEvent.GetScreenSpacePosition()))
	{
		bDragging = true;
		Reply.CaptureMouse(SharedThis(this));
	}
	return Reply;
}

void SPTMenu::ClosePanelOnOutsideClick(const FVector2D& ScreenPosition, bool bInfoWasOpen)
{
	if (Layout != EPTMenuLayout::Ring || bInfoWasOpen) return; // the click has closed the help popup, the panel stays
	for (const FPTMenuPanel& Panel : SidePanels)
	{
		if (!Panel.IsOpen()) continue;
		if (Panel.Widget.IsValid() && Panel.Widget->GetPaintSpaceGeometry().IsUnderLocation(ScreenPosition)) return;
		CloseSidePanels();
		RefreshStateVisuals();
		return;
	}
}

FReply SPTMenu::OnBackdropClicked(const FPointerEvent& MouseEvent)
{
	const bool bInfoWasOpen = InfoOpenId != INDEX_NONE;
	CloseInfoPopup();
	// the time bar lies below the backdrop
	if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		if (APTSubsystem* S = Sub()) S->HandleTimeBarClick(MouseEvent.GetScreenSpacePosition());
		ClosePanelOnOutsideClick(MouseEvent.GetScreenSpacePosition(), bInfoWasOpen);
	}
	return FReply::Handled().SetUserFocus(SharedThis(this), EFocusCause::Mouse); // the menu keeps the keyboard (Esc)
}

FReply SPTMenu::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (bDraggingDev && HasMouseCapture())
	{
		DevOffset += MouseEvent.GetCursorDelta() / FMath::Max(MyGeometry.Scale, 0.01f);
		return FReply::Handled();
	}
	if (bDragging && HasMouseCapture())
	{
		const float Scale = FMath::Max(MyGeometry.Scale, 0.01f);
		WindowOffset += MouseEvent.GetCursorDelta() / Scale;
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

FReply SPTMenu::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (bDraggingDev)
	{
		bDraggingDev = false;
		return FReply::Handled().ReleaseMouseCapture();
	}
	if (bDragging)
	{
		bDragging = false;
		if (APTSubsystem* S = Sub())
		{
			S->GetSettings().WindowOffset = WindowOffset;
			S->SaveSettings();
		}
		return FReply::Handled().ReleaseMouseCapture();
	}
	return FReply::Handled();
}

void SPTMenu::SetActiveTab(int32 Index)
{
	if (Index != ActiveTab)
	{
		PageFade = 0.f; // the new page fades and slides in
		StartAnim();
	}
	// the Iris button goes back to the page it came from
	if (Index == 9 && ActiveTab != 9) IrisReturnTab = ActiveTab;
	// leaving the Iris page ends "Place on screen"
	if (ActiveTab == 9 && Index != 9)
		if (APTSubsystem* S = Sub()) if (SPTIrisBuddy* B = S->GetIrisBuddy()) B->SetPlacing(false);
	if (Index != ActiveTab && (Index == ActivePage || ActiveTab == ActivePage))
	{
		// the Active page shares the side panels of the other pages: none stays open across the change (language: any page)
		const bool bLanguage = bLanguagePanelOpen;
		CloseSidePanels();
		bLanguagePanelOpen = bLanguage;
		if (Index == ActivePage)
		{
			ActiveReturnTab = ActiveTab;
			bActiveDirty = true;
		}
	}
	if (Index == QuickTab && ActiveTab != QuickTab) bQuickUsedDirty = true; // "most used" is sorted when the page opens
	ActiveTab = Index;
	CloseInfoPopup();
	OnPageShown();
	if (APTSubsystem* S = Sub())
	{
		S->GetSettings().LastTab = Index;
		S->SaveSettings();
	}
}

FLinearColor SPTMenu::GetAccent() const
{
	return PTTheme::Readable(GetPickedAccent());
}

FLinearColor SPTMenu::GetPickedAccent() const
{
	const APTSubsystem* S = Subsystem.Get();
	return S ? const_cast<APTSubsystem*>(S)->GetSettings().Accent : DefaultAccent;
}

// ------------------------------------------------------------------ building blocks

const TArray<FPTMenuTab>& SPTMenu::GetTabs()
{
	// order on screen; Page = index of the page in the switcher (saved as lastTab, never changes)
	static const TArray<FPTMenuTab> Tabs = {
		{ QuickTab, TEXT("star") }, { 0, TEXT("movement") }, { 7, TEXT("teleport") }, { 1, TEXT("factory") }, { 2, TEXT("research") },
		{ 3, TEXT("items") }, { 4, TEXT("world") }, { 8, TEXT("display") }, { 5, TEXT("chat") }, { SkinsPage, TEXT("skins") }, { 6, TEXT("settings") } };
	return Tabs;
}

FText SPTMenu::ShortPageName(int32 Page)
{
	switch (Page)
	{
	case 0: return LOCTEXT("ShortMovement", "Movement");
	case 8: return LOCTEXT("ShortDisplay", "Display");
	case QuickTab: return LOCTEXT("ActivePageQuick", "Quick");
	case ActivePage: return LOCTEXT("ShortActive", "Switched on");
	default: return PageName(Page);
	}
}

TSharedRef<SWidget> SPTMenu::MakeSidebar()
{
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	for (const FPTMenuTab& Tab : GetTabs())
	{
		if (Tab.Page == 6) Box->AddSlot().FillHeight(1.f)[SNew(SSpacer)]; // settings at the bottom
		const FText Tooltip = Tab.Page == QuickTab ? LOCTEXT("TabQuick", "Quick (favorite switches)") : PageName(Tab.Page);
		Box->AddSlot().AutoHeight()[MakeTabButton(Tab.Page, Tab.Icon, Tooltip)];
	}

	return SNew(SBox)
		.WidthOverride(96.f)
		[
			SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(SidebarBg)).Padding(0.f)
			[
				Box
			]
		];
}

TSharedRef<SWidget> SPTMenu::MakeTabButton(int32 Index, const FString& IconName, const FText& Tooltip)
{
	// edge bar: a smaller icon with the name below it and a strip in the menu color at the outer side
	const bool bNamed = Layout == EPTMenuLayout::Edge;
	const float IconSize = bNamed ? 26.f : 40.f;
	TSharedPtr<SBorder> Box;
	TSharedPtr<SImage> Image;
	TSharedPtr<SButton> Button;
	TSharedPtr<STextBlock> Name;
	TSharedPtr<SImage> Strip;
	// menu theme, edge bar: a picture for a closed and one for the open tab; without them the strip shows the open one
	const bool bTabArt = bNamed && PTTheme::Art(TEXT("tabon"));
	TSharedRef<SWidget> OnArt = bTabArt ? MakeThemeArt(TEXT("tabon"), true, bEdgeRight) : SNullWidget::NullWidget;
	TSharedRef<SVerticalBox> Face = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
		[
			SAssignNew(Image, SImage)
			.Image(Icon(IconName))
			.DesiredSizeOverride(FVector2D(IconSize, IconSize))
		];
	if (bNamed)
	{
		Face->AddSlot().AutoHeight().Padding(3.f, 4.f, 3.f, 0.f)
		[
			FitText(SAssignNew(Name, STextBlock).Text(ShortPageName(Index)).Font(Font(FontSize::Tiny, true)))
		];
	}
	TSharedRef<SWidget> Result = SAssignNew(Button, SButton)
		.ButtonStyle(&FlatButton())
		.Visibility_Lambda([this, Index]() { return Index != SkinsPage || bHasSkins ? EVisibility::Visible : EVisibility::Collapsed; })
		.ToolTipText(Tooltip.IsEmpty() ? TAttribute<FText>() : TAttribute<FText>(Tooltip))
		.OnClicked_Lambda([this, Index]()
		{
			SetActiveTab(Index);
			if (bEdgeCollapsed) SetEdgeCollapsed(false); // only the icons were shown: the page opens
			return FReply::Handled();
		})
		// hover: start the animation, it follows IsHovered() until it has arrived
		.OnHovered_Lambda([this]() { StartAnim(); })
		.OnUnhovered_Lambda([this]() { StartAnim(); })
		[
			SAssignNew(Box, SBorder)
			.BorderImage(White())
			.Padding(0.f)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()
				[
					bTabArt && PTTheme::Art(TEXT("taboff")) ? MakeThemeArt(TEXT("taboff"), true, bEdgeRight) : SNullWidget::NullWidget
				]
				+ SOverlay::Slot()
				[
					OnArt
				]
				+ SOverlay::Slot()
				[
					SNew(SBox)
					.HeightOverride_Lambda([this, bTabArt, bNamed]() { return FOptionalSize(bTabArt ? 68.f : bNamed ? 64.f : bHasSkins ? 55.f : 62.f); }) // + 4 px button padding: 10 tabs in the 660 px window, 11 with Skins
					.HAlign(bNamed ? HAlign_Fill : HAlign_Center)
					.VAlign(VAlign_Center)
					[
						Face
					]
				]
				+ SOverlay::Slot().HAlign(bEdgeRight ? HAlign_Right : HAlign_Left)
				[
					SAssignNew(Strip, SImage).Image(White()).DesiredSizeOverride(FVector2D(3.f, 1.f))
					.Visibility((bNamed && !bTabArt) || (!bNamed && PTTheme::Active()) ? EVisibility::HitTestInvisible : EVisibility::Collapsed)
				]
			]
		];
	// colors and size come from the tab animation (TickAnim), not from bindings
	Image->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
	FTabAnim& Tab = TabAnims.AddDefaulted_GetRef();
	Tab.Index = Index;
	Tab.Button = Button;
	Tab.Box = Box;
	Tab.Image = Image;
	Tab.Name = Name;
	Tab.Strip = Strip;
	if (bTabArt) Tab.OnArt = OnArt;
	Tab.Selected = ActiveTab == Index ? 1.f : 0.f;
	ApplyTabVisual(Tab);
	if (PTTheme::Active())
	{
		// icon and name follow the menu color too
		const int32 Slot = TabAnims.Num() - 1;
		AddStateVisual([]() { return false; }, [this, Slot](bool, const FLinearColor&) { if (TabAnims.IsValidIndex(Slot)) ApplyTabVisual(TabAnims[Slot]); });
	}
	if (bNamed || PTTheme::Active())
	{
		// the strip follows the menu color
		TWeakPtr<SImage> WeakStrip = Strip;
		AddStateVisual([]() { return false; }, [WeakStrip](bool, const FLinearColor& Accent)
		{
			if (TSharedPtr<SImage> S = WeakStrip.Pin()) S->SetColorAndOpacity(FSlateColor(Accent));
		});
	}
	return Result;
}

// ------------------------------------------------------------------ animations

namespace
{
	// times in seconds: short, so the menu still feels instant
	constexpr float PageFadeTime = 0.16f;
	constexpr float TabSelectTime = 0.12f;
	constexpr float HoverInTime = 0.08f;
	constexpr float HoverOutTime = 0.18f;
	float EaseOut(float T) { T = 1.f - FMath::Clamp(T, 0.f, 1.f); return 1.f - T * T * T; }
	/** moves Value toward Target by DeltaTime / Time; true while it has not arrived */
	bool StepToward(float& Value, float Target, float DeltaTime, float Time)
	{
		Value = FMath::FInterpConstantTo(Value, Target, DeltaTime, 1.f / Time);
		return Value != Target;
	}
}

void SPTMenu::ApplyTabVisual(const FTabAnim& Tab) const
{
	const float Sel = EaseOut(Tab.Selected);
	const float Hov = EaseOut(Tab.Hover);
	if (PTTheme::Active())
	{
		const bool bOnAccent = IsRailInAccent();
		const FLinearColor Accent = GetAccent();
		const float LightT = FMath::Max(Sel, Hov * 0.65f);
		const FLinearColor Lit = FMath::Lerp(PTTheme::RailText(Accent, false, bOnAccent), PTTheme::RailText(Accent, true, bOnAccent), LightT);
		const FLinearColor Face = FMath::Lerp(Lit, PTTheme::RailSelected(Accent), Sel);
		const TSharedPtr<SWidget> On = Tab.OnArt.Pin();
		if (On.IsValid()) On->SetRenderOpacity(Sel);
		if (TSharedPtr<SBorder> B = Tab.Box.Pin())
		{
			// the picture of the open tab brings its own background
			const FLinearColor Back = SidebarSelected.CopyWithNewOpacity(On.IsValid() ? Hov * 0.15f : FMath::Max(Sel, Hov * 0.15f));
			B->SetBorderBackgroundColor(FSlateColor(Back));
		}
		if (TSharedPtr<SImage> I = Tab.Image.Pin())
		{
			I->SetColorAndOpacity(FSlateColor(Face));
			if (Hov > 0.f) I->SetRenderTransform(FSlateRenderTransform(1.f + 0.08f * Hov));
			else I->SetRenderTransform(TOptional<FSlateRenderTransform>());
		}
		if (TSharedPtr<STextBlock> T = Tab.Name.Pin()) T->SetColorAndOpacity(FSlateColor(Face));
		if (TSharedPtr<SImage> S = Tab.Strip.Pin()) S->SetRenderOpacity(Sel);
		return;
	}
	// background: selected tab a bit lighter, hovered tab halfway there
	const float BackT = FMath::Max(Sel, Hov * 0.5f);
	if (TSharedPtr<SBorder> B = Tab.Box.Pin())
		B->SetBorderBackgroundColor(FSlateColor(FMath::Lerp(SidebarBg, SidebarSelected, BackT)));
	if (TSharedPtr<SImage> I = Tab.Image.Pin())
	{
		// icon: gray -> white (hover brightens it most of the way), grows by 8 % on hover
		const float IconT = FMath::Max(Sel, Hov * 0.65f);
		I->SetColorAndOpacity(FSlateColor(FMath::Lerp(Hex(90, 90, 90), FLinearColor::White, IconT)));
		if (Hov > 0.f) I->SetRenderTransform(FSlateRenderTransform(1.f + 0.08f * Hov));
		else I->SetRenderTransform(TOptional<FSlateRenderTransform>());
	}
	if (TSharedPtr<STextBlock> T = Tab.Name.Pin())
		T->SetColorAndOpacity(FSlateColor(FMath::Lerp(TextMuted, TextTitle, FMath::Max(Sel, Hov * 0.65f))));
	if (TSharedPtr<SImage> S = Tab.Strip.Pin()) S->SetRenderOpacity(Sel);
}

void SPTMenu::TickAnim(float DeltaTime)
{
	DeltaTime = FMath::Min(DeltaTime, 0.05f); // a hitch must not skip the whole animation
	bool bRunning = false;
	for (FTabAnim& Tab : TabAnims)
	{
		const TSharedPtr<SButton> Button = Tab.Button.Pin();
		const float HoverTarget = Button.IsValid() && Button->IsHovered() ? 1.f : 0.f;
		const float SelTarget = ActiveTab == Tab.Index ? 1.f : 0.f;
		if (Tab.Hover == HoverTarget && Tab.Selected == SelTarget) continue;
		bool bTab = StepToward(Tab.Hover, HoverTarget, DeltaTime, HoverTarget > Tab.Hover ? HoverInTime : HoverOutTime);
		bTab |= StepToward(Tab.Selected, SelTarget, DeltaTime, TabSelectTime);
		bRunning |= bTab;
		ApplyTabVisual(Tab);
	}
	if (PageFade < 1.f && Pages.IsValid())
	{
		PageFade = FMath::Min(1.f, PageFade + DeltaTime / PageFadeTime);
		if (PageFade < 1.f)
		{
			const float T = EaseOut(PageFade);
			Pages->SetRenderOpacity(T);
			Pages->SetRenderTransform(FSlateRenderTransform(FVector2D(0.f, 10.f * (1.f - T)))); // rises 10 px into place
			bRunning = true;
		}
		else
		{
			Pages->SetRenderOpacity(1.f);
			Pages->SetRenderTransform(TOptional<FSlateRenderTransform>());
		}
	}
	bAnimating = bRunning;
}

void SPTMenu::FinishAnims()
{
	for (FTabAnim& Tab : TabAnims)
	{
		Tab.Hover = 0.f;
		Tab.Selected = ActiveTab == Tab.Index ? 1.f : 0.f;
		ApplyTabVisual(Tab);
	}
	PageFade = 1.f;
	if (Pages.IsValid())
	{
		Pages->SetRenderOpacity(1.f);
		Pages->SetRenderTransform(TOptional<FSlateRenderTransform>());
	}
	bAnimating = false;
}

TSharedRef<SWidget> SPTMenu::MakeGroup(const FText& Title, TSharedRef<SWidget> Content, TSharedPtr<SWidget> HeaderExtra)
{
	// help texts made for this card's content: shown in a popup by the "i" button in the title line
	TSharedPtr<SWidget> InfoButton;
	if (PendingInfoTexts.Num() > 0)
	{
		FString Body;
		for (const FText& T : PendingInfoTexts)
		{
			if (!Body.IsEmpty()) Body += TEXT("\n");
			Body += T.ToString();
		}
		PendingInfoTexts.Reset();
		InfoButton = MakeInfoButton(Title, FText::FromString(Body));
	}

	// Active page: the switches in this card belong to it
	if (PendingSwitches.Num() > 0) ClaimSwitches(*Content, Title, NextActiveCard++);

	// edge bar: the cards have no frame, their titles are in the menu color (purple while the host forbids the option)
	TSharedRef<STextBlock> TitleText = SNew(STextBlock).Text(Title).Font(Font(FontSize::Body, true)).ColorAndOpacity(FSlateColor(TextTitle));
	uint8 TitlePerm = 0;
	if (Layout == EPTMenuLayout::Edge && !FindPerm(Title, TitlePerm)) TrackAccent(TitleText);
	else PermTint(TitleText, Title, TextTitle);

	return MakeCardFrame(
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Section)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					MakeThemeGlyph()
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					TitleText
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f, 0.f, 0.f)
				[
					HeaderExtra.IsValid() ? HeaderExtra.ToSharedRef() : SNullWidget::NullWidget
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f, 0.f, 0.f)
				[
					InfoButton.IsValid() ? InfoButton.ToSharedRef() : SNullWidget::NullWidget
				]
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				Content
			]);
}

TSharedRef<SWidget> SPTMenu::MakeCardFrame(TSharedRef<SWidget> Body)
{
	if (Layout == EPTMenuLayout::Edge)
	{
		// one below the other in the bar: only a line between them
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)[Body]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(GroupOutline)).Padding(0.f)
				[
					SNew(SBox).HeightOverride(1.f)
				]
			];
	}
	if (PTTheme::Active())
	{
		return SNew(SBorder).BorderImage(CardBox()).BorderBackgroundColor_Lambda([]() { return CardColor(GroupOutline); }).Padding(1.f)
		[
			SNew(SBorder).BorderImage(CardBox()).BorderBackgroundColor_Lambda([]() { return CardColor(GroupBg); }).Padding(0.f)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[MakeThemePattern(true)]
				+ SOverlay::Slot().Padding(-1.f)[MakeThemeCardDeco()]
				+ SOverlay::Slot().Padding(FMargin(14.f, 8.f, 14.f, 12.f))[Body]
			]
		];
	}
	return SNew(SBorder).BorderImage(CardBox()).BorderBackgroundColor_Lambda([]() { return CardColor(GroupOutline); }).Padding(1.f)
	[
		SNew(SBorder).BorderImage(CardBox()).BorderBackgroundColor_Lambda([]() { return CardColor(GroupBg); }).Padding(FMargin(14.f, 8.f, 14.f, 12.f))
		[
			Body
		]
	];
}

float SPTMenu::GetCardOpacity()
{
	return 1.f - GCardSeeThrough;
}

TSharedRef<SWidget> SPTMenu::MakeRingCard(TSharedRef<SWidget> Card, bool bLeft)
{
	// ring: a line in the menu color at the side of the ring (gone while a panel is open in the middle, and with see-through
	// cards, where it would shine through the whole card). A collapsed card (Rose) leaves an empty border without height; the
	// border itself must not be collapsed with it: Slate would not ask the card for its visibility any more
	return SNew(SBorder).BorderImage(CardBox())
		.BorderBackgroundColor_Lambda([this]() { return FSlateColor(bPanelOpen || GCardSeeThrough > 0.f ? FLinearColor::Transparent : GetAccent()); })
		.Padding(bLeft ? FMargin(0.f, 0.f, 3.f, 0.f) : FMargin(3.f, 0.f, 0.f, 0.f))
		.Visibility(EVisibility::SelfHitTestInvisible)
		[
			Card
		];
}

bool SPTMenu::CanFavoriteToggle(const FString& Key)
{
	// where a bar or window sits and how it is turned: only useful next to its other settings
	if (Key.EndsWith(TEXT("Lock")) || Key.EndsWith(TEXT("Vertical"))) return false;
	return !(Key.StartsWith(TEXT("FavBar")) || Key.StartsWith(TEXT("FlyBar")) || Key.StartsWith(TEXT("TpBar")) || Key.StartsWith(TEXT("QuickBar")));
}

TSharedRef<SWidget> SPTMenu::MakeToggle(const FText& Label, TFunction<bool()> Getter, TFunction<void(bool)> Setter, const FText& Tooltip, TSharedPtr<STextBlock>* OutLabel)
{
	TSharedRef<SWidget> Button = MakeToggleButton(Label, Getter, Setter, Tooltip, OutLabel);
	// favorite switches (2.0.1): known by the LOCTEXT key of the label, so the star works in every language
	const TOptional<FString> KeyOpt = FTextInspector::GetKey(Label);
	APTSubsystem* S = Sub();
	if (!S || !KeyOpt.IsSet() || KeyOpt.GetValue().IsEmpty() || !CanFavoriteToggle(KeyOpt.GetValue())) return NoteSwitch(Button, Label, Getter, Setter, Tooltip);
	const FString Key = KeyOpt.GetValue();
	FPTToggleEntry Entry;
	Entry.Label = Label;
	Entry.Tooltip = Tooltip;
	Entry.Get = Getter;
	Entry.Set = Setter;
	Entry.Page = BuildingPage;
	Entry.Owner = SharedThis(this);
	S->RegisterToggle(Key, MoveTemp(Entry));

	// star at the right: shown while the row is hovered or the switch is a favorite (space kept, nothing moves)
	struct FStarState { bool bHover = false; bool bFavorite = false; };
	const TSharedRef<FStarState> State = MakeShared<FStarState>();
	TSharedPtr<SButton> StarButton;
	TSharedPtr<SImage> StarImage;
	TSharedPtr<SBorder> Row;
	SAssignNew(Row, SBorder)
	.BorderImage(FCoreStyle::Get().GetBrush("NoBorder"))
	.Padding(0.f)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f)
		[
			Button
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SAssignNew(StarButton, SButton)
			.ButtonStyle(&FlatButton())
			.IsFocusable(false)
			.ContentPadding(FMargin(3.f, 2.f))
			.ToolTipText(LOCTEXT("ToggleStarTip", "Favorite: on the Quick page and the quick bar"))
			.Visibility(EVisibility::Hidden)
			.OnClicked_Lambda([this, Key]()
			{
				if (APTSubsystem* Sx = Sub()) Sx->ToggleFavoriteToggle(Key);
				RefreshStateVisuals();
				return FReply::Handled();
			})
			[
				SAssignNew(StarImage, SImage)
				.Image(Icon(TEXT("star_outline")))
				.DesiredSizeOverride(FVector2D(14.f, 14.f))
				.ColorAndOpacity(FSlateColor(TextDim))
			]
		]
	];
	TWeakPtr<SButton> WeakStar = StarButton;
	TWeakPtr<SImage> WeakImage = StarImage;
	auto ShowStar = [WeakStar, WeakImage, State]()
	{
		if (TSharedPtr<SButton> B = WeakStar.Pin()) B->SetVisibility(State->bHover || State->bFavorite ? EVisibility::Visible : EVisibility::Hidden);
		if (TSharedPtr<SImage> I = WeakImage.Pin())
		{
			I->SetImage(Icon(State->bFavorite ? TEXT("star") : TEXT("star_outline")));
			I->SetColorAndOpacity(FSlateColor(State->bFavorite ? FavoriteGold : TextDim));
		}
	};
	Row->SetOnMouseEnter(FNoReplyPointerEventHandler::CreateLambda([State, ShowStar](const FGeometry&, const FPointerEvent&) { State->bHover = true; ShowStar(); }));
	Row->SetOnMouseLeave(FSimpleNoReplyPointerEventHandler::CreateLambda([State, ShowStar](const FPointerEvent&) { State->bHover = false; ShowStar(); }));
	AddStateVisual([this, Key]() { const APTSubsystem* Sx = Sub(); return Sx && Sx->IsFavoriteToggle(Key); },
		[State, ShowStar](bool bFavorite, const FLinearColor&) { State->bFavorite = bFavorite; ShowStar(); });
	return NoteSwitch(Row.ToSharedRef(), Label, Getter, Setter, Tooltip);
}

TSharedRef<SWidget> SPTMenu::MakeToggleButton(const FText& Label, TFunction<bool()> Getter, TFunction<void(bool)> Setter, const FText& Tooltip, TSharedPtr<STextBlock>* OutLabel)
{
	// no per-frame bindings: the colors are set by RefreshStateVisuals (click, menu shown, 4x per second while open)
	TSharedPtr<SPTSwitchBox> Box;
	TSharedPtr<STextBlock> Text;
	const TOptional<FString> UsageKey = FTextInspector::GetKey(Label);
	uint8 CompatFeature = 0;
	const bool bCompat = FindCompat(Label, CompatFeature);
	TAttribute<FText> TooltipAttr = Tooltip.IsEmpty() ? TAttribute<FText>() : TAttribute<FText>(Tooltip);
	if (bCompat)
	{
		TooltipAttr = TAttribute<FText>::CreateLambda([Tooltip, CompatFeature]()
		{
			return PTCompat::IsOff((EPTCompat)CompatFeature)
				? LOCTEXT("CompatLockedTip", "Turned off to prevent a crash: the game was updated. Check for a Pioneer Toolkit update.")
				: Tooltip;
		});
	}
	TSharedRef<SWidget> Result = SNew(SButton)
		.ButtonStyle(&FlatButton())
		.ToolTipText(TooltipAttr)
		.OnClicked_Lambda([this, Getter, Setter, UsageKey, bCompat, CompatFeature]()
		{
			// game update protection: the switch is locked (red) while its feature is off for this game session
			if (bCompat && PTCompat::IsOff((EPTCompat)CompatFeature)) return FReply::Handled();
			// "most used" on the Quick page and the quick bar (only switches that were registered count)
			if (UsageKey.IsSet()) if (APTSubsystem* S = Sub()) S->CountToggleUse(UsageKey.GetValue());
			Setter(!Getter());
			RefreshStateVisuals();
			return FReply::Handled();
		})
		[
			SNew(SBox)
			.Padding(FMargin(0.f, 4.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, SPTSwitchBox::Gap(10.f), 0.f)
				[
					SAssignNew(Box, SPTSwitchBox).Inner(9.f).Brush(SwitchBox())
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					FitText(SAssignNew(Text, STextBlock)
					.Text(Label)
					.Font(Font(FontSize::Body)), HAlign_Left)
				]
			]
		];
	if (OutLabel) *OutLabel = Text;
	TWeakPtr<SPTSwitchBox> WeakBox = Box;
	TWeakPtr<STextBlock> WeakText = Text;
	uint8 Perm = 0;
	const bool bPerm = FindPerm(Label, Perm);
	AddStateVisual(Getter, [this, WeakBox, WeakText, bPerm, Perm, bCompat, CompatFeature](bool bOn, const FLinearColor& Accent)
	{
		const bool bRed = bCompat && PTCompat::IsOff((EPTCompat)CompatFeature);
		if (TSharedPtr<SPTSwitchBox> B = WeakBox.Pin()) B->SetColor(bRed ? Danger : bOn ? Accent : ControlBg);
		const bool bPurple = (bPerm && IsPermDeniedHere(Perm));
		if (TSharedPtr<STextBlock> T = WeakText.Pin()) T->SetColorAndOpacity(FSlateColor(bRed ? Danger : HostOnlyLabels.Contains(T.Get()) || bPurple ? HostOnly : bOn ? TextTitle : TextNormal));
	});
	if (bCompat)
	{
		// turned off while the menu is open (developer test button): red at once
		AddStateVisual([CompatFeature]() { return PTCompat::IsOff((EPTCompat)CompatFeature); }, [WeakBox, WeakText](bool bOff, const FLinearColor&)
		{
			if (!bOff) return;
			if (TSharedPtr<SPTSwitchBox> B = WeakBox.Pin()) B->SetColor(Danger);
			if (TSharedPtr<STextBlock> T = WeakText.Pin()) T->SetColorAndOpacity(FSlateColor(Danger));
		});
	}
	if (bPerm)
	{
		// the host changes it while the menu is open: color again (the toggle's own visual only reacts to on / off)
		AddStateVisual([this, Perm]() { return IsPermDeniedHere(Perm); }, [this, WeakText, Getter, bCompat, CompatFeature](bool bDenied, const FLinearColor&)
		{
			if (bCompat && PTCompat::IsOff((EPTCompat)CompatFeature)) return; // stays red
			if (TSharedPtr<STextBlock> T = WeakText.Pin()) T->SetColorAndOpacity(FSlateColor(HostOnlyLabels.Contains(T.Get()) || bDenied ? HostOnly : Getter() ? TextTitle : TextNormal));
		});
	}
	return Result;
}

bool SPTMenu::IsMultiplayer() const
{
	const APTSubsystem* S = Sub();
	const UWorld* World = S ? S->GetWorld() : nullptr;
	return World && World->GetNetMode() != NM_Standalone;
}

bool SPTMenu::FindPerm(const FText& Label, uint8& OutPerm) const
{
	if (!IsMultiplayer()) return false;
	const TOptional<FString> Key = FTextInspector::GetKey(Label);
	EPTPerm Perm = EPTPerm::Count;
	if (!Key.IsSet() || !PTPerm::ForMenuKey(Key.GetValue(), Perm)) return false;
	OutPerm = (uint8)Perm;
	return true;
}

bool SPTMenu::IsPermDeniedHere(uint8 Perm) const
{
	const APTSubsystem* S = Sub();
	return S && S->IsPermDenied((EPTPerm)Perm);
}

TSharedRef<STextBlock> SPTMenu::PermTint(TSharedRef<STextBlock> Text, const FText& Label, const FLinearColor& Normal)
{
	TWeakPtr<STextBlock> WeakText = Text;
	uint8 Feature = 0;
	const bool bCompat = FindCompat(Label, Feature);
	uint8 Perm = 0;
	if (FindPerm(Label, Perm))
	{
		AddStateVisual([this, Perm]() { return IsPermDeniedHere(Perm); }, [WeakText, Normal, bCompat, Feature](bool bDenied, const FLinearColor&)
		{
			if (bCompat && PTCompat::IsOff((EPTCompat)Feature)) return; // red wins
			if (TSharedPtr<STextBlock> T = WeakText.Pin()) T->SetColorAndOpacity(FSlateColor(bDenied ? HostOnly : Normal));
		});
	}
	if (bCompat)
	{
		// game update protection: red while the feature is off (card titles like Weather, button rows)
		AddStateVisual([Feature]() { return PTCompat::IsOff((EPTCompat)Feature); }, [WeakText](bool bOff, const FLinearColor&)
		{
			if (bOff) if (TSharedPtr<STextBlock> T = WeakText.Pin()) T->SetColorAndOpacity(FSlateColor(Danger));
		});
	}
	return Text;
}

bool SPTMenu::FindCompat(const FText& Label, uint8& OutFeature) const
{
	const TOptional<FString> Key = FTextInspector::GetKey(Label);
	EPTCompat Feature = EPTCompat::Count;
	if (!Key.IsSet() || !PTCompat::ForMenuKey(Key.GetValue(), Feature)) return false;
	OutFeature = (uint8)Feature;
	return true;
}

TSharedRef<SWidget> SPTMenu::MakeCompatBar()
{
	// a red line at the very bottom (below the host line) while the game update protection turned something off
	return SNew(SVerticalBox)
		.Visibility_Lambda([]() { return PTCompat::AnyOff() ? EVisibility::Visible : EVisibility::Collapsed; })
		+ SVerticalBox::Slot().AutoHeight().Padding(24.f, 0.f)
		[
			SNew(SBorder).BorderImage(White()).Padding(0.f).BorderBackgroundColor(FSlateColor(GroupOutline))
			[
				SNew(SBox).HeightOverride(1.f)
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(24.f, 5.f, 24.f, 6.f)
		[
			SNew(SHorizontalBox)
			.ToolTipText_Lambda([]()
			{
				return FText::Format(LOCTEXT("CompatTip", "Turned off for this game session:\n{0}"), PTCompat::OffList());
			})
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
			[
				SNew(SBorder).BorderImage(White()).Padding(0.f).BorderBackgroundColor(FSlateColor(Danger))
				[
					SNew(SBox).WidthOverride(9.f).HeightOverride(9.f)
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text_Lambda([]()
				{
					return PTCompat::IsGameUpdated()
						? LOCTEXT("CompatBarUpdated", "The game was updated: options in red are turned off to prevent crashes. Check for a Pioneer Toolkit update.")
						: LOCTEXT("CompatBarChanged", "The game has changed: options in red are turned off to prevent crashes. Check for a Pioneer Toolkit update.");
				})
				.Font(Font(FontSize::Body)).ColorAndOpacity(FSlateColor(Danger)).AutoWrapText(true)
			]
		];
}

void SPTMenu::MarkHostOnly(const TSharedPtr<STextBlock>& Label)
{
	if (!Label.IsValid() || !IsMultiplayer()) return;
	HostOnlyLabels.Add(Label.Get());
	Label->SetColorAndOpacity(FSlateColor(HostOnly));
}

TSharedRef<SWidget> SPTMenu::MakeHostOnlyBar()
{
	// multiplayer: a line at the bottom of the window that says what the purple options are
	// (texts by lambda: a server admin can log in while playing, the server state arrives a moment after joining)
	auto Hint = [this]()
	{
		const APTSubsystem* S = Sub();
		const bool bClient = S && S->IsJoinedClient();
		const APTServerState* State = S ? APTServerState::Get(S) : nullptr;
		const bool bDedicated = bClient && State && State->bDedicatedServer;
		if (bDedicated && S->IsLocalServerAdmin())
			return LOCTEXT("HostOnlyBarAdmin", "You are a server admin: everything works for you. Purple options need a host player");
		if (bDedicated)
			return LOCTEXT("HostOnlyBarDedicated2", "Options in purple are turned off by the server admin or need a host player");
		if (bClient)
			return LOCTEXT("HostOnlyBarClient2", "Options in purple are turned off by the host or only work for the host");
		return LOCTEXT("HostOnlyBarHost", "Options in purple only work for you as the host, not for players who joined");
	};
	TSharedRef<SWidget> Buttons = SNew(SHorizontalBox)
		// host / server admin: the admin panel (what joined players may use)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f, 0.f, 0.f)
		[
			SNew(SBox).HeightOverride(24.f).MinDesiredWidth(150.f)
			.Visibility_Lambda([this]() { const APTSubsystem* S = Sub(); return S && S->CanEditPermissions() ? EVisibility::Visible : EVisibility::Collapsed; })
			[
				SNew(SButton)
				.ButtonStyle(&DarkButton())
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				.ContentPadding(FMargin(10.f, 0.f))
				.ToolTipText(LOCTEXT("AdminBtnTip", "Choose what the players who joined may use"))
				.OnClicked_Lambda([this]() { if (APTSubsystem* S = Sub()) S->OpenAdminPanel(); return FReply::Handled(); })
				[
					SNew(STextBlock).Font(Font(FontSize::Body, true)).ColorAndOpacity(FSlateColor(HostOnly))
					.Text(LOCTEXT("AdminBtn", "Player permissions"))
				]
			]
		]
		// host / server admin: what the players did (join, build, toolkit options, refused options)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f, 0.f, 0.f)
		[
			SNew(SBox).HeightOverride(24.f).MinDesiredWidth(110.f)
			.Visibility_Lambda([this]() { const APTSubsystem* S = Sub(); return S && S->CanEditPermissions() ? EVisibility::Visible : EVisibility::Collapsed; })
			[
				SNew(SButton)
				.ButtonStyle(&DarkButton())
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				.ContentPadding(FMargin(10.f, 0.f))
				.ToolTipText(LOCTEXT("ActivityBtnTip", "What the players did: joining, building, toolkit options, refused options"))
				.OnClicked_Lambda([this]()
				{
					APTSubsystem* S = Sub();
					if (!S) return FReply::Handled();
					if (S->IsActivityLogOpen()) S->CloseActivityLog();
					else { CloseSidePanels(); S->OpenActivityLog(); }
					return FReply::Handled();
				})
				[
					SNew(STextBlock).Font(Font(FontSize::Body, true)).ColorAndOpacity(FSlateColor(HostOnly))
					.Text(LOCTEXT("ActivityBtn", "Activity log"))
				]
			]
		];
	// the window has room for text and buttons in one line, the other layouts not
	const bool bOneLine = Layout == EPTMenuLayout::Window;
	return SNew(SVerticalBox)
		.Visibility(IsMultiplayer() ? EVisibility::Visible : EVisibility::Collapsed)
		+ SVerticalBox::Slot().AutoHeight().Padding(24.f, 0.f)
		[
			SNew(SBorder).BorderImage(White()).Padding(0.f).BorderBackgroundColor(FSlateColor(GroupOutline))
			[
				SNew(SBox).HeightOverride(1.f)
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(24.f, 5.f, 24.f, 6.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
			[
				SNew(SBorder).BorderImage(White()).Padding(0.f).BorderBackgroundColor(FSlateColor(HostOnly))
				[
					SNew(SBox).WidthOverride(9.f).HeightOverride(9.f)
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Text_Lambda(Hint).Font(Font(FontSize::Body)).ColorAndOpacity(FSlateColor(HostOnly)).AutoWrapText(true)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				bOneLine ? Buttons : SNullWidget::NullWidget
			]
		]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, bOneLine ? 0.f : 2.f, 0.f, bOneLine ? 0.f : 12.f)
		[
			bOneLine ? SNullWidget::NullWidget : Buttons
		];
}

void SPTMenu::AddStateVisual(TFunction<bool()> IsOn, TFunction<void(bool, const FLinearColor&)> Apply)
{
	FStateVisual& Visual = StateVisuals.AddDefaulted_GetRef();
	Visual.IsOn = MoveTemp(IsOn);
	Visual.Apply = MoveTemp(Apply);
	Visual.bShown = Visual.IsOn ? Visual.IsOn() : false;
	Visual.Accent = GetAccent();
	Visual.Apply(Visual.bShown, Visual.Accent);
}

void SPTMenu::AddAccentOnOff(const TSharedPtr<SBorder>& Box, const TSharedPtr<STextBlock>& Text, TFunction<bool()> IsOn)
{
	// panel / choice button: outline and text in the accent color while on
	TWeakPtr<SBorder> WeakBox = Box;
	TWeakPtr<STextBlock> WeakText = Text;
	AddStateVisual(MoveTemp(IsOn), [WeakBox, WeakText](bool bOn, const FLinearColor& Accent)
	{
		if (TSharedPtr<SBorder> B = WeakBox.Pin()) B->SetBorderBackgroundColor(FSlateColor(bOn ? Accent : ControlOutline));
		if (TSharedPtr<STextBlock> T = WeakText.Pin()) T->SetColorAndOpacity(FSlateColor(bOn ? Accent : TextNormal));
	});
}

TSharedRef<STextBlock> SPTMenu::TrackAccent(TSharedRef<STextBlock> Text)
{
	// text in the accent color: only changes when the menu color is changed
	TWeakPtr<STextBlock> WeakText = Text;
	AddStateVisual([]() { return false; }, [WeakText](bool, const FLinearColor& Accent)
	{
		if (TSharedPtr<STextBlock> T = WeakText.Pin()) T->SetColorAndOpacity(FSlateColor(Accent));
	});
	return Text;
}

void SPTMenu::RefreshStateVisuals()
{
	const FLinearColor Accent = GetAccent();
	for (FStateVisual& Visual : StateVisuals)
	{
		const bool bOn = Visual.IsOn ? Visual.IsOn() : false;
		if (bOn == Visual.bShown && Accent.Equals(Visual.Accent)) continue;
		Visual.bShown = bOn;
		Visual.Accent = Accent;
		Visual.Apply(bOn, Accent);
	}
	UpdateActiveCount();
}

TSharedRef<SWidget> SPTMenu::MakeButton(const FText& Label, TFunction<void()> OnClick)
{
	return SNew(SButton)
		.ButtonStyle(&DarkButton())
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		.ContentPadding(FMargin(4.f, 0.f))
		.OnClicked_Lambda([OnClick]() { OnClick(); return FReply::Handled(); })
		[
			FitText(SNew(STextBlock).Text(Label).Font(Font(FontSize::Body, true)).ColorAndOpacity(FSlateColor(TextNormal)))
		];
}

TSharedRef<SWidget> SPTMenu::MakeTitleButton(const FText& Label, const FText& Tooltip, TFunction<void()> OnClick)
{
	return SNew(SBox).HeightOverride(20.f)
		[
			SNew(SButton)
			.ButtonStyle(&TightButton())
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			.ContentPadding(FMargin(8.f, 0.f))
			.ToolTipText(Tooltip)
			.OnClicked_Lambda([OnClick]() { OnClick(); return FReply::Handled(); })
			[
				SNew(STextBlock).Text(Label).Font(Font(FontSize::Body)).ColorAndOpacity(FSlateColor(TextNormal))
			]
		];
}

TSharedRef<SWidget> SPTMenu::MakeLabeledButton(const FText& Label, const FText& ButtonText, TFunction<void()> OnClick)
{
	return SNew(SBox)
		.Padding(FMargin(0.f, 3.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(21.f, 0.f, 8.f, 0.f)
			[
				FitText(PermTint(SNew(STextBlock).Text(Label).Font(Font(FontSize::Body)).ColorAndOpacity(FSlateColor(TextNormal)), Label, TextNormal), HAlign_Left)
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox).WidthOverride(130.f).HeightOverride(28.f)
				[
					MakeButton(ButtonText, OnClick)
				]
			]
		];
}

TSharedRef<SWidget> SPTMenu::MakeBarSizeSliders(float FPTSettings::* Width, float FPTSettings::* Height)
{
	auto SizeSlider = [this](const FText& Label, float FPTSettings::* Member)
	{
		return MakeSlider(Label, 50.f, 200.f,
			[this, Member]() { APTSubsystem* S = Sub(); return S ? S->GetSettings().*Member * 100.f : 100.f; },
			[this, Member](float V) { if (APTSubsystem* S = Sub()) { S->GetSettings().*Member = FMath::RoundToFloat(V / 5.f) * 5.f / 100.f; S->SaveSettings(); } },
			[](float V) { return FText::FromString(FString::Printf(TEXT("%d %%"), FMath::RoundToInt(V / 5.f) * 5)); });
	};
	// side by side: one row instead of two, the cards stay as short as before
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f)[SizeSlider(LOCTEXT("BarBtnWidth", "Width"), Width)]
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(4.f, 0.f, 0.f, 0.f)[SizeSlider(LOCTEXT("BarBtnHeight", "Height"), Height)];
}

TSharedRef<SWidget> SPTMenu::MakeSlider(const FText& Label, float Min, float Max, TFunction<float()> Getter, TFunction<void(float)> Setter, TFunction<FText(float)> Format)
{
	const float Range = FMath::Max(Max - Min, KINDA_SMALL_NUMBER);
	TFunction<float()> Frac = [Getter, Min, Range]() { return FMath::Clamp((Getter() - Min) / Range, 0.f, 1.f); };

	if (PTTheme::Active())
	{
		// bar and handle of the theme; the row is as high as in the default look
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(21.f, 4.f, 0.f, 2.f)
			[
				PermTint(SNew(STextBlock).Text(Label).Font(Font(FontSize::Body)).ColorAndOpacity(FSlateColor(TextNormal)), Label, TextNormal)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(21.f, 0.f, 0.f, 0.f)
			[
				SNew(SBox)
				.HeightOverride(13.f)
				[
					SNew(SOverlay)
					+ SOverlay::Slot()
					[
						SNew(SPTSliderBar).Value_Lambda([Frac]() { return Frac(); }).Accent_Lambda([this]() { return GetAccent(); })
					]
					+ SOverlay::Slot()
					[
						SNew(SSlider)
						.Style(&InvisibleSlider())
						.MinValue(Min)
						.MaxValue(Max)
						.Value_Lambda([Getter]() { return Getter(); })
						.OnValueChanged_Lambda([Setter](float V) { Setter(V); })
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 4.f)
			[
				SNew(STextBlock)
				.Text_Lambda([Getter, Format]() { return Format(Getter()); })
				.Font(Font(FontSize::Small, true))
				.ColorAndOpacity(FSlateColor(TextTitle))
			];
	}

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(21.f, 4.f, 0.f, 4.f)
		[
			PermTint(SNew(STextBlock).Text(Label).Font(Font(FontSize::Body)).ColorAndOpacity(FSlateColor(TextNormal)), Label, TextNormal)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(21.f, 0.f, 0.f, 0.f)
		[
			SNew(SBox)
			.HeightOverride(9.f)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()
				[
					SNew(SBorder).BorderImage(OutlineBox()).Padding(1.f).BorderBackgroundColor(FSlateColor(ControlOutline))
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(TAttribute<float>::CreateLambda([Frac]() { return FMath::Max(0.0001f, Frac()); }))
						[
							SNew(SBorder).BorderImage(White()).Padding(0.f)
							.BorderBackgroundColor_Lambda([this]() { return FSlateColor(GetAccent()); })
						]
						+ SHorizontalBox::Slot().FillWidth(TAttribute<float>::CreateLambda([Frac]() { return FMath::Max(0.0001f, 1.f - Frac()); }))
						[
							SNew(SBorder).BorderImage(RowBox()).Padding(0.f).BorderBackgroundColor(FSlateColor(ControlBg))
						]
					]
				]
				+ SOverlay::Slot()
				[
					SNew(SSlider)
					.Style(&InvisibleSlider())
					.MinValue(Min)
					.MaxValue(Max)
					.Value_Lambda([Getter]() { return Getter(); })
					.OnValueChanged_Lambda([Setter](float V) { Setter(V); })
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 2.f, 0.f, 4.f)
		[
			SNew(STextBlock)
			.Text_Lambda([Getter, Format]() { return Format(Getter()); })
			.Font(Font(FontSize::Small, true))
			.ColorAndOpacity(FSlateColor(TextTitle))
		];
}

TSharedRef<SWidget> SPTMenu::MakeSearchBox(const FText& Hint, TFunction<void(const FText&)> OnChanged)
{
	// room for the X on the left: keep the style's padding, only widen the left side
	FMargin TextPadding = FCoreStyle::Get().GetWidgetStyle<FEditableTextBoxStyle>("NormalEditableTextBox").Padding;
	TextPadding.Left += 18.f;

	TSharedPtr<SEditableTextBox> Box;
	TSharedRef<SBox> ClearSlot = SNew(SBox).Visibility(EVisibility::Collapsed);
	TWeakPtr<SBox> WeakClear = ClearSlot;
	SAssignNew(Box, SEditableTextBox).Style(&TextBoxStyle())
		.HintText(Hint)
		.Font(Font(FontSize::Body))
		.Padding(TextPadding)
		.BackgroundColor(FSlateColor(ControlBg))
		.ForegroundColor(FSlateColor(TextTitle))
		.OnTextChanged_Lambda([OnChanged, WeakClear](const FText& T)
		{
			// X shown only while there is something to clear (set here, no per-frame binding)
			if (const TSharedPtr<SBox> Clear = WeakClear.Pin())
			{
				Clear->SetVisibility(T.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible);
			}
			if (OnChanged) OnChanged(T);
		});
	TWeakPtr<SEditableTextBox> WeakBox = Box;
	ClearSlot->SetContent(MakeCloseButton([WeakBox]()
	{
		// SetText fires OnTextChanged: filter and X follow by themselves
		if (const TSharedPtr<SEditableTextBox> B = WeakBox.Pin()) B->SetText(FText::GetEmpty());
	}, LOCTEXT("ClearSearch", "Clear search"), FontSize::Body));

	return SNew(SOverlay)
		+ SOverlay::Slot()[Box.ToSharedRef()]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(2.f, 0.f, 0.f, 0.f)[ClearSlot];
}

TSharedRef<SWidget> SPTMenu::MakeInfo(const FText& Text)
{
	// help text of a card: not shown in the card, the next MakeGroup puts it behind its "i" button
	PendingInfoTexts.Add(Text);
	return SNullWidget::NullWidget;
}

TSharedRef<SWidget> SPTMenu::MakeInfoButton(const FText& Title, const FText& Body)
{
	const int32 Id = NextInfoId++;
	TSharedRef<TWeakPtr<SWidget>> Self = MakeShared<TWeakPtr<SWidget>>();
	TSharedRef<SWidget> Button = MakeHeaderButton(FText::FromString(TEXT("i")), GetAccent(),
		[this, Id]() { return InfoOpenId == Id; },
		[this, Id, Self, Title, Body]()
		{
			if (InfoOpenId == Id) { CloseInfoPopup(); return; }
			InfoOpenId = Id;
			InfoTitle = Title;
			InfoBody = Body;
			if (InfoBodyBox.IsValid()) InfoBodyBox->SetContent(MakeInfoBody(Body));
			InfoAnchor = *Self;
		},
		LOCTEXT("InfoTip", "Explanation"));
	*Self = Button;
	return Button;
}

TSharedRef<SWidget> SPTMenu::MakeInfoBody(const FText& Body)
{
	// one line per function: "Name: text" -> name in the accent color, the text wrapped next to it
	constexpr float Width = 340.f;
	const FSlateFontInfo TextFont = Font(FontSize::Body);
	const FSlateFontInfo NameFont = Font(FontSize::Body, true);
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	TArray<FString> Lines;
	Body.ToString().ParseIntoArray(Lines, TEXT("\n"), true);
	for (int32 i = 0; i < Lines.Num(); ++i)
	{
		const FString& Line = Lines[i];
		const int32 Colon = Line.Find(TEXT(": "));
		const FString Name = Colon > 0 ? Line.Left(Colon) : FString();
		const bool bNamed = Colon > 0 && Colon <= 26 && !Name.Contains(TEXT("."));
		TSharedPtr<SWidget> Row;
		if (bNamed)
		{
			float NameW = 80.f;
			if (FSlateApplication::IsInitialized() && FSlateApplication::Get().GetRenderer())
			{
				NameW = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Name + TEXT(":"), NameFont).X;
			}
			Row = SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
				[
					SNew(STextBlock).Font(NameFont).Text(FText::FromString(Name + TEXT(":")))
					.ColorAndOpacity_Lambda([this]() { return FSlateColor(GetAccent()); })
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(STextBlock).Font(TextFont).ColorAndOpacity(FSlateColor(TextNormal))
					.WrapTextAt(FMath::Max(140.f, Width - NameW - 6.f)).LineHeightPercentage(1.1f)
					.Text(FText::FromString(Line.Mid(Colon + 2)))
				];
		}
		else
		{
			Row = SNew(STextBlock).Font(TextFont).ColorAndOpacity(FSlateColor(TextNormal))
				.WrapTextAt(Width).LineHeightPercentage(1.1f).Text(FText::FromString(Line));
		}
		Box->AddSlot().AutoHeight().Padding(0.f, i > 0 ? 5.f : 0.f, 0.f, 0.f)[Row.ToSharedRef()];
	}
	return Box;
}

bool SPTMenu::IsStale() const
{
	APTSubsystem* S = Subsystem.Get();
	return S && (S->GetItemList().Num() != BuiltItemCount || S->GetSchematicList().Num() != BuiltSchematicCount);
}

void SPTMenu::OnMenuShown()
{
	RefreshStateVisuals(); // switches can change while the menu is closed (keys, favorites bar)
	// easter egg: now and then Iris waves when the menu opens
	if (GRoseFound && !GIrisHidden && Iris.IsValid() && Iris->IsShown() && FPlatformTime::Seconds() - GLastIrisWave > IrisWaveGap
		&& FMath::FRand() < IrisWaveChance)
	{
		GLastIrisWave = FPlatformTime::Seconds();
		Iris->Wave();
	}
	NextToggleRefresh = FPlatformTime::Seconds() + 0.25;
	// lists that can change while the menu is closed: the teleport list follows its revision in Tick,
	// the item grid shows favorites first
	if (const APTSubsystem* S = Sub())
	{
		if (S->GetFavoritesRevision() != ItemGridFavoritesRevision) bItemGridDirty = true;
	}
	if (ActiveTab == QuickTab) bQuickUsedDirty = true; // opened on the Quick page: "most used" sorted again
	if (ActiveTab == ActivePage) bActiveDirty = true; // opened on the Active page: only what is on now
	OnPageShown();
}

void SPTMenu::OnPageShown()
{
	// a list that is filled when its panel opens; as a card of the page it is filled with the page
	if (ActiveTab == 8 && IsPanelInPage(TEXT("ResourceFilter"))) RebuildResourceFilter();
}

void SPTMenu::OnMenuHidden()
{
	CloseInfoPopup();
	KeysClearStatus = FText::GetEmpty();
	FinishAnims(); // no half-faded page or lit icon when the menu opens again
	bDragging = false;
	bDraggingDev = false;
	StopQuickDrag(true);
	// ring: opens with the ring again, not with a panel in its place. Here and not in OnMenuShown: that one also runs when the
	// menu is built again while it is open, and the language panel stays open then
	if (Layout == EPTMenuLayout::Ring) CloseSidePanels();
	if (APTSubsystem* S = Sub())
	{
		S->StopKeyCapture(); // must not survive closing
		S->SaveToggleUsageIfDirty(); // switch clicks of this visit ("most used")
	}
}

void SPTMenu::CloseInfoPopup()
{
	InfoOpenId = INDEX_NONE;
	InfoAnchor.Reset();
	RefreshStateVisuals(); // tabs, panel buttons and "i" buttons show the new state at once
}

FVector2D SPTMenu::GetInfoPopupPosition() const
{
	TSharedPtr<SWidget> Anchor = InfoAnchor.Pin();
	if (!Anchor.IsValid() || !InfoPopup.IsValid()) return FVector2D::ZeroVector;
	const FGeometry& Me = GetPaintSpaceGeometry();
	const FGeometry& A = Anchor->GetPaintSpaceGeometry();
	const FVector2D TopLeft = Me.AbsoluteToLocal(A.GetAbsolutePosition());
	const FVector2D BottomRight = Me.AbsoluteToLocal(A.GetAbsolutePosition() + A.GetAbsoluteSize());
	const FVector2D Size = InfoPopup->GetDesiredSize();
	const FVector2D Screen = Me.GetLocalSize();
	// right of the button, top aligned; to the left if it does not fit
	FVector2D Pos(BottomRight.X + 8.f, TopLeft.Y);
	if (Pos.X + Size.X > Screen.X - 4.f) Pos.X = TopLeft.X - 8.f - Size.X;
	Pos.X = FMath::Max(4.f, Pos.X);
	Pos.Y = FMath::Clamp(Pos.Y, 4.f, FMath::Max(4.f, Screen.Y - Size.Y - 4.f));
	return Pos;
}

TSharedRef<SWidget> SPTMenu::MakeLegend(std::initializer_list<TPair<FText, FText>> Entries)
{
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	for (const TPair<FText, FText>& Entry : Entries)
	{
		Box->AddSlot().AutoHeight().Padding(0.f, 3.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).Text(Entry.Key).Font(Font(FontSize::Small, true)).ColorAndOpacity(FSlateColor(TextNormal)).AutoWrapText(true)
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).Text(Entry.Value).Font(Font(FontSize::Small)).ColorAndOpacity(FSlateColor(TextDim)).AutoWrapText(true)
			]
		];
	}
	return Box;
}

TSharedRef<SWidget> SPTMenu::MakeNote(const FText& Text)
{
	// always visible small text (lists, command overview)
	return SNew(SBox)
		.Padding(FMargin(0.f, 4.f))
		[
			SNew(STextBlock).Text(Text).Font(Font(FontSize::Small)).ColorAndOpacity(FSlateColor(TextDim)).AutoWrapText(true)
		];
}

TSharedRef<SWidget> SPTMenu::MakeHeaderButton(const FText& Label, const FLinearColor& Color, TFunction<bool()> IsActive, TFunction<void()> OnClick, const FText& Tooltip)
{
	// small button in a card title line ("i", "Risk"): same look everywhere
	TSharedPtr<SBorder> Box;
	TSharedPtr<STextBlock> Text;
	TSharedRef<SWidget> Result = SNew(SBox).HeightOverride(22.f).MinDesiredWidth(22.f)
		[
			SAssignNew(Box, SBorder).BorderImage(ControlFrame()).Padding(1.f)
			[
				SNew(SButton)
				.ButtonStyle(&TightButton())
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				.ContentPadding(FMargin(7.f, 0.f))
				.ToolTipText(Tooltip)
				.OnClicked_Lambda([this, OnClick]() { OnClick(); RefreshStateVisuals(); return FReply::Handled(); })
				[
					SAssignNew(Text, STextBlock).Text(Label).Font(Font(FontSize::Small, true))
				]
			]
		];
	TWeakPtr<SBorder> WeakBox = Box;
	TWeakPtr<STextBlock> WeakText = Text;
	AddStateVisual(IsActive, [WeakBox, WeakText, Color](bool bOn, const FLinearColor&)
	{
		if (TSharedPtr<SBorder> B = WeakBox.Pin()) B->SetBorderBackgroundColor(FSlateColor(bOn ? Color : ControlOutline));
		if (TSharedPtr<STextBlock> T = WeakText.Pin()) T->SetColorAndOpacity(FSlateColor(bOn ? Color : TextNormal));
	});
	return Result;
}

TSharedRef<SWidget> SPTMenu::MakeConfirmButton(const FText& Label, const FText& ButtonText, TFunction<FText()> Action, FText* Status)
{
	TSharedRef<bool> bArmed = MakeShared<bool>(false);
	return SNew(SBox)
		.Padding(FMargin(0.f, 3.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(21.f, 0.f, 8.f, 0.f)
			[
				SNew(STextBlock).Text(Label).Font(Font(FontSize::Body)).ColorAndOpacity(FSlateColor(TextNormal))
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox).WidthOverride(130.f).HeightOverride(28.f)
				[
					SNew(SButton)
					.ButtonStyle(&DarkButton())
					.HAlign(HAlign_Center)
					.VAlign(VAlign_Center)
					.OnClicked_Lambda([bArmed, Action, Status]()
					{
						if (!*bArmed) { *bArmed = true; return FReply::Handled(); }
						*bArmed = false;
						const FText Result = Action();
						if (Status) *Status = Result;
						return FReply::Handled();
					})
					[
						FitText(SNew(STextBlock)
						.Font(Font(FontSize::Body, true))
						.Text_Lambda([bArmed, ButtonText]() { return *bArmed ? NSLOCTEXT("PioneerToolkit", "T_Sure", "Sure?") : ButtonText; })
						.ColorAndOpacity_Lambda([bArmed]() { return FSlateColor(*bArmed ? Warning : TextNormal); }))
					]
				]
			]
		];
}

TSharedRef<SWidget> SPTMenu::MakeChoiceRow(const TArray<int32>& Values, TFunction<int32()> Getter, TFunction<void(int32)> Setter, const FString& Prefix)
{
	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	for (const int32 Value : Values)
	{
		TSharedPtr<SBorder> Outer;
		TSharedPtr<SBorder> Inner;
		Row->AddSlot().FillWidth(1.f).Padding(3.f, 0.f)
		[
			SNew(SButton)
			.ButtonStyle(&FlatButton())
			.OnClicked_Lambda([this, Setter, Value]() { Setter(Value); RefreshStateVisuals(); return FReply::Handled(); })
			[
				SAssignNew(Outer, SBorder)
				.BorderImage(ControlFrame())
				.Padding(1.f)
				[
					SAssignNew(Inner, SBorder)
					.BorderImage(ControlFrame())
					.Padding(FMargin(6.f, 5.f))
					.HAlign(HAlign_Center)
					[
						SNew(STextBlock).Text(FText::FromString(Prefix + FString::FromInt(Value))).Font(Font(FontSize::Body, true)).ColorAndOpacity(FSlateColor(TextTitle))
					]
				]
			]
		];
		TWeakPtr<SBorder> WeakOuter = Outer;
		TWeakPtr<SBorder> WeakInner = Inner;
		AddStateVisual([Getter, Value]() { return Getter() == Value; }, [WeakOuter, WeakInner](bool bOn, const FLinearColor& Accent)
		{
			if (TSharedPtr<SBorder> B = WeakOuter.Pin()) B->SetBorderBackgroundColor(FSlateColor(bOn ? Accent : ControlOutline));
			if (TSharedPtr<SBorder> B = WeakInner.Pin()) B->SetBorderBackgroundColor(FSlateColor(bOn ? Accent * 0.35f + ControlBg * 0.65f : ControlBg));
		});
	}
	return Row;
}

TSharedRef<SWidget> SPTMenu::MakeTwoColumns(TSharedRef<SWidget> Left, TSharedRef<SWidget> Right)
{
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f)
		[
			Left
		]
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SSpacer).Size(FVector2D(24.f, 1.f))
		]
		+ SHorizontalBox::Slot().FillWidth(1.f)
		[
			Right
		];
}

void SPTMenu::AddCard(FName Id, EPTCardPlace Place, TSharedRef<SWidget> Card, int32 Band)
{
	FPTMenuCard& New = PageCards.AddDefaulted_GetRef();
	New.Page = BuildingPage;
	New.Id = Id;
	New.Place = Place;
	New.Band = Band;
	New.Widget = Card;
}

float SPTMenu::GetSettingsScroll() const
{
	return SettingsScroll.IsValid() ? SettingsScroll->GetScrollOffset() : 0.f;
}

void SPTMenu::SetSettingsScroll(float Offset)
{
	if (SettingsScroll.IsValid()) SettingsScroll->SetScrollOffset(Offset);
}

TSharedRef<SWidget> SPTMenu::MakePageScroll(TSharedRef<SWidget> Content, TSharedPtr<SScrollBox>* OutScroll)
{
	if (Layout == EPTMenuLayout::Ring) return Content; // its two columns scroll on their own
	TSharedRef<SScrollBox> Scroll = SNew(SScrollBox).ScrollBarThickness(FVector2D(4.f, 4.f)) + SScrollBox::Slot()[Content];
	if (OutScroll) *OutScroll = Scroll;
	return Scroll;
}

TSharedRef<SWidget> SPTMenu::ArrangePage(int32 Page)
{
	if (Layout == EPTMenuLayout::Ring) return ArrangeRingPage(Page);
	if (Layout == EPTMenuLayout::Edge) return ArrangeEdgePage(Page);
	TSharedRef<SVerticalBox> Bands = SNew(SVerticalBox);
	int32 LastBand = 0;
	for (const FPTMenuCard& Card : PageCards)
	{
		if (Card.Page == Page) LastBand = FMath::Max(LastBand, Card.Band);
	}
	for (int32 Band = 0; Band <= LastBand; ++Band)
	{
		// one column per place; the gap belongs to the lower card, so a collapsed card takes its gap with it
		TSharedPtr<SVerticalBox> Columns[3];
		for (const FPTMenuCard& Card : PageCards)
		{
			if (Card.Page != Page || Card.Band != Band) continue;
			TSharedPtr<SVerticalBox>& Column = Columns[(int32)Card.Place];
			const bool bFirst = !Column.IsValid();
			if (bFirst) Column = SNew(SVerticalBox);
			Column->AddSlot().AutoHeight().Padding(0.f, bFirst ? 0.f : Spacing::Card, 0.f, 0.f)[Card.Widget.ToSharedRef()];
		}
		auto AddRow = [&Bands](TSharedRef<SWidget> Row)
		{
			const float BandGap = Bands->NumSlots() == 0 ? 0.f : Spacing::Card;
			Bands->AddSlot().AutoHeight().Padding(0.f, BandGap, 0.f, 0.f)[Row];
		};
		const TSharedPtr<SVerticalBox>& Left = Columns[(int32)EPTCardPlace::Left];
		const TSharedPtr<SVerticalBox>& Right = Columns[(int32)EPTCardPlace::Right];
		const TSharedPtr<SVerticalBox>& Wide = Columns[(int32)EPTCardPlace::Wide];
		if (Wide.IsValid()) AddRow(Wide.ToSharedRef());
		if (Left.IsValid() || Right.IsValid())
		{
			AddRow(MakeTwoColumns(Left.IsValid() ? Left.ToSharedRef() : SNew(SVerticalBox), Right.IsValid() ? Right.ToSharedRef() : SNew(SVerticalBox)));
		}
	}
	return Bands;
}

namespace
{
	// small game icon of the first of these item descriptor classes that is loaded (nullptr while none is)
	UTexture2D* FindDescriptorIcon(const TArray<FString>& ClassNames)
	{
		for (const FString& Name : ClassNames)
		{
			UClass* Class = FindFirstObject<UClass>(*Name, EFindFirstObjectOptions::None);
			if (!Class || !Class->IsChildOf(UFGItemDescriptor::StaticClass())) continue;
			if (UTexture2D* Icon = UFGItemDescriptor::GetSmallIcon(TSubclassOf<UFGItemDescriptor>(Class))) return Icon;
		}
		return nullptr;
	}
}


TSharedRef<SWidget> SPTMenu::MakeLockedCheckRow(const FText& Name, const FText& Desc, TFunction<bool()> IsOn, TFunction<bool()> IsLast, TFunction<void()> Toggle,
	const TArray<FString>& IconClasses, TFunction<bool()> IsUsed)
{
	// game icon (like the resource and collectible filters). The menu is built while loading, before the game may have
	// loaded the building: the icon is looked up when the row is drawn, once a second until it is found, then kept.
	TSharedPtr<SImage> IconImage;
	TSharedRef<SWidget> IconSlot = SNullWidget::NullWidget;
	if (IconClasses.Num() > 0)
	{
		TSharedRef<FSlateBrush> Brush = MakeShared<FSlateBrush>();
		Brush->ImageSize = FVector2D(26.f, 26.f);
		TSharedRef<double> NextTry = MakeShared<double>(0.0);
		IconSlot = SNew(SBox).WidthOverride(26.f).HeightOverride(26.f)
			[
				SAssignNew(IconImage, SImage)
				.Image_Lambda([Brush, NextTry, IconClasses]() -> const FSlateBrush*
				{
					if (!Brush->GetResourceObject() && FPlatformTime::Seconds() >= *NextTry)
					{
						*NextTry = FPlatformTime::Seconds() + 1.0;
						if (UTexture2D* Icon = FindDescriptorIcon(IconClasses)) Brush->SetResourceObject(Icon);
					}
					return Brush->GetResourceObject() ? &Brush.Get() : nullptr;
				})
			];
	}

	// check box row like the collectible filter; colors only change through RefreshStateVisuals.
	// IsLast: the only one still checked, it can not be unchecked (Toggle refuses it) and shows "last one"
	TSharedPtr<SPTSwitchBox> Box;
	TSharedPtr<STextBlock> NameText, LockedText;
	TSharedRef<SWidget> Row = SNew(SButton)
		.ButtonStyle(&FlatButton())
		.ContentPadding(0.f)
		.ToolTipText(Desc.IsEmpty() ? TAttribute<FText>() : TAttribute<FText>(Desc))
		.OnClicked_Lambda([this, Toggle]()
		{
			Toggle();
			RefreshStateVisuals();
			return FReply::Handled();
		})
		[
			SNew(SBorder)
			.BorderImage(RowBox())
			.BorderBackgroundColor(FSlateColor(ControlBg))
			.Padding(FMargin(8.f, 5.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
				[
					SAssignNew(Box, SPTSwitchBox).Inner(CheckBoxInner)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, IconImage.IsValid() ? 8.f : 0.f, 0.f)
				[
					IconSlot
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					// the description is the tooltip (too small to read under the name); panels list it below with MakeLegend
					FitText(SAssignNew(NameText, STextBlock).Text(Name).Font(Font(FontSize::Body)), HAlign_Left)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f, 0.f, 0.f)
				[
					SAssignNew(LockedText, STextBlock)
					.Text(LOCTEXT("TimeBarLocked", "last one"))
					.ToolTipText(LOCTEXT("TipTimeBarLocked", "At least one value stays shown"))
					.Font(Font(FontSize::Tiny))
					.ColorAndOpacity(FSlateColor(TextDim))
				]
			]
		];

	TWeakPtr<SPTSwitchBox> WeakBox = Box;
	TWeakPtr<STextBlock> WeakName = NameText;
	TWeakPtr<STextBlock> WeakLocked = LockedText;
	TWeakPtr<SImage> WeakIcon = IconImage;
	const TFunction<bool()> IsLit = IsUsed ? TFunction<bool()>([IsOn, IsUsed]() { return IsUsed() && IsOn(); }) : IsOn;
	AddStateVisual(IsLit,
		[WeakBox, WeakName, WeakIcon](bool bOn, const FLinearColor& Accent)
		{
			if (TSharedPtr<SPTSwitchBox> B = WeakBox.Pin()) B->SetColor(bOn ? Accent : ControlBg);
			if (TSharedPtr<STextBlock> T = WeakName.Pin()) T->SetColorAndOpacity(FSlateColor(bOn ? TextTitle : TextDim));
			// unchecked: icon faded like in the other filter lists
			if (TSharedPtr<SImage> I = WeakIcon.Pin()) I->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 1.f, 1.f, bOn ? 1.f : 0.35f)));
		});
	if (IsUsed)
	{
		// the switch of the list is off: what is checked keeps a gray check mark. After the visual above, which paints the box too
		AddStateVisual([IsOn, IsUsed]() { return !IsUsed() && IsOn(); },
			[WeakBox, IsLit](bool bGray, const FLinearColor&)
			{
				TSharedPtr<SPTSwitchBox> B = WeakBox.Pin();
				if (B.IsValid() && (bGray || !IsLit())) B->SetColor(bGray ? TextDim : ControlBg);
			});
	}
	// "last one": this is the only value left, it can not be unchecked (Hidden keeps the row layout as it is)
	AddStateVisual(MoveTemp(IsLast),
		[WeakLocked](bool bOn, const FLinearColor&)
		{
			if (TSharedPtr<STextBlock> T = WeakLocked.Pin()) T->SetVisibility(bOn ? EVisibility::Visible : EVisibility::Hidden);
		});
	return Row;
}

void SPTMenu::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	PTPerf::FScope PerfScope(PTPerf::MenuTick);
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	if (bItemGridDirty)
	{
		bItemGridDirty = false;
		RebuildItemGrid();
	}
	if (ActiveTab == 2) UpdateSchematicRows(); // research page: search typed, or something researched / unresearched
	if (PendingDeleteTeleport != -1 && FPlatformTime::Seconds() - PendingDeleteTime > 3.0) PendingDeleteTeleport = -1;
	// switches changed from outside the menu (keys, favorites bar, the game) while it is open
	if (FPlatformTime::Seconds() >= NextToggleRefresh)
	{
		NextToggleRefresh = FPlatformTime::Seconds() + 0.25;
		RefreshStateVisuals();
	}
}

void SPTMenu::CloseSidePanels()
{
	bLanguagePanelOpen = false;
	bColorPanelOpen = false;
	bResourceFilterOpen = false;
	bCollectibleFilterOpen = false;
	bCreatureFilterOpen[0] = bCreatureFilterOpen[1] = false;
	bUnresearchRiskOpen = false;
	bFlySpeedPanelOpen = false;
	bFlyKeysPanelOpen = false;
	bHoverpackPanelOpen = false;
	bFavoritesPanelOpen = false;
	bPlayersPanelOpen = false;
	bTimeBarPanelOpen = false;
	bInspectPanelOpen = false;
	bLengthPanelOpen = false;
	bInfListPanelOpen = false;
	bVehSpeedPanelOpen[0] = bVehSpeedPanelOpen[1] = false;
	bNodePurityPanelOpen = false;
	bDepotUploadPanelOpen = false;
}

void SPTMenu::AddSidePanels()
{
	// language panel
	AddSidePanel(TEXT("Language"), [this]() { return bLanguagePanelOpen; }, [this]() { return MakeLanguagePanel(); });
	// menu color picker (Settings page)
	AddSidePanel(TEXT("Color"), [this]() { return bColorPanelOpen && ActiveTab == 6; }, [this]() { return MakeColorPanel(); });
	// resource filter panel
	AddSidePanel(TEXT("ResourceFilter"), [this]() { return bResourceFilterOpen && IsPanelPage(8); }, [this]() { return MakeResourceFilterPanel(); });
	// creature filters (health bars)
	AddSidePanel(TEXT("EnemyFilter"), [this]() { return bCreatureFilterOpen[0] && IsPanelPage(0); }, [this]() { return MakeCreatureFilterPanel(false); });
	AddSidePanel(TEXT("PassiveFilter"), [this]() { return bCreatureFilterOpen[1] && IsPanelPage(0); }, [this]() { return MakeCreatureFilterPanel(true); });
	// fly speeds
	AddSidePanel(TEXT("FlySpeeds"), [this]() { return bFlySpeedPanelOpen && ActiveTab == 0; }, [this]() { return MakeFlySpeedPanel(); });
	// fly keys
	AddSidePanel(TEXT("FlyKeys"), [this]() { return bFlyKeysPanelOpen && IsPanelPage(0); }, [this]() { return MakeFlyKeysPanel(); });
	// hoverpack values
	AddSidePanel(TEXT("Hoverpack"), [this]() { return bHoverpackPanelOpen && IsPanelPage(0); }, [this]() { return MakeHoverpackPanel(); });
	// unresearch disclaimer ("Risk")
	AddSidePanel(TEXT("Risk"), [this]() { return bUnresearchRiskOpen && ActiveTab == 2; }, [this]() { return MakeRiskPanel(); }, false);
	// item favorites (Items page): drag to sort the favorites bar
	AddSidePanel(TEXT("ItemFavorites"), [this]() { return bFavoritesPanelOpen && ActiveTab == 3; }, [this]() { return MakeFavoritesPanel(); });
	// other players (Teleport page, multiplayer): go to / bring them, block requests, answer keys
	AddSidePanel(TEXT("Players"), [this]() { return bPlayersPanelOpen && ActiveTab == 7; }, [this]() { return MakePlayersPanel(); });
	// unlimited length kinds (Factory page)
	AddSidePanel(TEXT("Length"), [this]() { return bLengthPanelOpen && IsPanelPage(1); }, [this]() { return MakeLengthPanel(); });
	// fill / trash list (Factory page)
	AddSidePanel(TEXT("FillTrashList"), [this]() { return bInfListPanelOpen && IsPanelPage(1); }, [this]() { return MakeInfListPanel(); });
	// vehicles / trains for full speed in curves and uphill (Factory page)
	AddSidePanel(TEXT("VehicleCurves"), [this]() { return bVehSpeedPanelOpen[0] && IsPanelPage(1); }, [this]() { return MakeVehSpeedPanel(0); });
	AddSidePanel(TEXT("VehicleSlopes"), [this]() { return bVehSpeedPanelOpen[1] && IsPanelPage(1); }, [this]() { return MakeVehSpeedPanel(1); });
	// purity of "All nodes" (Factory page)
	AddSidePanel(TEXT("NodePurity"), [this]() { return bNodePurityPanelOpen && IsPanelPage(1); }, [this]() { return MakeNodePurityPanel(); });
	// belt tier of the depot upload (Factory page)
	AddSidePanel(TEXT("DepotUpload"), [this]() { return bDepotUploadPanelOpen && IsPanelPage(1); }, [this]() { return MakeDepotUploadPanel(); });
	// time bar values (Display page)
	AddSidePanel(TEXT("TimeBar"), [this]() { return bTimeBarPanelOpen && IsPanelPage(8); }, [this]() { return MakeTimeBarPanel(); });
	// machine inspect (Display page)
	AddSidePanel(TEXT("Inspect"), [this]() { return IsInspectPanelOpen(); }, [this]() { return MakeInspectPanel(); });
	// collectibles filter panel
	AddSidePanel(TEXT("CollectibleFilter"), [this]() { return bCollectibleFilterOpen && IsPanelPage(8); }, [this]() { return MakeCollectibleFilterPanel(); });
}

void SPTMenu::AddSidePanel(FName Id, TFunction<bool()> IsOpen, TFunction<TSharedRef<SWidget>()> MakePanel, bool bFullHeight)
{
	bMakingPagePanel = IsPanelInPage(Id);
	TSharedRef<SWidget> Panel = MakePanel();
	if (bMakingPagePanel)
	{
		// other players: only in multiplayer, like the button that opens the panel in the other layouts
		if (Id == TEXT("Players")) Panel->SetVisibility(TAttribute<EVisibility>::CreateLambda([this]() { return IsMultiplayer() ? EVisibility::Visible : EVisibility::Collapsed; }));
		PagePanels.Add(Id, Panel); // ArrangeRingPage puts it into its page
		bMakingPagePanel = false;
		return;
	}
	FPTMenuPanel& New = SidePanels.AddDefaulted_GetRef();
	New.Id = Id;
	New.IsOpen = MoveTemp(IsOpen);
	New.Widget = Panel;
	New.bFullHeight = bFullHeight;
}

TSharedRef<SWidget> SPTMenu::MakeSidePanelLayer()
{
	TSharedRef<SOverlay> Layer = SNew(SOverlay).Visibility(EVisibility::SelfHitTestInvisible); // only the panels take clicks
	for (const FPTMenuPanel& Panel : SidePanels)
	{
		if (Layout == EPTMenuLayout::Window)
		{
			Layer->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)[MakeSidePanelSlot(Panel.IsOpen, Panel.Widget.ToSharedRef(), Panel.bFullHeight)];
			continue;
		}
		// edge bar: at the free side of the bar; ring: in the middle, in place of the ring. As tall as the content, at most the screen
		const TFunction<bool()> IsOpen = Panel.IsOpen;
		const bool bRing = Layout == EPTMenuLayout::Ring;
		TSharedRef<SWidget> Box = SNew(SBox)
			.WidthOverride_Lambda([this, bRing]() { return FOptionalSize(bRing ? FMath::Min(600.f, GetRingGap() - 24.f) : EdgePanelWidth); })
			.MaxDesiredHeight_Lambda([this, bRing]() { return FOptionalSize(GetScreenSize().Y - (bRing ? 180.f : 96.f)); })
			.Visibility_Lambda([IsOpen]() { return IsOpen() ? EVisibility::Visible : EVisibility::Collapsed; })
			[
				Panel.Widget.ToSharedRef()
			];
		if (bRing) Layer->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)[Box];
		else
		{
			// a theme has a strip along the bar
			const float Beside = EdgeWidth + (PTTheme::Active() ? 38.f : 8.f);
			Layer->AddSlot().HAlign(bEdgeRight ? HAlign_Right : HAlign_Left).VAlign(VAlign_Top)
				.Padding(bEdgeRight ? FMargin(0.f, 48.f, Beside, 0.f) : FMargin(Beside, 48.f, 0.f, 0.f))[Box];
		}
	}
	return Layer;
}

TSharedRef<SWidget> SPTMenu::MakeSidePanelSlot(TFunction<bool()> IsOpen, TSharedRef<SWidget> Panel, bool bFullHeight)
{
	return SNew(SBox)
		.WidthOverride(SidePanelWidth)
		.HeightOverride(bFullHeight ? FOptionalSize(WindowHeight) : FOptionalSize())
		.Visibility_Lambda([IsOpen]() { return IsOpen() ? EVisibility::Visible : EVisibility::Collapsed; })
		.RenderTransform_Lambda([this]()
		{
			// centered like the window: move right by half the window, the gap and half the panel
			const FVector2D Beside((WindowWidth + SidePanelWidth) * 0.5f + SidePanelGap, 0.f);
			return TOptional<FSlateRenderTransform>(FSlateRenderTransform(WindowOffset + Beside));
		})
		[
			Panel
		];
}

// dev tools register themselves from UI/SPTMenu_Dev.cpp; without that file there are none
TSharedRef<SWidget> (*SPTMenu::DevTools)(SPTMenu& Menu) = nullptr;

TSharedRef<SWidget> SPTMenu::MakeDevWindow()
{
	// developer only: test tools from UI/SPTMenu_Dev.cpp (without that file there is no window); starts where the side
	// panels open (on top of them), then stays where it was dragged until the game is closed
	if (!DevTools) return SNullWidget::NullWidget;
	return SAssignNew(DevWindow, SBox)
		.WidthOverride(DevWindowWidth)
		.MaxDesiredHeight(WindowHeight)
		.Visibility_Lambda([this]() { return bDevWindowOpen && PTDev::IsDeveloper() ? EVisibility::Visible : EVisibility::Collapsed; })
		.RenderTransform_Lambda([this]()
		{
			if (!bDevPlaced)
			{
				bDevPlaced = true;
				DevOffset = Layout == EPTMenuLayout::Window ? WindowOffset + FVector2D((WindowWidth + DevWindowWidth) * 0.5f + SidePanelGap, 0.f) : FVector2D::ZeroVector;
				// small game window (multiplayer test): over the menu instead of cut off at the edge
				const double Room = (GetCachedGeometry().GetLocalSize().X - DevWindowWidth) * 0.5 - SidePanelGap;
				if (Room > 0.0) DevOffset.X = FMath::Min<double>(DevOffset.X, Room);
			}
			return TOptional<FSlateRenderTransform>(FSlateRenderTransform(DevOffset));
		})
		[
			MakeSidePanel(INVTEXT("Dev tools"), INVTEXT("Only for the developer (Steam account, Dev/PTDev.cpp). Opened and closed by a double click on the player name. Drag it anywhere."),
				[this]() { bDevWindowOpen = false; }, DevTools(*this))
		];
}

TSharedRef<SWidget> SPTMenu::MakeSidePanel(const FText& Title, const FText& Info, TFunction<void()> OnClose, TSharedRef<SWidget> Body,
	const FLinearColor& TitleColor)
{
	if (bMakingPagePanel)
	{
		// ring: a card of its page, always there, so nothing to close
		PendingSwitches.Reset(); // its switches are no part of a page (Active page), like in the panel
		if (!Info.IsEmpty()) MakeInfo(Info);
		return MakeGroup(Title, SNew(SBox).MaxDesiredHeight(460.f)[Body]);
	}
	// next to the window the outline is black; on its own (ring, edge bar) it is in the menu color
	const bool bAccentOutline = Layout != EPTMenuLayout::Window;
	return SNew(SBorder).BorderImage(CardBox()).BorderBackgroundColor_Lambda([this, bAccentOutline]() { return FSlateColor(bAccentOutline ? GetAccent() : WindowOutline); }).Padding(1.f)
	[
		SNew(SBorder).BorderImage(CardBox()).BorderBackgroundColor(FSlateColor(ContentBg)).Padding(FMargin(14.f, 10.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Section)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
				[
					SNew(STextBlock).Text(Title).Font(Font(FontSize::Body, true)).ColorAndOpacity(FSlateColor(TitleColor))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					Info.IsEmpty() ? SNullWidget::NullWidget : MakeInfoButton(Title, Info)
				]
				+ SHorizontalBox::Slot().FillWidth(1.f)
				[
					SNew(SSpacer)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					MakeCloseButton([this, OnClose]() { if (OnClose) OnClose(); CloseInfoPopup(); }, LOCTEXT("ResFilterClose", "Close"))
				]
			]
			+ SVerticalBox::Slot().FillHeight(1.f)
			[
				Body
			]
		]
	];
}

TSharedRef<SWidget> SPTMenu::MakeChristmasButton()
{
	TSharedPtr<SImage> Tree;
	TSharedRef<SWidget> Button = SNew(SBox)
		.Visibility_Lambda([]() { return PTChristmas::IsSeason() ? EVisibility::Visible : EVisibility::Collapsed; })
		[
			SNew(SButton)
			.ButtonStyle(&FlatButton())
			.ContentPadding(FMargin(2.f))
			.ToolTipText(LOCTEXT("ChristmasTip", "Christmas look on / off"))
			.OnClicked_Lambda([this]()
			{
				if (APTSubsystem* S = Sub())
				{
					S->GetSettings().bChristmasOff = !S->GetSettings().bChristmasOff;
					S->SaveSettings();
				}
				RefreshStateVisuals();
				return FReply::Handled();
			})
			[
				SAssignNew(Tree, SImage).Image(Icon(TEXT("xmas_icon"))).DesiredSizeOverride(FVector2D(18.f, 18.f))
			]
		];
	// on: the tree in its colors; off: grey and faint (still there to switch it back on)
	TWeakPtr<SImage> WeakTree = Tree;
	AddStateVisual([this]() { return ChristmasLookOn(Sub()); }, [WeakTree](bool bOn, const FLinearColor&)
	{
		if (TSharedPtr<SImage> T = WeakTree.Pin()) T->SetColorAndOpacity(bOn ? FLinearColor::White : FLinearColor(0.35f, 0.35f, 0.35f, 0.6f));
	});
	return Button;
}

TSharedRef<SWidget> SPTMenu::MakeRoseSettings()
{
	// "Rose" card on the Iris page: the easter egg reward, only once the rose was found; the player decides what stays
	auto RoseOnly = []() { return GRoseFound ? EVisibility::Visible : EVisibility::Collapsed; };
	TSharedRef<SWidget> Content = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
		SNew(SVerticalBox).Visibility_Lambda(RoseOnly)
		// how see-through the cards are (label above, bar below, like the other sliders of the menu)
		+ SVerticalBox::Slot().AutoHeight().Padding(-21.f, 0.f, 0.f, Spacing::Block)
		[
			SNew(SBox).ToolTipText(LOCTEXT("CardSeeThroughTip", "How see-through the cards are"))
			[
				MakeSlider(LOCTEXT("RoseBarMenuAlpha", "Menu transparency"), 0.f, CardMaxSeeThrough,
					[]() { return GCardSeeThrough; }, [](float V) { GCardSeeThrough = V; },
					[](float V) { return FText::FromString(FString::Printf(TEXT("%d %%"), FMath::RoundToInt(V * 100.f))); })
			]
		]
		// Iris on/off, her size below
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeToggle(LOCTEXT("RoseBarIris", "Iris"), []() { return !GIrisHidden; },
				[this](bool b)
				{
					GIrisHidden = !b;
					if (Iris.IsValid()) { if (b) Iris->Show(true); else Iris->Hide(); }
				},
				LOCTEXT("RoseBarIrisTip", "Iris next to the window"))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Block)
		[
			SNew(SBox).ToolTipText(LOCTEXT("RoseBarIrisSizeTip", "How tall Iris is"))
			[
				MakeSlider(LOCTEXT("RoseBarIrisSize", "Size"), IrisMinHeight, IrisMaxHeight,
					[]() { return GIrisHeight; },
					[this](float V)
					{
						GIrisHeight = FMath::RoundToFloat(V);
						if (Iris.IsValid()) Iris->Invalidate(EInvalidateWidgetReason::Layout);
					},
					[](float V) { return FText::AsNumber(FMath::RoundToInt(V)); })
			]
		]
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
		SNew(SVerticalBox).Visibility_Lambda(RoseOnly)
		// back to the normal look (the rose and Iris can still be switched back on here)
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeToggle(LOCTEXT("RoseBarLook", "Rose look"), []() { return !GRoseLookOff; },
				[this](bool b)
				{
					GRoseLookOff = !b;
					if (RoseBack.IsValid()) { if (b) RoseBack->ShowAsBackdrop(); else RoseBack->HideBackdrop(); }
					if (LogoImage.IsValid()) LogoImage->SetImage(Icon(b ? TEXT("rose_logo") : TEXT("logo")));
				},
				LOCTEXT("RoseBarLookTip", "Off: the menu looks like before (no rose behind the cards, normal logo)"))
		]
		// next game: start with the rose (saved), or how to get it back quickly
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, Spacing::Block, 0.f, 0.f)
		[
			MakeToggle(LOCTEXT("RoseOnStart", "Start with the rose"),
				[this]() { const APTSubsystem* S = Sub(); return S && S->GetSettings().bRoseOnStart; },
				[this](bool b) { if (APTSubsystem* S = Sub()) { S->GetSettings().bRoseOnStart = b; S->SaveSettings(); } },
				LOCTEXT("RoseOnStartTip", "The menu starts with the rose and Iris every time the game starts, no clicks needed"))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, Spacing::Block, 0.f, 0.f)
		[
			SNew(STextBlock).Font(Font(FontSize::Small)).ColorAndOpacity(FSlateColor(TextMuted)).AutoWrapText(true)
			.Text(LOCTEXT("RoseShiftHint", "You found her! Hold Shift on the 5th quick click on the logo and the rose always comes back."))
		]
		];
	return SNew(SBox).Visibility_Lambda(RoseOnly)
		[
			MakeGroup(LOCTEXT("GrpRose", "Rose"), Content)
		];
}

#undef LOCTEXT_NAMESPACE
