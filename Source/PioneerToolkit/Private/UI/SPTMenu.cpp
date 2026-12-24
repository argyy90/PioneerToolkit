// The main toolkit window: frame, sidebar, animations, side panel frame and the shared building blocks (cards, toggles,
// sliders, buttons). The pages are in SPTMenu_<Page>.cpp (Movement, Lists = teleports + favorites, Factory, Research,
// Items, Panels = side panels, World = World / Display / Chat, Settings), shared helpers in SPTMenuInternal.h.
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
		if (bFavoritesPanelOpen && S->GetFavoritesRevision() != FavoriteListRevision) SyncFavoriteList();
		// fill / trash list: rebuilt only when a job was added, removed or got another item
		if (bInfListPanelOpen && S->GetInfRevision() != InfListRevision) RebuildInfList();
		// players panel: rows for players who joined / left (a look twice a second, only while it is open)
		if (bPlayersPanelOpen && ActiveTab == 7) SyncPlayerList();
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
		ActiveTab = FMath::Clamp(S->GetSettings().LastTab, 0, ActivePage);
		if (S->bOpenLanguagePanelOnBuild) { bLanguagePanelOpen = true; S->bOpenLanguagePanelOnBuild = false; }
		WindowOffset = S->GetSettings().WindowOffset;
	}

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
	BuildingPage = 0;
	Pages->AddSlot()[MakeMovementPage()];
	Took(TEXT("movement"));
	BuildingPage = 1;
	Pages->AddSlot()[MakeFactoryPage()];
	Took(TEXT("factory"));
	BuildingPage = 2;
	Pages->AddSlot()[MakeResearchPage()];
	Took(TEXT("research"));
	BuildingPage = 3;
	Pages->AddSlot()[MakeItemsPage()];
	Took(TEXT("items"));
	BuildingPage = 4;
	Pages->AddSlot()[MakeWorldPage()];
	Took(TEXT("world"));
	BuildingPage = 5;
	Pages->AddSlot()[MakeChatPage()];
	Took(TEXT("chat"));
	BuildingPage = 6;
	Pages->AddSlot()[MakeSettingsPage()];
	Took(TEXT("settings"));
	BuildingPage = 7;
	Pages->AddSlot()[MakeTeleportPage()]; // index 7, shown second in the sidebar
	Took(TEXT("teleport"));
	BuildingPage = 8;
	Pages->AddSlot()[MakeDisplayPage()]; // index 8, after World
	Took(TEXT("display"));
	BuildingPage = 9;
	Pages->AddSlot()[MakeIrisPage()]; // index 9, no sidebar button: the Iris button at the top opens it
	Took(TEXT("iris"));
	BuildingPage = QuickTab;
	Pages->AddSlot()[MakeQuickPage()]; // index 10, first in the sidebar; its rows are made before the page is first drawn
	Took(TEXT("quick"));
	BuildingPage = -1; // side panels below
	PendingSwitches.Reset(); // switches outside of a card (none so far)
	Pages->AddSlot()[MakeActivePage()]; // index 11, no sidebar button: the "N active" button at the top opens it; filled when shown
	Took(TEXT("active"));
	if (APTSubsystem* S = Sub())
	{
		BuiltItemCount = S->GetItemList().Num();
		BuiltSchematicCount = S->GetSchematicList().Num();
	}

	AddSidePanels();

	// thin multicolor line on top of the window
	TSharedRef<SWidget> TopLine = MakeTopLine();

	ChildSlot
	[
		SNew(SOverlay)
		// side panels: right next to the window, only one is open at a time (CloseSidePanels)
		+ SOverlay::Slot()
		[
			MakeSidePanelLayer()
		]
		// easter egg: Iris stands left of the window once the rose was found (feet on the window's bottom line, clicks go through)
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SAssignNew(Iris, SPTIris)
			.Height_Lambda([]() { return GIrisHeight; })
			.RenderTransform_Lambda([this]() { return TOptional<FSlateRenderTransform>(FSlateRenderTransform(WindowOffset
				+ FVector2D(-WindowWidth * 0.5f - 6.f - SPTIris::WidthFor(GIrisHeight) * 0.5f, WindowHeight * 0.5f - GIrisHeight * 0.5f))); })
		]
		+ SOverlay::Slot()
		[
		SNew(SBox)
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
										// easter egg: the found rose, faint behind the cards (static, clicks go through)
										+ SOverlay::Slot()
										[
											SAssignNew(RoseBack, SPTRose).SizeFactor(1.45f).BackdropAlpha(0.22f)
										]
										// Christmas look: snow falls behind the cards, a snow drift lies along the bottom (clicks go through)
										+ SOverlay::Slot()
										[
											SNew(SPTChristmas).Part(SPTChristmas::EPart::Backdrop)
											.Visibility_Lambda([this]() { return ChristmasLookOn(Sub()) ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
										]
										+ SOverlay::Slot()
										[
											SNew(SVerticalBox)
											+ SVerticalBox::Slot().FillHeight(1.f).Padding(TAttribute<FMargin>::CreateLambda([this]() { return FMargin(24.f, 30.f, 24.f, IsMultiplayer() || PTCompat::AnyOff() ? 6.f : 20.f); }))
											[
												Pages.ToSharedRef()
											]
											// multiplayer: what the purple options mean
											+ SVerticalBox::Slot().AutoHeight()
											[
												MakeHostOnlyBar()
											]
											// game update protection: what the red options mean (below the host line)
											+ SVerticalBox::Slot().AutoHeight()
											[
												MakeCompatBar()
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
										SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("NoBorder")).Padding(0.f)
										.OnMouseButtonDown_Lambda([this](const FGeometry&, const FPointerEvent& E)
											{ return E.GetEffectingButton() == EKeys::LeftMouseButton ? OnLogoClicked() : FReply::Unhandled(); })
										// quick clicks arrive as double clicks (every 2nd one): count them too
										.OnMouseDoubleClick_Lambda([this](const FGeometry&, const FPointerEvent& E)
											{ return E.GetEffectingButton() == EKeys::LeftMouseButton ? OnLogoClicked() : FReply::Unhandled(); })
										[
											SAssignNew(LogoImage, SImage).Image(Icon(RoseLookOn() ? TEXT("rose_logo") : TEXT("logo"))).DesiredSizeOverride(FVector2D(20.f, 20.f))
										]
									]
									+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
									[
										SNew(STextBlock).Visibility(EVisibility::HitTestInvisible).Font(Font(FontSize::Body, true)).ColorAndOpacity(FSlateColor(TextMuted))
										.Text(TitleWithVersion())
									]
									// shortcut to the Iris page (for everyone; the rose settings there only once the rose was found)
									+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f, 0.f, 0.f)
									[
										SNew(SBox).WidthOverride(54.f).HeightOverride(20.f)
										.ToolTipText(LOCTEXT("RoseBarIrisTestTip", "Iris settings and animations"))
										[
											MakeButton(LOCTEXT("RoseBarIrisTest", "Iris"),
												[this]() { CloseSidePanels(); SetActiveTab(ActiveTab == 9 ? IrisReturnTab : 9); RefreshStateVisuals(); })
										]
									]
								]
								+ SOverlay::Slot()
								.HAlign(HAlign_Center)
								.VAlign(VAlign_Top)
								.Padding(0.f, Spacing::Block, 0.f, 0.f)
								[
									SNew(SHorizontalBox)
									.Visibility(EVisibility::SelfHitTestInvisible) // only the slider takes clicks
									+ SHorizontalBox::Slot().AutoWidth()
									[
										// FICSIT orange
										SNew(STextBlock).Visibility(EVisibility::HitTestInvisible).Font(Font(FontSize::Large, true)).ColorAndOpacity(FSlateColor(FicsitOrange))
										.Text(LOCTEXT("Welcome", "Welcome "))
									]
									+ SHorizontalBox::Slot().AutoWidth()
									[
										// developer: a double click on the name opens / closes the dev tools window (nothing to see or click for
										// anybody else); a single click goes on to the window, so it can be dragged by the name too
										SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("NoBorder")).Padding(0.f)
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
										]
									]
								]
								// multiplayer: the "Players" window (who is online, state, distance, ping; go to / bring),
								// left of the Christmas tree (in its place when the tree is not shown)
								+ SOverlay::Slot()
								.HAlign(HAlign_Right)
								.VAlign(VAlign_Top)
								.Padding(TAttribute<FMargin>::CreateLambda([]() { return FMargin(0.f, 4.f, PTChristmas::IsSeason() ? 100.f : 72.f, 0.f); }))
								[
									SNew(SBox).WidthOverride(64.f).HeightOverride(20.f)
									.Visibility_Lambda([this]() { return IsMultiplayer() ? EVisibility::Visible : EVisibility::Collapsed; })
									.ToolTipText(LOCTEXT("PlayerListBtnTip", "Who is in this game: state, health, distance, ping and online time. Go to or bring a player"))
									[
										MakeButton(LOCTEXT("PlayerListBtn", "Players"),
											[this]()
											{
												APTSubsystem* S = Sub();
												if (!S) return;
												if (S->IsPlayerListOpen()) S->ClosePlayerList();
												else { CloseSidePanels(); S->OpenPlayerList(); }
											})
									]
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
									SNew(SBox).MinDesiredWidth(22.f).HeightOverride(22.f).VAlign(VAlign_Center)
									[
										MakeCloseButton([this]() { if (APTSubsystem* S = Sub()) S->RequestCloseMenu(); }, LOCTEXT("Close", "Close (Esc)"), FontSize::Title)
									]
								]
							]
						]
						]
						// easter egg: the rose blooms in front of the window, then fades out (clicks go through)
						+ SOverlay::Slot()
						[
							SAssignNew(Rose, SPTRose)
						]
						// easter egg: walks along the bottom edge, clicks go through
						+ SOverlay::Slot().VAlign(VAlign_Bottom)
						[
							SAssignNew(Doggo, SPTDoggo)
						]
					]
				]
			]
		]
		]
		// Christmas look: snow on the window's top edge, a light chain along it, a tree and a snowman standing on it (clicks go through)
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SPTChristmas).Part(SPTChristmas::EPart::Roof).Width(WindowWidth)
			.Visibility_Lambda([this]() { return ChristmasLookOn(Sub()) ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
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
	Took(TEXT("window and side panels"));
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
					.BorderImage(White())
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
	CloseInfoPopup(); // a click next to the controls closes the help popup
	// the time bar lies under the menu: a click on it (outside the window) opens the playtime popup
	if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton
		&& !(Window.IsValid() && Window->GetPaintSpaceGeometry().IsUnderLocation(MouseEvent.GetScreenSpacePosition())))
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
	// clicks that no control used land here: drag the window if they are on it
	if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton && Window.IsValid()
		&& Window->GetPaintSpaceGeometry().IsUnderLocation(MouseEvent.GetScreenSpacePosition()))
	{
		bDragging = true;
		Reply.CaptureMouse(SharedThis(this));
	}
	return Reply;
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
	if (APTSubsystem* S = Sub())
	{
		S->GetSettings().LastTab = Index;
		S->SaveSettings();
	}
}

FLinearColor SPTMenu::GetAccent() const
{
	const APTSubsystem* S = Subsystem.Get();
	return S ? const_cast<APTSubsystem*>(S)->GetSettings().Accent : DefaultAccent;
}

// ------------------------------------------------------------------ building blocks

TSharedRef<SWidget> SPTMenu::MakeSidebar()
{
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Box->AddSlot().AutoHeight()[MakeTabButton(QuickTab, TEXT("star"), LOCTEXT("TabQuick", "Quick (favorite switches)"))];
	Box->AddSlot().AutoHeight()[MakeTabButton(0, TEXT("movement"), LOCTEXT("TabMovement", "Movement & Player"))];
	Box->AddSlot().AutoHeight()[MakeTabButton(7, TEXT("teleport"), LOCTEXT("TabTeleport", "Teleport"))];
	Box->AddSlot().AutoHeight()[MakeTabButton(1, TEXT("factory"),  LOCTEXT("TabFactory", "Factory"))];
	Box->AddSlot().AutoHeight()[MakeTabButton(2, TEXT("research"), LOCTEXT("TabResearch", "Research"))];
	Box->AddSlot().AutoHeight()[MakeTabButton(3, TEXT("items"),    LOCTEXT("TabItems", "Items"))];
	Box->AddSlot().AutoHeight()[MakeTabButton(4, TEXT("world"),    LOCTEXT("TabWorld", "World"))];
	Box->AddSlot().AutoHeight()[MakeTabButton(8, TEXT("display"),  LOCTEXT("TabDisplay", "Display & Map"))];
	Box->AddSlot().AutoHeight()[MakeTabButton(5, TEXT("chat"),     LOCTEXT("TabChat", "Chat"))];
	Box->AddSlot().FillHeight(1.f)[SNew(SSpacer)];
	Box->AddSlot().AutoHeight()[MakeTabButton(6, TEXT("settings"), LOCTEXT("TabSettings", "Settings"))];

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
	TSharedPtr<SBorder> Box;
	TSharedPtr<SImage> Image;
	TSharedPtr<SButton> Button;
	TSharedRef<SWidget> Result = SAssignNew(Button, SButton)
		.ButtonStyle(&FlatButton())
		.ToolTipText(Tooltip)
		.OnClicked_Lambda([this, Index]() { SetActiveTab(Index); return FReply::Handled(); })
		// hover: start the animation, it follows IsHovered() until it has arrived
		.OnHovered_Lambda([this]() { StartAnim(); })
		.OnUnhovered_Lambda([this]() { StartAnim(); })
		[
			SAssignNew(Box, SBorder)
			.BorderImage(White())
			.Padding(0.f)
			[
				SNew(SBox)
				.HeightOverride(62.f) // 10 tabs (2.0.1: Quick) in the 660 px window
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				[
					SAssignNew(Image, SImage)
					.Image(Icon(IconName))
					.DesiredSizeOverride(FVector2D(40.f, 40.f))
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
	Tab.Selected = ActiveTab == Index ? 1.f : 0.f;
	ApplyTabVisual(Tab);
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

	return MakeCardFrame(
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Section)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					PermTint(SNew(STextBlock).Text(Title).Font(Font(FontSize::Body, true)).ColorAndOpacity(FSlateColor(TextTitle)), Title, TextTitle)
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
	return SNew(SBorder).BorderImage(White()).BorderBackgroundColor_Lambda([]() { return CardColor(GroupOutline); }).Padding(1.f)
	[
		SNew(SBorder).BorderImage(White()).BorderBackgroundColor_Lambda([]() { return CardColor(GroupBg); }).Padding(FMargin(14.f, 8.f, 14.f, 12.f))
		[
			Body
		]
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
	TSharedPtr<SBorder> Box;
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
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
				[
					SNew(SBorder).BorderImage(White()).Padding(1.f).BorderBackgroundColor(FSlateColor(ControlOutline))
					[
						SAssignNew(Box, SBorder)
						.BorderImage(White())
						.Padding(0.f)
						[
							SNew(SBox).WidthOverride(9.f).HeightOverride(9.f)
						]
					]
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
	TWeakPtr<SBorder> WeakBox = Box;
	TWeakPtr<STextBlock> WeakText = Text;
	uint8 Perm = 0;
	const bool bPerm = FindPerm(Label, Perm);
	AddStateVisual(Getter, [this, WeakBox, WeakText, bPerm, Perm, bCompat, CompatFeature](bool bOn, const FLinearColor& Accent)
	{
		const bool bRed = bCompat && PTCompat::IsOff((EPTCompat)CompatFeature);
		if (TSharedPtr<SBorder> B = WeakBox.Pin()) B->SetBorderBackgroundColor(FSlateColor(bRed ? Danger : bOn ? Accent : ControlBg));
		const bool bPurple = (bPerm && IsPermDeniedHere(Perm));
		if (TSharedPtr<STextBlock> T = WeakText.Pin()) T->SetColorAndOpacity(FSlateColor(bRed ? Danger : HostOnlyLabels.Contains(T.Get()) || bPurple ? HostOnly : bOn ? TextTitle : TextNormal));
	});
	if (bCompat)
	{
		// turned off while the menu is open (developer test button): red at once
		AddStateVisual([CompatFeature]() { return PTCompat::IsOff((EPTCompat)CompatFeature); }, [WeakBox, WeakText](bool bOff, const FLinearColor&)
		{
			if (!bOff) return;
			if (TSharedPtr<SBorder> B = WeakBox.Pin()) B->SetBorderBackgroundColor(FSlateColor(Danger));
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
			]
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
					SNew(SBorder).BorderImage(White()).Padding(1.f).BorderBackgroundColor(FSlateColor(ControlOutline))
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(TAttribute<float>::CreateLambda([Frac]() { return FMath::Max(0.0001f, Frac()); }))
						[
							SNew(SBorder).BorderImage(White()).Padding(0.f)
							.BorderBackgroundColor_Lambda([this]() { return FSlateColor(GetAccent()); })
						]
						+ SHorizontalBox::Slot().FillWidth(TAttribute<float>::CreateLambda([Frac]() { return FMath::Max(0.0001f, 1.f - Frac()); }))
						[
							SNew(SBorder).BorderImage(White()).Padding(0.f).BorderBackgroundColor(FSlateColor(ControlBg))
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
	SAssignNew(Box, SEditableTextBox)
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
}

void SPTMenu::OnMenuHidden()
{
	CloseInfoPopup();
	KeysClearStatus = FText::GetEmpty();
	FinishAnims(); // no half-faded page or lit icon when the menu opens again
	bDragging = false;
	bDraggingDev = false;
	StopQuickDrag(true);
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
	static const FButtonStyle TightStyle = FButtonStyle(DarkButton()).SetNormalPadding(FMargin(0.f)).SetPressedPadding(FMargin(0.f, 1.f, 0.f, 0.f));
	TSharedPtr<SBorder> Box;
	TSharedPtr<STextBlock> Text;
	TSharedRef<SWidget> Result = SNew(SBox).HeightOverride(22.f).MinDesiredWidth(22.f)
		[
			SAssignNew(Box, SBorder).BorderImage(White()).Padding(1.f)
			[
				SNew(SButton)
				.ButtonStyle(&TightStyle)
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
				.BorderImage(White())
				.Padding(1.f)
				[
					SAssignNew(Inner, SBorder)
					.BorderImage(White())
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

TSharedRef<SWidget> SPTMenu::ArrangePage(int32 Page)
{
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
	const TArray<FString>& IconClasses)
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
	TSharedPtr<SBorder> Box;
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
			.BorderImage(White())
			.BorderBackgroundColor(FSlateColor(ControlBg))
			.Padding(FMargin(8.f, 5.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
				[
					SNew(SBorder).BorderImage(White()).Padding(1.f).BorderBackgroundColor(FSlateColor(ControlOutline))
					[
						SAssignNew(Box, SBorder)
						.BorderImage(White())
						[
							SNew(SBox).WidthOverride(10.f).HeightOverride(10.f)
						]
					]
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

	TWeakPtr<SBorder> WeakBox = Box;
	TWeakPtr<STextBlock> WeakName = NameText;
	TWeakPtr<STextBlock> WeakLocked = LockedText;
	TWeakPtr<SImage> WeakIcon = IconImage;
	AddStateVisual(MoveTemp(IsOn),
		[WeakBox, WeakName, WeakIcon](bool bOn, const FLinearColor& Accent)
		{
			if (TSharedPtr<SBorder> B = WeakBox.Pin()) B->SetBorderBackgroundColor(FSlateColor(bOn ? Accent : ControlBg));
			if (TSharedPtr<STextBlock> T = WeakName.Pin()) T->SetColorAndOpacity(FSlateColor(bOn ? TextTitle : TextDim));
			// unchecked: icon faded like in the other filter lists
			if (TSharedPtr<SImage> I = WeakIcon.Pin()) I->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 1.f, 1.f, bOn ? 1.f : 0.35f)));
		});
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
	AddSidePanel(TEXT("Language"), [this]() { return bLanguagePanelOpen; }, MakeLanguagePanel());
	// menu color picker (Settings page)
	AddSidePanel(TEXT("Color"), [this]() { return bColorPanelOpen && ActiveTab == 6; }, MakeColorPanel());
	// resource filter panel
	AddSidePanel(TEXT("ResourceFilter"), [this]() { return bResourceFilterOpen && IsPanelPage(8); }, MakeResourceFilterPanel());
	// creature filters (health bars)
	AddSidePanel(TEXT("EnemyFilter"), [this]() { return bCreatureFilterOpen[0] && IsPanelPage(0); }, MakeCreatureFilterPanel(false));
	AddSidePanel(TEXT("PassiveFilter"), [this]() { return bCreatureFilterOpen[1] && IsPanelPage(0); }, MakeCreatureFilterPanel(true));
	// fly speeds
	AddSidePanel(TEXT("FlySpeeds"), [this]() { return bFlySpeedPanelOpen && ActiveTab == 0; }, MakeFlySpeedPanel());
	// fly keys
	AddSidePanel(TEXT("FlyKeys"), [this]() { return bFlyKeysPanelOpen && IsPanelPage(0); }, MakeFlyKeysPanel());
	// hoverpack values
	AddSidePanel(TEXT("Hoverpack"), [this]() { return bHoverpackPanelOpen && IsPanelPage(0); }, MakeHoverpackPanel());
	// unresearch disclaimer ("Risk")
	AddSidePanel(TEXT("Risk"), [this]() { return bUnresearchRiskOpen && ActiveTab == 2; }, MakeRiskPanel(), false);
	// item favorites (Items page): drag to sort the favorites bar
	AddSidePanel(TEXT("ItemFavorites"), [this]() { return bFavoritesPanelOpen && ActiveTab == 3; }, MakeFavoritesPanel());
	// other players (Teleport page, multiplayer): go to / bring them, block requests, answer keys
	AddSidePanel(TEXT("Players"), [this]() { return bPlayersPanelOpen && ActiveTab == 7; }, MakePlayersPanel());
	// unlimited length kinds (Factory page)
	AddSidePanel(TEXT("Length"), [this]() { return bLengthPanelOpen && IsPanelPage(1); }, MakeLengthPanel());
	// fill / trash list (Factory page)
	AddSidePanel(TEXT("FillTrashList"), [this]() { return bInfListPanelOpen && IsPanelPage(1); }, MakeInfListPanel());
	// vehicles / trains for full speed in curves and uphill (Factory page)
	AddSidePanel(TEXT("VehicleCurves"), [this]() { return bVehSpeedPanelOpen[0] && IsPanelPage(1); }, MakeVehSpeedPanel(0));
	AddSidePanel(TEXT("VehicleSlopes"), [this]() { return bVehSpeedPanelOpen[1] && IsPanelPage(1); }, MakeVehSpeedPanel(1));
	// purity of "All nodes" (Factory page)
	AddSidePanel(TEXT("NodePurity"), [this]() { return bNodePurityPanelOpen && IsPanelPage(1); }, MakeNodePurityPanel());
	// belt tier of the depot upload (Factory page)
	AddSidePanel(TEXT("DepotUpload"), [this]() { return bDepotUploadPanelOpen && IsPanelPage(1); }, MakeDepotUploadPanel());
	// time bar values (Display page)
	AddSidePanel(TEXT("TimeBar"), [this]() { return bTimeBarPanelOpen && IsPanelPage(8); }, MakeTimeBarPanel());
	// machine inspect (Display page)
	AddSidePanel(TEXT("Inspect"), [this]() { return IsInspectPanelOpen(); }, MakeInspectPanel());
	// collectibles filter panel
	AddSidePanel(TEXT("CollectibleFilter"), [this]() { return bCollectibleFilterOpen && IsPanelPage(8); }, MakeCollectibleFilterPanel());
}

void SPTMenu::AddSidePanel(FName Id, TFunction<bool()> IsOpen, TSharedRef<SWidget> Panel, bool bFullHeight)
{
	FPTMenuPanel& New = SidePanels.AddDefaulted_GetRef();
	New.Id = Id;
	New.IsOpen = MoveTemp(IsOpen);
	New.Widget = Panel;
	New.bFullHeight = bFullHeight;
}

TSharedRef<SWidget> SPTMenu::MakeSidePanelLayer()
{
	TSharedRef<SOverlay> Layer = SNew(SOverlay).Visibility(EVisibility::SelfHitTestInvisible); // fills the screen, only the panels take clicks
	for (const FPTMenuPanel& Panel : SidePanels)
	{
		Layer->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			MakeSidePanelSlot(Panel.IsOpen, Panel.Widget.ToSharedRef(), Panel.bFullHeight)
		];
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
		.WidthOverride(SidePanelWidth)
		.MaxDesiredHeight(WindowHeight)
		.Visibility_Lambda([this]() { return bDevWindowOpen && PTDev::IsDeveloper() ? EVisibility::Visible : EVisibility::Collapsed; })
		.RenderTransform_Lambda([this]()
		{
			if (!bDevPlaced) { bDevPlaced = true; DevOffset = WindowOffset + FVector2D((WindowWidth + SidePanelWidth) * 0.5f + SidePanelGap, 0.f); }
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
	return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(WindowOutline)).Padding(1.f)
	[
		SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(ContentBg)).Padding(FMargin(14.f, 10.f))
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
