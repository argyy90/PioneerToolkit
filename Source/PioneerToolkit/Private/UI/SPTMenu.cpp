#include "UI/SPTMenu.h"

#include "PTLog.h"
#include "PTSubsystem.h"
#include "PTPerf.h"
#include "Engine/Texture2D.h"
#include "Resources/FGItemDescriptor.h"
#include "FGInventoryComponent.h"
#include "FGSchematic.h"
#include "UI/PTStyle.h"
#include "UI/SPTFavBar.h"
#include "UI/SPTColorBar.h"
#include "UI/SPTDoggo.h"
#include "UI/SPTRose.h"
#include "UI/SPTIris.h"

#include "Widgets/Images/SImage.h"
#include "Interfaces/IPluginManager.h"
#include "PTLocalization.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Views/STileView.h"
#include "Widgets/Views/STableRow.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Text/STextBlock.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/SlateRenderer.h"

#define LOCTEXT_NAMESPACE "PioneerToolkit"

// "Pioneer Toolkit 1.0.0" with the version from the .uplugin
static FText PT_TitleWithVersion()
{
	FString Version;
	if (TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("PioneerToolkit")))
	{
		Version = Plugin->GetDescriptor().VersionName;
	}
	return FText::FromString(Version.IsEmpty() ? FString(TEXT("Pioneer Toolkit")) : FString::Printf(TEXT("Pioneer Toolkit %s"), *Version));
}

using namespace PTStyle;

namespace
{
	/** the easter egg rose was found: logo and faint rose stay until the game is closed (not saved) */
	bool GRoseFound = false;

	/** how see-through the cards are (slider next to the title, only there once the rose was found; not saved) */
	constexpr float CardMaxSeeThrough = 1.f;
	float GCardSeeThrough = 0.f;

	/** height of Iris (mascot, shows up with the rose). set in the rose bar at the bottom of the window */
	constexpr float IrisMinHeight = 120.f;
	constexpr float IrisMaxHeight = 660.f;
	float GIrisHeight = 335.f;

	/** the player's choices in the rose bar at the bottom of the window (not saved, like the rose itself) */
	bool GIrisHidden = false;   // Iris switched off
	bool GRoseLookOff = false;  // back to the normal look: no rose behind the cards, normal logo
	bool RoseLookOn() { return GRoseFound && !GRoseLookOff; }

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
	}
}

void SPTMenu::Construct(const FArguments& InArgs)
{
	Subsystem = InArgs._Subsystem;
	if (FSlateApplication::IsInitialized()) PreTickHandle = FSlateApplication::Get().OnPreTick().AddSP(this, &SPTMenu::OnSlatePreTick);
	if (APTSubsystem* S = Sub())
	{
		ActiveTab = FMath::Clamp(S->GetSettings().LastTab, 0, 8);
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
	Pages->AddSlot()[MakeMovementPage()];
	Took(TEXT("movement"));
	Pages->AddSlot()[MakeFactoryPage()];
	Took(TEXT("factory"));
	Pages->AddSlot()[MakeResearchPage()];
	Took(TEXT("research"));
	Pages->AddSlot()[MakeItemsPage()];
	Took(TEXT("items"));
	Pages->AddSlot()[MakeWorldPage()];
	Took(TEXT("world"));
	Pages->AddSlot()[MakeChatPage()];
	Took(TEXT("chat"));
	Pages->AddSlot()[MakeSettingsPage()];
	Took(TEXT("settings"));
	Pages->AddSlot()[MakeTeleportPage()]; // index 7, shown second in the sidebar
	Took(TEXT("teleport"));
	Pages->AddSlot()[MakeDisplayPage()]; // index 8, after World
	Took(TEXT("display"));
	if (APTSubsystem* S = Sub())
	{
		BuiltItemCount = S->GetItemList().Num();
		BuiltSchematicCount = S->GetSchematicList().Num();
	}

	// thin multicolor line on top of the window
	TSharedRef<SWidget> TopLine = MakeTopLine();

	ChildSlot
	[
		SNew(SOverlay)
		// language panel, right next to the window like the filter panels
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SBox)
			.WidthOverride(270.f)
			.HeightOverride(660.f)
			.Visibility_Lambda([this]() { return bLanguagePanelOpen ? EVisibility::Visible : EVisibility::Collapsed; })
			.RenderTransform_Lambda([this]() { return TOptional<FSlateRenderTransform>(FSlateRenderTransform(WindowOffset + FVector2D(450.f + 8.f + 135.f, 0.f))); })
			[
				MakeLanguagePanel()
			]
		]
		// menu color picker (Settings page), same place as the other side panels
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SBox)
			.WidthOverride(270.f)
			.HeightOverride(660.f)
			.Visibility_Lambda([this]() { return bColorPanelOpen && ActiveTab == 6 ? EVisibility::Visible : EVisibility::Collapsed; })
			.RenderTransform_Lambda([this]() { return TOptional<FSlateRenderTransform>(FSlateRenderTransform(WindowOffset + FVector2D(450.f + 8.f + 135.f, 0.f))); })
			[
				MakeColorPanel()
			]
		]
		// resource filter panel, right next to the window (moves with it)
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SBox)
			.WidthOverride(270.f)
			.HeightOverride(660.f)
			.Visibility_Lambda([this]() { return bResourceFilterOpen && ActiveTab == 8 ? EVisibility::Visible : EVisibility::Collapsed; })
			.RenderTransform_Lambda([this]() { return TOptional<FSlateRenderTransform>(FSlateRenderTransform(WindowOffset + FVector2D(450.f + 8.f + 135.f, 0.f))); })
			[
				MakeResourceFilterPanel()
			]
		]
		// creature filters (health bars), same place as the resource filter
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SBox)
			.WidthOverride(270.f)
			.HeightOverride(660.f)
			.Visibility_Lambda([this]() { return bCreatureFilterOpen[0] && ActiveTab == 0 ? EVisibility::Visible : EVisibility::Collapsed; })
			.RenderTransform_Lambda([this]() { return TOptional<FSlateRenderTransform>(FSlateRenderTransform(WindowOffset + FVector2D(450.f + 8.f + 135.f, 0.f))); })
			[
				MakeCreatureFilterPanel(false)
			]
		]
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SBox)
			.WidthOverride(270.f)
			.HeightOverride(660.f)
			.Visibility_Lambda([this]() { return bCreatureFilterOpen[1] && ActiveTab == 0 ? EVisibility::Visible : EVisibility::Collapsed; })
			.RenderTransform_Lambda([this]() { return TOptional<FSlateRenderTransform>(FSlateRenderTransform(WindowOffset + FVector2D(450.f + 8.f + 135.f, 0.f))); })
			[
				MakeCreatureFilterPanel(true)
			]
		]
		// fly speeds, same place as the filter panels
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SBox)
			.WidthOverride(270.f)
			.HeightOverride(660.f)
			.Visibility_Lambda([this]() { return bFlySpeedPanelOpen && ActiveTab == 0 ? EVisibility::Visible : EVisibility::Collapsed; })
			.RenderTransform_Lambda([this]() { return TOptional<FSlateRenderTransform>(FSlateRenderTransform(WindowOffset + FVector2D(450.f + 8.f + 135.f, 0.f))); })
			[
				MakeFlySpeedPanel()
			]
		]
		// unresearch disclaimer ("Risk"), same place as the filter panels
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SBox)
			.WidthOverride(270.f)
			.Visibility_Lambda([this]() { return bUnresearchRiskOpen && ActiveTab == 2 ? EVisibility::Visible : EVisibility::Collapsed; })
			.RenderTransform_Lambda([this]() { return TOptional<FSlateRenderTransform>(FSlateRenderTransform(WindowOffset + FVector2D(450.f + 8.f + 135.f, 0.f))); })
			[
				MakeRiskPanel()
			]
		]
		// item favorites (Items page), same place: drag to sort the favorites bar
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SBox)
			.WidthOverride(270.f)
			.HeightOverride(660.f)
			.Visibility_Lambda([this]() { return bFavoritesPanelOpen && ActiveTab == 3 ? EVisibility::Visible : EVisibility::Collapsed; })
			.RenderTransform_Lambda([this]() { return TOptional<FSlateRenderTransform>(FSlateRenderTransform(WindowOffset + FVector2D(450.f + 8.f + 135.f, 0.f))); })
			[
				MakeFavoritesPanel()
			]
		]
		// unlimited length kinds (Factory page), same place
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SBox)
			.WidthOverride(270.f)
			.HeightOverride(660.f)
			.Visibility_Lambda([this]() { return bLengthPanelOpen && ActiveTab == 1 ? EVisibility::Visible : EVisibility::Collapsed; })
			.RenderTransform_Lambda([this]() { return TOptional<FSlateRenderTransform>(FSlateRenderTransform(WindowOffset + FVector2D(450.f + 8.f + 135.f, 0.f))); })
			[
				MakeLengthPanel()
			]
		]
		// fill / trash list (Factory page), same place
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SBox)
			.WidthOverride(270.f)
			.HeightOverride(660.f)
			.Visibility_Lambda([this]() { return bInfListPanelOpen && ActiveTab == 1 ? EVisibility::Visible : EVisibility::Collapsed; })
			.RenderTransform_Lambda([this]() { return TOptional<FSlateRenderTransform>(FSlateRenderTransform(WindowOffset + FVector2D(450.f + 8.f + 135.f, 0.f))); })
			[
				MakeInfListPanel()
			]
		]
		// time bar values (Display page), same place
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SBox)
			.WidthOverride(270.f)
			.HeightOverride(660.f)
			.Visibility_Lambda([this]() { return bTimeBarPanelOpen && ActiveTab == 8 ? EVisibility::Visible : EVisibility::Collapsed; })
			.RenderTransform_Lambda([this]() { return TOptional<FSlateRenderTransform>(FSlateRenderTransform(WindowOffset + FVector2D(450.f + 8.f + 135.f, 0.f))); })
			[
				MakeTimeBarPanel()
			]
		]
		// collectibles filter panel, same place
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SBox)
			.WidthOverride(270.f)
			.HeightOverride(660.f)
			.Visibility_Lambda([this]() { return bCollectibleFilterOpen && ActiveTab == 8 ? EVisibility::Visible : EVisibility::Collapsed; })
			.RenderTransform_Lambda([this]() { return TOptional<FSlateRenderTransform>(FSlateRenderTransform(WindowOffset + FVector2D(450.f + 8.f + 135.f, 0.f))); })
			[
				MakeCollectibleFilterPanel()
			]
		]
		// easter egg: Iris stands left of the window once the rose was found (feet on the window's bottom line, clicks go through)
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SAssignNew(Iris, SPTIris)
			.Height_Lambda([]() { return GIrisHeight; })
			.RenderTransform_Lambda([this]() { return TOptional<FSlateRenderTransform>(FSlateRenderTransform(WindowOffset
				+ FVector2D(-450.f - 6.f - SPTIris::WidthFor(GIrisHeight) * 0.5f, 330.f - GIrisHeight * 0.5f))); })
		]
		+ SOverlay::Slot()
		[
		SNew(SBox)
		.Visibility(EVisibility::SelfHitTestInvisible) // full-screen wrapper must not cover the filter panel
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SAssignNew(Window, SBox)
			.WidthOverride(900.f)
			.HeightOverride(660.f)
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
										+ SOverlay::Slot()
										[
											SNew(SVerticalBox)
											+ SVerticalBox::Slot().FillHeight(1.f)
											.Padding(TAttribute<FMargin>::CreateLambda([]() { return FMargin(24.f, 30.f, 24.f, GRoseFound ? 6.f : 20.f); }))
											[
												Pages.ToSharedRef()
											]
											// easter egg reward: the player decides what of it stays (only there once the rose was found)
											+ SVerticalBox::Slot().AutoHeight()
											[
												MakeRoseBar()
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
										SNew(STextBlock).Visibility(EVisibility::HitTestInvisible).Font(Font(10, true)).ColorAndOpacity(FSlateColor(Hex(150, 150, 150)))
										.Text(PT_TitleWithVersion())
									]
								]
								+ SOverlay::Slot()
								.HAlign(HAlign_Center)
								.VAlign(VAlign_Top)
								.Padding(0.f, 6.f, 0.f, 0.f)
								[
									SNew(SHorizontalBox)
									.Visibility(EVisibility::SelfHitTestInvisible) // only the slider takes clicks
									+ SHorizontalBox::Slot().AutoWidth()
									[
										// FICSIT orange
										SNew(STextBlock).Visibility(EVisibility::HitTestInvisible).Font(Font(11, true)).ColorAndOpacity(FSlateColor(Hex(250, 149, 73)))
										.Text(LOCTEXT("Welcome", "Welcome "))
									]
									+ SHorizontalBox::Slot().AutoWidth()
									[
										SNew(STextBlock)
										.Visibility(EVisibility::HitTestInvisible)
										.Font(Font(11, true))
										.ColorAndOpacity_Lambda([this]() { return FSlateColor(GetAccent()); })
										.Text_Lambda([this]() { const APTSubsystem* S = Sub(); return FText::FromString(S ? S->GetLocalPlayerName() : FString()); })
									]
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
									SNew(SButton)
									.ButtonStyle(&FlatButton())
									.ToolTipText(LOCTEXT("Close", "Close (Esc)"))
									.OnClicked_Lambda([this]() { if (APTSubsystem* S = Sub()) S->RequestCloseMenu(); return FReply::Handled(); })
									[
										SNew(SBox).WidthOverride(22.f).HeightOverride(22.f).HAlign(HAlign_Center).VAlign(VAlign_Center)
										[
											SNew(STextBlock)
											.Text(FText::FromString(TEXT("X")))
											.Font(Font(12, true))
											.ColorAndOpacity_Lambda([this]() { return FSlateColor(Hex(150, 150, 150)); })
										]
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
					SNew(SBorder).BorderImage(White()).BorderBackgroundColor_Lambda([]() { return CardColor(GroupBg); }).Padding(FMargin(12.f, 9.f, 12.f, 11.f))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
						[
							SNew(STextBlock).Font(Font(10, true)).ColorAndOpacity(FSlateColor(TextTitle))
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
	];	Took(TEXT("window and side panels"));
	if (Rose.IsValid()) Rose->MatchTo(RoseBack); // the bloom ends exactly where the backdrop rose lies
	if (RoseLookOn() && RoseBack.IsValid()) RoseBack->ShowAsBackdrop(); // menu built again after the rose was found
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
		// hidden extra: Shift held on the 5th click always brings the rose (on purpose, not mentioned anywhere)
		const bool bForceRose = FSlateApplication::Get().GetModifierKeys().IsShiftDown();
		// 20 % rose, 80 % doggo; once the rose was found (until the game is closed) always the doggo
		if (Rose.IsValid() && (bForceRose || (!GRoseFound && FMath::FRand() < 0.2f)))
		{
			GRoseFound = true;
			GRoseLookOff = false; // a new rose brings everything back
			GIrisHidden = false;
			TWeakPtr<SImage> WeakLogo = LogoImage;
			TWeakPtr<SPTRose> WeakBack = RoseBack;
			TWeakPtr<SPTIris> WeakIris = Iris;
			Rose->Bloom([WeakLogo, WeakBack, WeakIris]()
			{
				if (TSharedPtr<SPTIris> I = WeakIris.Pin()) I->Show(true);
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
		if (Key == EKeys::Escape || Key == S->GetSettings().MenuKey)
		{
			S->RequestCloseMenu();
		}
	}
	return FReply::Handled();
}

FReply SPTMenu::OnPreviewKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (CapturingBinding < 0) return FReply::Unhandled();
	const FKey Key = InKeyEvent.GetKey();
	if (Key != EKeys::Escape)
	{
		if (APTSubsystem* S = Sub())
		{
			KeyMessage = S->SetBinding(CapturingBinding, Key);
			KeyMessageIndex = KeyMessage.IsEmpty() ? -1 : CapturingBinding;
			KeyMessageTime = FPlatformTime::Seconds();
		}
	}
	CapturingBinding = -1;
	return FReply::Handled();
}

namespace
{
	// shrinks a label when a translation is wider than its slot (never enlarges)
	TSharedRef<SWidget> FitText(TSharedRef<SWidget> Content, EHorizontalAlignment HAlign = HAlign_Center)
	{
		return SNew(SScaleBox)
			.Stretch(EStretch::ScaleToFit)
			.StretchDirection(EStretchDirection::DownOnly)
			.HAlign(HAlign)
			.VAlign(VAlign_Center)
			[Content];
	}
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
				FitText(SNew(STextBlock).Text(Label).Font(Font(10)).ColorAndOpacity(FSlateColor(TextNormal)), HAlign_Left)
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox).WidthOverride(150.f).HeightOverride(30.f)
				[
					SNew(SBorder)
					.BorderImage(White())
					.Padding(1.f)
					.BorderBackgroundColor_Lambda([this, Index]() { return FSlateColor(CapturingBinding == Index ? GetAccent() : ControlOutline); })
					[
						SNew(SButton)
						.ButtonStyle(&DarkButton())
						.ContentPadding(FMargin(6.f, 0.f)) // the style's padding cut the key name off at the bottom
						.HAlign(HAlign_Center)
						.VAlign(VAlign_Center)
						.OnClicked_Lambda([this, Index]()
						{
							CapturingBinding = CapturingBinding == Index ? -1 : Index;
							return FReply::Handled().SetUserFocus(SharedThis(this), EFocusCause::SetDirectly);
						})
						[
							SNew(STextBlock)
							.Font(Font(10, true))
							.ColorAndOpacity_Lambda([this, Index]() { return FSlateColor(CapturingBinding == Index ? GetAccent() : TextTitle); })
							.Text_Lambda([this, Index]()
							{
								if (CapturingBinding == Index) return LOCTEXT("PressKey", "Press a key...");
								const APTSubsystem* S = Sub();
								if (!S) return FText::GetEmpty();
								const FKey Key = S->GetBinding(Index);
								return Key.IsValid() ? Key.GetDisplayName() : LOCTEXT("NoKey", "None");
							})
						]
					]
				]
			]
			]
			// "Y is already used by ..." under the row, for a few seconds
			+ SVerticalBox::Slot().AutoHeight().Padding(21.f, 3.f, 0.f, 0.f)
			[
				SNew(STextBlock)
				.Font(Font(9)).ColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.6f, 0.15f)))
				.WrapTextAt(330.f)
				.Visibility_Lambda([this, Index]() { return KeyMessageIndex == Index && FPlatformTime::Seconds() - KeyMessageTime < 6.0 ? EVisibility::Visible : EVisibility::Collapsed; })
				.Text_Lambda([this]() { return KeyMessage; })
			]
		];
}

FReply SPTMenu::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	FReply Reply = FReply::Handled().SetUserFocus(SharedThis(this), EFocusCause::Mouse);
	CloseInfoPopup(); // a click next to the controls closes the help popup
	// the time bar lies under the menu: a click on its Session value (outside the window) opens the playtime popup
	if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton
		&& !(Window.IsValid() && Window->GetPaintSpaceGeometry().IsUnderLocation(MouseEvent.GetScreenSpacePosition())))
	{
		if (APTSubsystem* S = Sub())
		{
			if (S->HandleTimeBarClick(MouseEvent.GetScreenSpacePosition())) return Reply;
		}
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
	return S ? const_cast<APTSubsystem*>(S)->GetSettings().Accent : Hex(0, 210, 225);
}

// ------------------------------------------------------------------ building blocks

TSharedRef<SWidget> SPTMenu::MakeSidebar()
{
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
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
				.HeightOverride(68.f)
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

	return SNew(SBorder).BorderImage(White()).BorderBackgroundColor_Lambda([]() { return CardColor(GroupOutline); }).Padding(1.f)
	[
		SNew(SBorder).BorderImage(White()).BorderBackgroundColor_Lambda([]() { return CardColor(GroupBg); }).Padding(FMargin(14.f, 8.f, 14.f, 12.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text(Title).Font(Font(10, true)).ColorAndOpacity(FSlateColor(TextTitle))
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
			]
		]
	];
}

TSharedRef<SWidget> SPTMenu::MakeToggle(const FText& Label, TFunction<bool()> Getter, TFunction<void(bool)> Setter, const FText& Tooltip)
{
	// no per-frame bindings: the colors are set by RefreshStateVisuals (click, menu shown, 4x per second while open)
	TSharedPtr<SBorder> Box;
	TSharedPtr<STextBlock> Text;
	TSharedRef<SWidget> Result = SNew(SButton)
		.ButtonStyle(&FlatButton())
		.ToolTipText(Tooltip.IsEmpty() ? TAttribute<FText>() : TAttribute<FText>(Tooltip))
		.OnClicked_Lambda([this, Getter, Setter]()
		{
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
					.Font(Font(10)), HAlign_Left)
				]
			]
		];
	TWeakPtr<SBorder> WeakBox = Box;
	TWeakPtr<STextBlock> WeakText = Text;
	AddStateVisual(Getter, [WeakBox, WeakText](bool bOn, const FLinearColor& Accent)
	{
		if (TSharedPtr<SBorder> B = WeakBox.Pin()) B->SetBorderBackgroundColor(FSlateColor(bOn ? Accent : ControlBg));
		if (TSharedPtr<STextBlock> T = WeakText.Pin()) T->SetColorAndOpacity(FSlateColor(bOn ? TextTitle : TextNormal));
	});
	return Result;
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
			FitText(SNew(STextBlock).Text(Label).Font(Font(10, true)).ColorAndOpacity(FSlateColor(TextNormal)))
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
				FitText(SNew(STextBlock).Text(Label).Font(Font(10)).ColorAndOpacity(FSlateColor(TextNormal)), HAlign_Left)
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
			SNew(STextBlock).Text(Label).Font(Font(10)).ColorAndOpacity(FSlateColor(TextNormal))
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
			.Font(Font(9, true))
			.ColorAndOpacity(FSlateColor(TextTitle))
		];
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
	const FSlateFontInfo TextFont = Font(10);
	const FSlateFontInfo NameFont = Font(10, true);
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
	NextToggleRefresh = FPlatformTime::Seconds() + 0.25;
	// lists that can change while the menu is closed: the teleport list follows its revision in Tick,
	// the item grid shows favorites first
	if (const APTSubsystem* S = Sub())
	{
		if (S->GetFavoritesRevision() != ItemGridFavoritesRevision) bItemGridDirty = true;
	}
}

void SPTMenu::OnMenuHidden()
{
	CloseInfoPopup();
	FinishAnims(); // no half-faded page or lit icon when the menu opens again
	CapturingBinding = -1; // a key capture must not survive closing
	bDragging = false;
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

/** a path for display without the user's own folders: C:/Users/<name>/AppData/Local/... -> %LOCALAPPDATA%/... */
static FString PT_ShortPath(const FString& Path)
{
	FString Full = FPaths::ConvertRelativePathToFull(Path);
	FPaths::NormalizeFilename(Full);
	FString Local = FPlatformMisc::GetEnvironmentVariable(TEXT("LOCALAPPDATA"));
	FPaths::NormalizeFilename(Local);
	if (!Local.IsEmpty() && Full.StartsWith(Local, ESearchCase::IgnoreCase)) return TEXT("%LOCALAPPDATA%") + Full.Mid(Local.Len());
	return Full;
}

TSharedRef<SWidget> SPTMenu::MakeNote(const FText& Text)
{
	// always visible small text (lists, command overview)
	return SNew(SBox)
		.Padding(FMargin(0.f, 4.f))
		[
			SNew(STextBlock).Text(Text).Font(Font(9)).ColorAndOpacity(FSlateColor(TextDim)).AutoWrapText(true)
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
					SAssignNew(Text, STextBlock).Text(Label).Font(Font(9, true))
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
				SNew(STextBlock).Text(Label).Font(Font(10)).ColorAndOpacity(FSlateColor(TextNormal))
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
						.Font(Font(10, true))
						.Text_Lambda([bArmed, ButtonText]() { return *bArmed ? NSLOCTEXT("PioneerToolkit", "T_Sure", "Sure?") : ButtonText; })
						.ColorAndOpacity_Lambda([bArmed]() { return FSlateColor(*bArmed ? Hex(255, 170, 60) : TextNormal); }))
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
						SNew(STextBlock).Text(FText::FromString(Prefix + FString::FromInt(Value))).Font(Font(10, true)).ColorAndOpacity(FSlateColor(TextTitle))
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

// ------------------------------------------------------------------ pages

#define PT_SUB_CALL(Expr, Fallback) [this]() { APTSubsystem* S = Sub(); return S ? (Expr) : (Fallback); }
#define PT_SUB_SET(Func) [this](bool b) { if (APTSubsystem* S = Sub()) S->Func(b); }

TSharedRef<SWidget> SPTMenu::MakeFlyPresetRow()
{
	TSharedRef<SWrapBox> Row = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(6.f, 6.f));
	APTSubsystem* S = Sub();
	if (!S) return Row;

	const TArray<FPTFlyPreset>& Presets = S->GetSettings().FlyPresets;
	for (int32 i = 0; i < Presets.Num(); ++i)
	{
		const FPTFlyPreset P = Presets[i];
		Row->AddSlot()
		[
			SNew(SButton)
			.ButtonStyle(&FlatButton())
			.OnClicked_Lambda([this, i]() { if (APTSubsystem* Sx = Sub()) Sx->SetFlyPresetIndex(i); return FReply::Handled(); })
			[
				SNew(SBorder)
				.BorderImage(White())
				.Padding(1.f)
				.BorderBackgroundColor_Lambda([this, i]()
				{
					const APTSubsystem* Sx = Sub();
					return FSlateColor(Sx && Sx->GetFlyPresetIndex() == i ? GetAccent() : ControlOutline);
				})
				[
					SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(ControlBg)).Padding(FMargin(10.f, 4.f))
					[
						SNew(STextBlock)
						.Text(P.GetDisplayLabel())
						.Font(Font(10, true))
						.ColorAndOpacity(FSlateColor(P.Color))
					]
				]
			]
		];
	}
	return Row;
}

TSharedRef<SWidget> SPTMenu::MakeFlySpeedPanel()
{
	// slider position 0..1 on a log scale: 1 m/s .. 1000 m/s, so slow speeds are as easy to set as fast ones
	const float LogMax = FMath::Loge(FPTFlyPreset::MaxSpeed / FPTFlyPreset::MinSpeed);
	auto ToSpeed = [LogMax](float T)
	{
		const float Raw = FPTFlyPreset::MinSpeed * FMath::Exp(FMath::Clamp(T, 0.f, 1.f) * LogMax);
		const float Step = Raw < 20.f ? 1.f : Raw < 100.f ? 5.f : Raw < 400.f ? 10.f : 50.f;
		return FMath::Clamp(FMath::RoundToFloat(Raw / Step) * Step, FPTFlyPreset::MinSpeed, FPTFlyPreset::MaxSpeed);
	};
	auto ToPos = [LogMax](float Speed) { return FMath::Loge(FMath::Max(Speed, FPTFlyPreset::MinSpeed) / FPTFlyPreset::MinSpeed) / LogMax; };

	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	if (const APTSubsystem* S = Sub())
	{
		const TArray<FPTFlyPreset>& Presets = S->GetSettings().FlyPresets;
		for (int32 i = 0; i < Presets.Num(); ++i)
		{
			const FPTFlyPreset P = Presets[i];
			auto GetSpeed = [this, i]() { const APTSubsystem* Sx = Sub(); return Sx && Sx->GetSettings().FlyPresets.IsValidIndex(i) ? Sx->GetSettings().FlyPresets[i].Speed : 0.f; };
			List->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
			[
				SNew(SBox).Padding(FMargin(-21.f, 0.f, 0.f, 0.f)) // the slider indents like in a card, the panel does not
				[
					MakeSlider(P.GetDisplayLabel(), 0.f, 1.f,
						[GetSpeed, ToPos]() { return ToPos(GetSpeed()); },
						[this, i, ToSpeed](float T) { if (APTSubsystem* Sx = Sub()) Sx->SetFlyPresetSpeed(i, ToSpeed(T)); },
						[GetSpeed, P](float) { return FText::Format(LOCTEXT("FlySpeedValue", "{0} m/s  ·  sprint {1} m/s"),
							FText::AsNumber(FMath::RoundToInt(GetSpeed())), FText::AsNumber(FMath::RoundToInt(GetSpeed() * P.SprintMultiplier))); })
				]
			];
		}
	}

	return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(WindowOutline)).Padding(1.f)
	[
		SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(ContentBg)).Padding(FMargin(14.f, 10.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
				[
					SNew(STextBlock).Text(LOCTEXT("FlySpeedPanelTitle", "Fly speeds")).Font(Font(10, true)).ColorAndOpacity(FSlateColor(TextTitle))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					MakeInfoButton(LOCTEXT("FlySpeedPanelTitle", "Fly speeds"), LOCTEXT("FlySpeedPanelInfo", "Speed of each preset, saved right away.\nSprint: its speed is shown under each slider.\nMaximum: 1000 m/s, faster than that the game can not load the world in time."))
				]
				+ SHorizontalBox::Slot().FillWidth(1.f)[SNew(SSpacer)]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SButton)
					.ButtonStyle(&FlatButton())
					.ToolTipText(LOCTEXT("ResFilterClose", "Close"))
					.OnClicked_Lambda([this]() { bFlySpeedPanelOpen = false; CloseInfoPopup(); return FReply::Handled(); })
					[
						SNew(STextBlock).Text(FText::FromString(TEXT("X"))).Font(Font(11, true)).ColorAndOpacity(FSlateColor(Hex(150, 150, 150)))
					]
				]
			]
			+ SVerticalBox::Slot().FillHeight(1.f)[SNew(SScrollBox) + SScrollBox::Slot()[List]]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
			[
				SNew(SBox).HeightOverride(28.f)[MakeButton(LOCTEXT("FlySpeedReset", "Default speeds"), [this]() { if (APTSubsystem* S = Sub()) S->ResetFlyPresetSpeeds(); })]
			]
		]
	];
}

TSharedRef<SWidget> SPTMenu::MakeMovementPage()
{
	auto MakeFlyBarToggle = [this](const FText& Label, bool FPTSettings::* Member)
	{
		return MakeToggle(Label,
			[this, Member]() { APTSubsystem* S = Sub(); return S ? S->GetSettings().*Member : false; },
			[this, Member](bool b) { if (APTSubsystem* S = Sub()) { S->GetSettings().*Member = b; S->SaveSettings(); } });
	};

	// button at the right of a row (opens a side panel), same size as "Types" / "Filter" in the other cards
	auto PanelButton = [this](const FText& Label, const FText& Tip, TFunction<void()> OnClick, TFunction<bool()> IsOn) -> TSharedRef<SWidget>
	{
		TSharedPtr<SBorder> Box;
		TSharedPtr<STextBlock> Text;
		TSharedRef<SWidget> Result = SNew(SBox).WidthOverride(80.f).HeightOverride(28.f)
		[
			SAssignNew(Box, SBorder)
			.BorderImage(White())
			.Padding(1.f)
			[
				SNew(SButton)
				.ButtonStyle(&DarkButton())
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				.ContentPadding(FMargin(4.f, 0.f))
				.ToolTipText(Tip)
				.OnClicked_Lambda([this, OnClick]() { OnClick(); RefreshStateVisuals(); return FReply::Handled(); })
				[
					FitText(SAssignNew(Text, STextBlock).Text(Label).Font(Font(10, true)))
				]
			]
		];
		AddAccentOnOff(Box, Text, IsOn);
		return Result;
	};
	// "Fly speed" + Edit (like "Heal me" + Heal), the preset buttons and the speed of the active one, all at the text column
	auto FlySpeedBlock = [this, PanelButton]() -> TSharedRef<SWidget>
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(21.f, 0.f, 8.f, 0.f)
				[
					FitText(SNew(STextBlock).Text(LOCTEXT("FlySpeed", "Fly speed")).Font(Font(10)).ColorAndOpacity(FSlateColor(TextNormal)), HAlign_Left)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					PanelButton(LOCTEXT("FlySpeedEdit", "Edit"), LOCTEXT("FlySpeedEditTip", "Change the speed of each preset"),
						[this]() { const bool bOpen = !bFlySpeedPanelOpen; CloseSidePanels(); bFlySpeedPanelOpen = bOpen; CloseInfoPopup(); },
						[this]() { return bFlySpeedPanelOpen; })
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(21.f, 4.f, 0.f, 4.f)[MakeFlyPresetRow()]
			+ SVerticalBox::Slot().AutoHeight().Padding(21.f, 0.f, 0.f, 0.f)
			[
				SNew(STextBlock)
				.Font(Font(9))
				.ColorAndOpacity(FSlateColor(TextDim))
				.Text_Lambda([this]()
				{
					const APTSubsystem* S = Sub();
					const FPTFlyPreset* P = S ? S->GetActiveFlyPreset() : nullptr;
					if (!P) return FText::GetEmpty();
					return FText::Format(LOCTEXT("FlySpeedInfo", "{0} m/s  ·  sprint {1} m/s"),
						FText::AsNumber(FMath::RoundToInt(P->Speed)), FText::AsNumber(FMath::RoundToInt(P->Speed * P->SprintMultiplier)));
				})
			];
	};
	auto FlyToggle = [this]() { return MakeToggle(LOCTEXT("Fly", "Fly"), PT_SUB_CALL(S->IsFlyEnabled(), false), PT_SUB_SET(SetFly), LOCTEXT("TipSetFly", "Fly freely (double-tap Space after landing)")); };
	auto NoClipToggle = [this]() { return MakeToggle(LOCTEXT("NoClip", "No clip"), PT_SUB_CALL(S->IsNoClip(), false), PT_SUB_SET(SetNoClip), LOCTEXT("TipSetNoClip", "Fly through walls and terrain (only while flying)")); };
	auto FlyHudToggle = [this]() { return MakeToggle(LOCTEXT("ShowFlyHud", "Show fly indicator"), PT_SUB_CALL(S->GetShowFlyHud(), false), PT_SUB_SET(SetShowFlyHud), LOCTEXT("TipSetShowFlyHud", "Fly state and speed at the left of the screen")); };
	auto FlyBarToggles = [this, MakeFlyBarToggle]() -> TSharedRef<SWidget>
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f)[MakeFlyBarToggle(LOCTEXT("FlyBarShow", "Show"), &FPTSettings::bFlyBarVisible)]
			+ SHorizontalBox::Slot().FillWidth(1.f)[MakeFlyBarToggle(LOCTEXT("FlyBarLock", "Lock"), &FPTSettings::bFlyBarLocked)]
			+ SHorizontalBox::Slot().FillWidth(1.f)[MakeFlyBarToggle(LOCTEXT("FlyBarVertical", "Vertical"), &FPTSettings::bFlyBarVertical)];
	};

	// Fly: switches first, then the speed (same order as the other cards: switches, then rows with a button)
	TSharedRef<SWidget> Fly = MakeGroup(LOCTEXT("GrpFly", "Fly"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[FlyToggle()]
		+ SVerticalBox::Slot().AutoHeight()[NoClipToggle()]
		+ SVerticalBox::Slot().AutoHeight()[FlyHudToggle()]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[FlySpeedBlock()]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("FlyHint", "Fly again: after landing, double-tap Space.\nNo clip: fly through walls and terrain. Only works while flying, on its own it does nothing (you would fall through the floor).\nKey: fly on / off can have its own key (Settings, Keys).\nChat: !fly, !fly on/off, !fly <s|m|f|vf>, !flyspeeds"))]);

	// Fly bar: its own card, built like "Teleport bar"
	TSharedRef<SWidget> FlyBar = MakeGroup(LOCTEXT("GrpFlyBar", "Fly bar"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[FlyBarToggles()]
		+ SVerticalBox::Slot().AutoHeight()[MakeBarSizeSliders(&FPTSettings::FlyBarWidth, &FPTSettings::FlyBarHeight)]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("FlyBarInfo", "Fly bar: fly on/off and speed buttons on screen.\nMove: drag it by the colored strip."))]);


	TSharedRef<SWidget> Player = MakeGroup(LOCTEXT("GrpPlayer", "Player"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("Invincible", "Invincible"), PT_SUB_CALL(S->IsGod(), false), PT_SUB_SET(SetGod), LOCTEXT("TipSetGod", "You take no damage at all"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeLabeledButton(LOCTEXT("Heal", "Heal me"), LOCTEXT("HealBtn", "Heal"), [this]() { if (APTSubsystem* S = Sub()) S->HealPlayer(); })]
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("NoFallDamage", "No fall damage"), PT_SUB_CALL(S->GetNoFallDamage(), false), PT_SUB_SET(SetNoFallDamage), LOCTEXT("TipSetNoFallDamage", "Falling never hurts"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("NoRadiation", "No radiation"), PT_SUB_CALL(S->GetNoRadiation(), false), PT_SUB_SET(SetNoRadiation), LOCTEXT("TipSetNoRadiation", "Radiation does not damage you"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("HoverpackRange", "Hoverpack range 500 m"), PT_SUB_CALL(S->GetHoverpackRange(), false), PT_SUB_SET(SetHoverpackRange), LOCTEXT("TipSetHoverpackRange", "The hoverpack keeps its power connection up to 500 m away"))]
);

	// toggle + "Filter" button, like "Show all resources on map"
	auto CreatureRow = [this](bool bPassive, TSharedRef<SWidget> Toggle) -> TSharedRef<SWidget>
	{
		const int32 Index = bPassive ? 1 : 0;
		TSharedPtr<SBorder> FilterBox;
		TSharedPtr<STextBlock> FilterText;
		TSharedRef<SWidget> Row = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Toggle]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(80.f).HeightOverride(28.f)
				[
					SAssignNew(FilterBox, SBorder)
					.BorderImage(White())
					.Padding(1.f)
					[
						SNew(SButton)
						.ButtonStyle(&DarkButton())
						.HAlign(HAlign_Center)
						.VAlign(VAlign_Center)
						.ContentPadding(0.f)
						.OnClicked_Lambda([this, Index, bPassive]()
						{
							const bool bOpen = !bCreatureFilterOpen[Index];
							CloseSidePanels();
							bCreatureFilterOpen[Index] = bOpen;
							if (bOpen) RebuildCreatureFilter(bPassive);
							RefreshStateVisuals();
							return FReply::Handled();
						})
						[
							SAssignNew(FilterText, STextBlock).Text(LOCTEXT("CreatureFilter", "Filter")).Font(Font(10, true))
						]
					]
				]
			];
		AddAccentOnOff(FilterBox, FilterText, [this, Index]() { return bCreatureFilterOpen[Index]; });
		return Row;
	};

	TSharedRef<SWidget> Combat = MakeGroup(LOCTEXT("GrpCombat", "Combat"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("OneHitKill", "One hit kill (creatures)"), PT_SUB_CALL(S->GetOneHitKill(), false), PT_SUB_SET(SetOneHitKill), LOCTEXT("TipSetOneHitKill", "Creatures die from your first hit"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("NoAmmo", "No ammo"), PT_SUB_CALL(S->GetNoAmmo(), false), PT_SUB_SET(SetNoAmmo), LOCTEXT("TipSetNoAmmo", "Rifle, rebar gun and nobelisk never run out, reloading works as usual"))]
		+ SVerticalBox::Slot().AutoHeight()[CreatureRow(false, MakeToggle(LOCTEXT("ShowEnemyHealth", "Show enemy health"), PT_SUB_CALL(S->GetShowEnemyHealth(), false), PT_SUB_SET(SetShowEnemyHealth), LOCTEXT("TipSetShowEnemyHealth", "Health bar above creatures that attack")))]
		+ SVerticalBox::Slot().AutoHeight()[CreatureRow(true, MakeToggle(LOCTEXT("ShowFriendlyHealth", "Show passive creature health"), PT_SUB_CALL(S->GetShowFriendlyHealth(), false), PT_SUB_SET(SetShowFriendlyHealth), LOCTEXT("TipSetShowFriendlyHealth", "Pink health bar above passive creatures")))]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("EnemyHealthInfo", "No ammo: rifle, rebar gun and nobelisk never run out.\nHealth bars: creatures within 120 m, pink = passive.\nFilter: which creatures, name and numbers."))]);


	return MakeTwoColumns(
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)[Fly]
		+ SVerticalBox::Slot().AutoHeight()[FlyBar],
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)[Player]
		+ SVerticalBox::Slot().AutoHeight()[Combat]);
}

namespace
{
	// drag lists (teleports, favorites): number of rows whose middle is above the cursor (positions from the last drawn frame)
	int32 CountRowsAbove(const TArray<TSharedPtr<SWidget>>& Rows, float CursorY)
	{
		int32 Above = 0;
		for (const TSharedPtr<SWidget>& Row : Rows)
		{
			if (!Row.IsValid()) continue;
			const FGeometry& G = Row->GetPaintSpaceGeometry();
			if (G.GetAbsolutePosition().Y + G.GetAbsoluteSize().Y * 0.5f < CursorY) ++Above;
		}
		return Above;
	}

	// near the top / bottom edge of a list while dragging: scroll (faster the further out)
	void DragAutoScroll(const TSharedPtr<SScrollBox>& Scroll, float CursorY, float DeltaTime)
	{
		if (!Scroll.IsValid()) return;
		const FGeometry& Geo = Scroll->GetPaintSpaceGeometry();
		const float Top = Geo.GetAbsolutePosition().Y;
		const float Height = Geo.GetAbsoluteSize().Y;
		const float Edge = 30.f * FMath::Max(Geo.Scale, 0.01f);
		float Speed = 0.f;
		if (CursorY < Top + Edge) Speed = -FMath::Min((Top + Edge - CursorY) / Edge, 2.f);
		else if (CursorY > Top + Height - Edge) Speed = FMath::Min((CursorY - (Top + Height - Edge)) / Edge, 2.f);
		if (Speed == 0.f || Height <= 1.f) return;
		Scroll->SetScrollOffset(FMath::Clamp(Scroll->GetScrollOffset() + Speed * 400.f * DeltaTime, 0.f, Scroll->GetScrollOffsetOfEnd()));
	}
}

TSharedRef<SWidget> SPTMenu::MakeDragGrip(const FText& Tooltip, TFunction<void()> OnGrab)
{
	// 3 x 3 dots; the whole (invisible) box can be grabbed
	auto Dot = []() -> TSharedRef<SWidget>
	{
		return SNew(SBox).WidthOverride(3.f).HeightOverride(3.f)
			[
				SNew(SImage).Image(White()).ColorAndOpacity(FSlateColor(TextDim))
			];
	};
	auto DotRow = [&Dot]() -> TSharedRef<SWidget>
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 3.f, 0.f)[Dot()]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 3.f, 0.f)[Dot()]
			+ SHorizontalBox::Slot().AutoWidth()[Dot()];
	};
	return SNew(SBorder)
		.BorderImage(White())
		.BorderBackgroundColor(FSlateColor(FLinearColor::Transparent))
		.Padding(FMargin(7.f, 0.f))
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		.Cursor(EMouseCursor::GrabHand)
		.ToolTipText(Tooltip)
		.OnMouseButtonDown_Lambda([OnGrab](const FGeometry&, const FPointerEvent& MouseEvent)
		{
			if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
			OnGrab(); // no mouse capture (the menu's input mode would release it): followed in OnSlatePreTick
			return FReply::Handled();
		})
		[
			SNew(SBox).HeightOverride(28.f).VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 3.f)[DotRow()]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 3.f)[DotRow()]
				+ SVerticalBox::Slot().AutoHeight()[DotRow()]
			]
		];
}

TSharedRef<SWidget> SPTMenu::MakeInfListPanel()
{
	SAssignNew(InfList, SVerticalBox);
	SAssignNew(InfFilterBox, SVerticalBox)
	+ SVerticalBox::Slot().AutoHeight()
	[
		SNew(SBorder).BorderImage(White()).Padding(1.f).BorderBackgroundColor(FSlateColor(ControlOutline))
		[
			SAssignNew(InfTypeCombo, SComboBox<TSharedPtr<FPTInfTypeOption>>)
			.OptionsSource(&InfTypeOptions)
			.ButtonStyle(&DarkButton())
			.ContentPadding(FMargin(8.f, 4.f))
			.MaxListHeight(420.f)
			.ToolTipText(LOCTEXT("TipInfListType", "Show only one kind of machine"))
			.OnGenerateWidget_Lambda([this](TSharedPtr<FPTInfTypeOption> Option) -> TSharedRef<SWidget>
			{
				return SNew(SBox).Padding(FMargin(6.f, 3.f))
				[
					SNew(STextBlock).Text(Option.IsValid() ? Option->Label : FText::GetEmpty()).Font(Font(10)).ColorAndOpacity(FSlateColor(TextNormal))
				];
			})
			.OnSelectionChanged_Lambda([this](TSharedPtr<FPTInfTypeOption> Option, ESelectInfo::Type Info)
			{
				if (Info == ESelectInfo::Direct || !Option.IsValid()) return; // set by RebuildInfList itself
				InfListFilter = Option->Type;
				InfListRevision = -1; // rebuilt before the next frame, not inside the click
			})
			[
				SAssignNew(InfTypeComboText, STextBlock).Font(Font(10, true)).ColorAndOpacity(FSlateColor(TextNormal))
			]
		]
	]
	+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
	[
		SAssignNew(InfStopTypeBox, SBox)
	];

	return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(WindowOutline)).Padding(1.f)
	[
		SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(ContentBg)).Padding(FMargin(14.f, 10.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
				[
					SNew(STextBlock).Text(LOCTEXT("GrpFillTrash", "Fill / trash")).Font(Font(10, true)).ColorAndOpacity(FSlateColor(TextTitle))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					MakeInfoButton(LOCTEXT("GrpFillTrash", "Fill / trash"), LOCTEXT("InfListInfo3", "Shows every machine, container and vehicle that is kept full or emptied.\nDropdown: show only one kind of machine.\nX: stops this one. Stop all of a type: below the dropdown."))
				]
				+ SHorizontalBox::Slot().FillWidth(1.f)
				[
					SNew(SSpacer)
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SButton)
					.ButtonStyle(&FlatButton())
					.ToolTipText(LOCTEXT("ResFilterClose", "Close"))
					.OnClicked_Lambda([this]() { bInfListPanelOpen = false; CloseInfoPopup(); RefreshStateVisuals(); return FReply::Handled(); })
					[
						SNew(STextBlock).Text(FText::FromString(TEXT("X"))).Font(Font(11, true)).ColorAndOpacity(FSlateColor(Hex(150, 150, 150)))
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
			[
				InfFilterBox.ToSharedRef()
			]
			+ SVerticalBox::Slot().FillHeight(1.f)
			[
				SNew(SScrollBox)
				+ SScrollBox::Slot()
				[
					InfList.ToSharedRef()
				]
			]
		]
	];
}

void SPTMenu::RebuildInfList()
{
	APTSubsystem* S = Sub();
	if (!S || !InfList.IsValid()) return;
	InfListRevision = S->GetInfRevision();
	InfList->ClearChildren();
	InfListBrushes.Reset();

	// machine types that have jobs (in the order they first appear), with their count
	TArray<TPair<UClass*, int32>> Types;
	for (const FPTInfEntry& Entry : S->GetInfEntries())
	{
		if (Entry.Mode == EPTInfMode::None || !Entry.Building.IsValid()) continue;
		UClass* Type = Entry.Building->GetClass();
		TPair<UClass*, int32>* Found = Types.FindByPredicate([Type](const TPair<UClass*, int32>& P) { return P.Key == Type; });
		if (Found) ++Found->Value; else Types.Add(TPair<UClass*, int32>(Type, 1));
	}
	UClass* Filter = InfListFilter.Get();
	if (Filter && !Types.ContainsByPredicate([Filter](const TPair<UClass*, int32>& P) { return P.Key == Filter; }))
	{
		Filter = nullptr; // no jobs of that type left: back to all
		InfListFilter.Reset();
	}

	// dropdown: All + the types, sorted by name (built once, only the options change here)
	auto NameOf = [S](UClass* Type)
	{
		for (const FPTInfEntry& Entry : S->GetInfEntries()) if (Entry.Building.IsValid() && Entry.Building->GetClass() == Type) return S->GetInfBuildingName(Entry.Building.Get());
		return FText::GetEmpty();
	};
	int32 Total = 0;
	for (const TPair<UClass*, int32>& Type : Types) Total += Type.Value;
	InfTypeOptions.Reset();
	TSharedPtr<FPTInfTypeOption> All = MakeShared<FPTInfTypeOption>();
	All->Label = FText::Format(LOCTEXT("InfListTypeCount", "{0} ({1})"), LOCTEXT("InfListAll", "All"), FText::AsNumber(Total));
	InfTypeOptions.Add(All);
	TSharedPtr<FPTInfTypeOption> Selected = All;
	TArray<TSharedPtr<FPTInfTypeOption>> TypeOptions;
	FText FilterName;
	for (const TPair<UClass*, int32>& Type : Types)
	{
		TSharedPtr<FPTInfTypeOption> Option = MakeShared<FPTInfTypeOption>();
		Option->Type = Type.Key;
		const FText Name = NameOf(Type.Key);
		Option->Label = FText::Format(LOCTEXT("InfListTypeCount", "{0} ({1})"), Name, FText::AsNumber(Type.Value));
		if (Type.Key == Filter) { Selected = Option; FilterName = Name; }
		TypeOptions.Add(Option);
	}
	TypeOptions.Sort([](const TSharedPtr<FPTInfTypeOption>& A, const TSharedPtr<FPTInfTypeOption>& B) { return A->Label.CompareTo(B->Label) < 0; });
	InfTypeOptions.Append(TypeOptions);
	if (InfTypeCombo.IsValid())
	{
		InfTypeCombo->RefreshOptions();
		InfTypeCombo->SetSelectedItem(Selected); // Direct: ignored by OnSelectionChanged
	}
	if (InfTypeComboText.IsValid()) InfTypeComboText->SetText(Selected->Label);
	if (InfFilterBox.IsValid()) InfFilterBox->SetVisibility(Types.Num() > 0 ? EVisibility::Visible : EVisibility::Collapsed);
	if (InfStopTypeBox.IsValid())
	{
		if (!Filter)
		{
			InfStopTypeBox->SetContent(SNullWidget::NullWidget);
		}
		else
		{
			TWeakObjectPtr<UClass> WeakFilter(Filter);
			InfStopTypeBox->SetContent(MakeButton(FText::Format(LOCTEXT("InfListStopType", "Stop all: {0}"), FilterName), [this, WeakFilter]()
			{
				APTSubsystem* Sx = Sub();
				if (!Sx || !WeakFilter.IsValid()) return;
				// collect first: stopping changes the list
				TArray<TPair<TWeakObjectPtr<UFGInventoryComponent>, int32>> Stop;
				for (const FPTInfEntry& Entry : Sx->GetInfEntries())
				{
					if (Entry.Building.IsValid() && Entry.Building->GetClass() == WeakFilter.Get()) Stop.Add(TPair<TWeakObjectPtr<UFGInventoryComponent>, int32>(Entry.Inventory, Entry.Slot));
				}
				for (const TPair<TWeakObjectPtr<UFGInventoryComponent>, int32>& Job : Stop)
				{
					if (UFGInventoryComponent* Inventory = Job.Key.Get()) Sx->SetInfMode(Inventory, Job.Value, EPTInfMode::None);
				}
			}));
		}
	}

	// filling first, then trashing; jobs of dismantled buildings are dropped by the subsystem (new revision)
	const TArray<FPTItemEntry>& Items = S->GetItemList();
	int32 Shown = 0;
	for (const EPTInfMode Mode : { EPTInfMode::Fill, EPTInfMode::Trash })
	{
		for (const FPTInfEntry& Entry : S->GetInfEntries())
		{
			if (Entry.Mode != Mode || !Entry.Building.IsValid()) continue;
			if (Filter && Entry.Building->GetClass() != Filter) continue;
			const TWeakObjectPtr<UFGInventoryComponent> JobInventory = Entry.Inventory;
			const int32 JobSlot = Entry.Slot;
			const bool bFill = Mode == EPTInfMode::Fill;
			const UClass* Item = Entry.Item.Get();
			FText ItemName;
			const FSlateBrush* Brush = nullptr;
			if (Item)
			{
				ItemName = UFGItemDescriptor::GetItemName(Entry.Item);
				const FPTItemEntry* Known = Items.FindByPredicate([Item](const FPTItemEntry& E) { return E.Class.Get() == Item; });
				if (Known && Known->Icon)
				{
					TSharedPtr<FSlateBrush> NewBrush = MakeShared<FSlateBrush>();
					NewBrush->SetResourceObject(Known->Icon);
					NewBrush->ImageSize = FVector2D(30.f, 30.f);
					InfListBrushes.Add(NewBrush);
					Brush = NewBrush.Get();
				}
			}
			else
			{
				ItemName = Entry.Slot < 0 ? LOCTEXT("InfListEverything", "Everything") : LOCTEXT("InfListNoItem", "Item not known yet");
			}
			const FText Building = S->GetInfBuildingName(Entry.Building.Get());

			InfList->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 3.f)
			[
				SNew(SBorder)
				.BorderImage(White())
				.BorderBackgroundColor(FSlateColor(ControlBg))
				.Padding(FMargin(4.f, 2.f))
				.ToolTipText(FText::Format(LOCTEXT("InfListRowTip", "{0}: {1}"), Building, ItemName))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
					[
						SNew(SBox).WidthOverride(30.f).HeightOverride(30.f)
						[
							Brush ? StaticCastSharedRef<SWidget>(SNew(SImage).Image(Brush).DesiredSizeOverride(FVector2D(30.f, 30.f))) : SNullWidget::NullWidget
						]
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							FitText(SNew(STextBlock).Text(Building).Font(Font(10, true)).ColorAndOpacity(FSlateColor(TextTitle)), HAlign_Left)
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							FitText(SNew(STextBlock).Text(ItemName).Font(Font(9)).ColorAndOpacity(FSlateColor(TextDim)), HAlign_Left)
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(bFill ? LOCTEXT("InfListFilling", "Filling") : LOCTEXT("InfListTrashing", "Trashing"))
						.Font(Font(9, true))
						.ColorAndOpacity(FSlateColor(bFill ? Hex(120, 200, 120) : Hex(230, 110, 90)))
					]
					// stop this job (the row goes away before the next frame, the list follows the subsystem's revision)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f, 0.f, 0.f)
					[
						SNew(SButton)
						.ButtonStyle(&FlatButton())
						.ContentPadding(FMargin(4.f, 0.f))
						.ToolTipText(LOCTEXT("InfListStopTip", "Stop this one"))
						.OnClicked_Lambda([this, JobInventory, JobSlot]()
						{
							if (APTSubsystem* Sx = Sub()) { if (UFGInventoryComponent* Inventory = JobInventory.Get()) Sx->SetInfMode(Inventory, JobSlot, EPTInfMode::None); }
							return FReply::Handled();
						})
						[
							SNew(STextBlock).Text(FText::FromString(TEXT("X"))).Font(Font(10, true)).ColorAndOpacity(FSlateColor(Hex(150, 150, 150)))
						]
					]
				]
			];
			++Shown;
		}
	}
	if (Shown == 0 && (Filter || S->GetInfPendingNum() == 0))
	{
		InfList->AddSlot().AutoHeight()[MakeNote(LOCTEXT("InfListEmpty", "Nothing is filled or trashed right now.\nUse the buttons on a machine or container window."))];
	}
	// saved jobs whose building was not found yet (type unknown, so only under All); the subsystem looks for them for
	// 2 minutes after loading and then drops them (building gone, e.g. an older save of the same session)
	if (const int32 Pending = Filter ? 0 : S->GetInfPendingNum())
	{
		InfList->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[MakeNote(FText::Format(LOCTEXT("InfListPending2", "{0} saved jobs not found yet. If their building is gone, they are removed 2 minutes after loading."), FText::AsNumber(Pending)))];
	}
}

TSharedRef<SWidget> SPTMenu::MakeFavoritesPanel()
{
	SAssignNew(FavoriteList, SVerticalBox);

	return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(WindowOutline)).Padding(1.f)
	[
		SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(ContentBg)).Padding(FMargin(14.f, 10.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
				[
					SNew(STextBlock).Text(LOCTEXT("FavPanelTitle", "Favorites")).Font(Font(10, true)).ColorAndOpacity(FSlateColor(TextTitle))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					MakeInfoButton(LOCTEXT("FavPanelTitle", "Favorites"), LOCTEXT("FavPanelInfo", "Order: same as the favorites bar and the top of the item list.\nMove: drag the dots.\nStar: remove from the favorites."))
				]
				+ SHorizontalBox::Slot().FillWidth(1.f)
				[
					SNew(SSpacer)
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SButton)
					.ButtonStyle(&FlatButton())
					.ToolTipText(LOCTEXT("ResFilterClose", "Close"))
					.OnClicked_Lambda([this]() { bFavoritesPanelOpen = false; CloseInfoPopup(); RefreshStateVisuals(); return FReply::Handled(); })
					[
						SNew(STextBlock).Text(FText::FromString(TEXT("X"))).Font(Font(11, true)).ColorAndOpacity(FSlateColor(Hex(150, 150, 150)))
					]
				]
			]
			+ SVerticalBox::Slot().FillHeight(1.f)
			[
				SAssignNew(FavoriteScroll, SScrollBox)
				+ SScrollBox::Slot()
				[
					FavoriteList.ToSharedRef()
				]
			]
		]
	];
}

void SPTMenu::MakeFavoriteRow(const FString& ClassName)
{
	APTSubsystem* S = Sub();
	if (!S) return;
	const TArray<FPTItemEntry>& List = S->GetItemList();
	const int32 Index = List.IndexOfByPredicate([&ClassName](const FPTItemEntry& E) { return E.ClassName == ClassName; });
	if (Index == INDEX_NONE) return; // item not known (yet): no row
	const FSlateBrush* Brush = ItemBrushes.IsValidIndex(Index) && ItemBrushes[Index].IsValid() ? ItemBrushes[Index].Get() : nullptr;
	const FText Name = List[Index].Name;

	TSharedPtr<SBorder> RowBorder;
	TSharedRef<SWidget> Row =
		SAssignNew(RowBorder, SBorder)
		.BorderImage(White())
		.BorderBackgroundColor(FSlateColor(ControlBg))
		.Padding(FMargin(4.f, 2.f))
		.ToolTipText(Name)
		[
			SNew(SHorizontalBox)
			// star: remove from the favorites
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)
			[
				SNew(SButton)
				.ButtonStyle(&FlatButton())
				.ContentPadding(FMargin(2.f))
				.ToolTipText(LOCTEXT("Unfavorite", "Remove from favorites"))
				.OnClicked_Lambda([this, ClassName]()
				{
					if (APTSubsystem* Sx = Sub()) Sx->ToggleFavoriteItem(ClassName); // row is taken out at the start of the next frame
					bItemGridDirty = true;
					return FReply::Handled();
				})
				[
					SNew(SImage)
					.Image(Icon(TEXT("star")))
					.DesiredSizeOverride(FVector2D(16.f, 16.f))
					.ColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.78f, 0.15f)))
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
			[
				SNew(SBox).WidthOverride(30.f).HeightOverride(30.f)
				[
					Brush ? StaticCastSharedRef<SWidget>(SNew(SImage).Image(Brush).DesiredSizeOverride(FVector2D(30.f, 30.f))) : SNullWidget::NullWidget
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)
			[
				FitText(SNew(STextBlock).Text(Name).Font(Font(10, true)).ColorAndOpacity(FSlateColor(TextTitle)), HAlign_Left)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				MakeDragGrip(LOCTEXT("FavDragTip", "Drag to change the order of the favorites bar"),
					[this, ClassName]()
					{
						if (!FavoriteDragKey.IsEmpty() || !FavoriteRows.Contains(ClassName)) return;
						FavoriteDragKey = ClassName;
						FavoriteDragOrder = FavoriteShownOrder;
						if (const TWeakPtr<SBorder>* Border = FavoriteRowBorders.Find(ClassName))
						{
							if (TSharedPtr<SBorder> B = Border->Pin()) B->SetBorderBackgroundColor(FSlateColor(FMath::Lerp(ControlBg, GetAccent(), 0.35f)));
						}
					})
			]
		];
	FavoriteRows.Add(ClassName, Row);
	FavoriteRowBorders.Add(ClassName, RowBorder);
}

void SPTMenu::SlotFavoriteRows(const TArray<FString>& Order)
{
	if (!FavoriteList.IsValid()) return;
	FavoriteList->ClearChildren();
	FavoriteShownOrder = Order;
	if (Order.Num() == 0)
	{
		FavoriteList->AddSlot().AutoHeight()[MakeNote(LOCTEXT("FavPanelEmpty", "No favorites yet. Click the star on an item."))];
		return;
	}
	for (const FString& Key : Order)
	{
		const TSharedPtr<SWidget>* Row = FavoriteRows.Find(Key);
		if (Row && Row->IsValid()) FavoriteList->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 3.f)[Row->ToSharedRef()];
	}
}

void SPTMenu::SyncFavoriteList()
{
	const APTSubsystem* S = Sub();
	if (!S || !FavoriteList.IsValid()) return;
	if (!FavoriteDragKey.IsEmpty()) StopFavoriteDrag(false); // changed elsewhere while dragging: follow the saved order
	const bool bFirst = FavoriteListRevision == -1;
	FavoriteListRevision = S->GetFavoritesRevision();
	// new favorites get a row, removed ones lose theirs, the rest only change places (nothing is rebuilt)
	TArray<FString> Order;
	for (const FString& Fav : S->GetFavoriteItems())
	{
		if (!FavoriteRows.Contains(Fav)) MakeFavoriteRow(Fav);
		if (FavoriteRows.Contains(Fav)) Order.Add(Fav);
	}
	for (auto It = FavoriteRows.CreateIterator(); It; ++It)
	{
		if (Order.Contains(It.Key())) continue;
		FavoriteRowBorders.Remove(It.Key());
		It.RemoveCurrent();
	}
	if (bFirst || Order != FavoriteShownOrder) SlotFavoriteRows(Order);
}

void SPTMenu::StopFavoriteDrag(bool bSave)
{
	if (FavoriteDragKey.IsEmpty()) return;
	const FString Key = FavoriteDragKey;
	FavoriteDragKey.Reset();
	const TArray<FString> Order = MoveTemp(FavoriteDragOrder);
	FavoriteDragOrder.Reset();
	if (const TWeakPtr<SBorder>* Border = FavoriteRowBorders.Find(Key))
	{
		if (TSharedPtr<SBorder> B = Border->Pin()) B->SetBorderBackgroundColor(FSlateColor(ControlBg));
	}
	if (bSave)
	{
		// the rows already stand in the new order; the favorites bar is rebuilt from its kept buttons before this frame is drawn
		if (APTSubsystem* S = Sub())
		{
			if (S->SetFavoriteItemOrder(Order)) bItemGridDirty = true; // favorites at the top of the item list too
		}
	}
}

void SPTMenu::TickFavoriteDrag(float DeltaTime)
{
	if (!Sub() || !FSlateApplication::IsInitialized() || !FavoriteRows.Contains(FavoriteDragKey) || !bFavoritesPanelOpen)
	{
		StopFavoriteDrag(bFavoritesPanelOpen);
		return;
	}
	FSlateApplication& App = FSlateApplication::Get();
	if (!App.GetPressedMouseButtons().Contains(EKeys::LeftMouseButton))
	{
		StopFavoriteDrag(true); // released (also when the button-up went to another widget)
		return;
	}
	const float CursorY = App.GetCursorPos().Y;
	DragAutoScroll(FavoriteScroll, CursorY, DeltaTime);

	TArray<FString> NewOrder = FavoriteDragOrder;
	NewOrder.Remove(FavoriteDragKey);
	TArray<TSharedPtr<SWidget>> Rows;
	for (const FString& Key : NewOrder) Rows.Add(FavoriteRows.FindRef(Key));
	NewOrder.Insert(FavoriteDragKey, FMath::Clamp(CountRowsAbove(Rows, CursorY), 0, NewOrder.Num()));
	if (NewOrder != FavoriteDragOrder)
	{
		FavoriteDragOrder = NewOrder;
		SlotFavoriteRows(NewOrder); // same row widgets, new places
	}
}

void SPTMenu::RebuildTeleportList()
{
	const APTSubsystem* S = Sub();
	if (!S || !TeleportList.IsValid()) return;
	TeleportBuiltRevision = S->GetTeleportRevision();
	TeleportDragId = INDEX_NONE;
	TeleportDragOrder.Reset();
	TeleportList->ClearChildren();
	TeleportRows.Reset();
	TeleportRowBorders.Reset();
	TeleportStars.Reset();
	TeleportStarButtons.Reset();
	TeleportNameBoxes.Reset();
	for (const FPTTeleport& T : S->GetTeleports()) MakeTeleportRow(T);
	SlotTeleportRows(S->GetTeleportDisplayOrder());
}

void SPTMenu::SlotTeleportRows(const TArray<int32>& Order)
{
	if (!TeleportList.IsValid()) return;
	TeleportList->ClearChildren();
	TeleportShownOrder = Order;
	if (Order.Num() == 0)
	{
		TeleportList->AddSlot().AutoHeight()[MakeNote(LOCTEXT("NoTeleports", "No saved locations yet. Stand where you want to come back to and press Save."))];
		return;
	}
	for (const int32 Id : Order)
	{
		const TSharedPtr<SWidget>* Row = TeleportRows.Find(Id);
		if (Row && Row->IsValid()) TeleportList->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)[Row->ToSharedRef()];
	}
}

void SPTMenu::MakeTeleportRow(const FPTTeleport& T)
{
	const APTSubsystem* S = Sub();
	if (!S) return;
	const int32 Id = T.Id;
	const bool bFavorite = S->IsFavoriteTeleport(Id);
	const FText Coords = FText::FromString(FString::Printf(TEXT("X %.0f   Y %.0f   Z %.0f"), T.Location.X / 100.0, T.Location.Y / 100.0, T.Location.Z / 100.0));
	TSharedPtr<SImage> Star;
	TSharedPtr<SButton> StarButton;
	TSharedPtr<SEditableTextBox> NameBox;
	TSharedPtr<SBorder> RowBorder;

	TSharedRef<SWidget> Grip = MakeDragGrip(LOCTEXT("TpDragTip", "Drag to change the order. Starred locations stay on top, in the order of the teleport bar."),
		[this, Id]() { StartTeleportDrag(Id); });

	TSharedRef<SWidget> Row =
		SAssignNew(RowBorder, SBorder)
		.BorderImage(White())
		.BorderBackgroundColor(FSlateColor(ControlBg))
		.Padding(FMargin(6.f, 4.f))
		[
			SNew(SHorizontalBox)
			// favorite star
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
			[
				SAssignNew(StarButton, SButton)
				.ButtonStyle(&FlatButton())
				.ContentPadding(FMargin(2.f))
				.ToolTipText(bFavorite ? LOCTEXT("TpUnfavorite", "Remove from the teleport bar") : LOCTEXT("TpFavorite", "Add to the teleport bar"))
				.OnClicked_Lambda([this, Id]() { if (APTSubsystem* Sx = Sub()) Sx->ToggleFavoriteTeleport(Id); return FReply::Handled(); })
				[
					SAssignNew(Star, SImage)
					.Image(Icon(bFavorite ? TEXT("star") : TEXT("star_outline")))
					.DesiredSizeOverride(FVector2D(18.f, 18.f))
					.ColorAndOpacity(FSlateColor(bFavorite ? FLinearColor(1.f, 0.78f, 0.15f) : FLinearColor(1.f, 1.f, 1.f, 0.6f)))
				]
			]
			// name (click to rename, Enter or click elsewhere saves)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
			[
				SAssignNew(NameBox, SEditableTextBox)
				.Text(FText::FromString(T.Name))
				.Font(Font(10, true))
				.BackgroundColor(FSlateColor(ControlBg))
				.ForegroundColor(FSlateColor(TextTitle))
				.ToolTipText(LOCTEXT("TpRename", "Click to rename"))
				.OnTextCommitted_Lambda([this, Id](const FText& Text, ETextCommit::Type)
				{
					if (APTSubsystem* Sx = Sub()) Sx->RenameTeleport(Id, Text.ToString());
				})
			]
			// coordinates right-aligned: the grip sits in the middle between them and Go
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(200.f).HAlign(HAlign_Right)
				[
					SNew(STextBlock).Text(Coords).Font(Font(9)).ColorAndOpacity(FSlateColor(TextDim))
				]
			]
			// grip between the coordinates and Go
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f, 6.f, 0.f)
			[
				Grip
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
			[
				SNew(SBox).WidthOverride(64.f).HeightOverride(28.f)
				[
					MakeButton(LOCTEXT("TpGo", "Go"), [this, Id]() { if (APTSubsystem* Sx = Sub()) TeleportStatus = Sx->TeleportToLocation(Id); })
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(80.f).HeightOverride(28.f)
				[
					SNew(SButton)
					.ButtonStyle(&DarkButton())
					.ContentPadding(FMargin(2.f, 0.f))
					.HAlign(HAlign_Center)
					.VAlign(VAlign_Center)
					.ToolTipText(LOCTEXT("TpDeleteTip", "Delete (click twice)"))
					.OnClicked_Lambda([this, Id]()
					{
						if (PendingDeleteTeleport == Id)
						{
							PendingDeleteTeleport = -1;
							if (APTSubsystem* Sx = Sub()) Sx->DeleteTeleport(Id); // row is taken out at the start of the next frame
						}
						else
						{
							PendingDeleteTeleport = Id;
							PendingDeleteTime = FPlatformTime::Seconds();
						}
						return FReply::Handled();
					})
					[
						SNew(STextBlock)
						.Font(Font(10, true))
						.Text_Lambda([this, Id]() { return PendingDeleteTeleport == Id ? LOCTEXT("TpSure", "Sure?") : LOCTEXT("TpDelete", "Delete"); })
						.ColorAndOpacity_Lambda([this, Id]() { return FSlateColor(PendingDeleteTeleport == Id ? FLinearColor(1.f, 0.35f, 0.3f) : TextNormal); })
					]
				]
			]
		];
	TeleportRows.Add(Id, Row);
	TeleportRowBorders.Add(Id, RowBorder);
	TeleportStars.Add(Id, Star);
	TeleportStarButtons.Add(Id, StarButton);
	TeleportNameBoxes.Add(Id, NameBox);
}

void SPTMenu::StartTeleportDrag(int32 Id)
{
	if (TeleportDragId != INDEX_NONE || !TeleportRows.Contains(Id)) return;
	TeleportDragId = Id;
	TeleportDragOrder = TeleportShownOrder;
	if (const TWeakPtr<SBorder>* Border = TeleportRowBorders.Find(Id))
	{
		if (TSharedPtr<SBorder> B = Border->Pin()) B->SetBorderBackgroundColor(FSlateColor(FMath::Lerp(ControlBg, GetAccent(), 0.35f)));
	}
}

void SPTMenu::StopTeleportDrag(bool bSave)
{
	const int32 Id = TeleportDragId;
	if (Id == INDEX_NONE) return;
	TeleportDragId = INDEX_NONE;
	const TArray<int32> Order = MoveTemp(TeleportDragOrder);
	TeleportDragOrder.Reset();
	if (const TWeakPtr<SBorder>* Border = TeleportRowBorders.Find(Id))
	{
		if (TSharedPtr<SBorder> B = Border->Pin()) B->SetBorderBackgroundColor(FSlateColor(ControlBg));
	}
	// saved: the rows already stand in the new order, only the teleport bar is rebuilt (still before this frame is drawn)
	// not saved: SyncTeleportList puts the rows back into the saved order
	if (bSave)
	{
		if (APTSubsystem* S = Sub()) S->SetTeleportOrder(Order);
	}
}

void SPTMenu::TickTeleportDrag(float DeltaTime)
{
	const APTSubsystem* S = Sub();
	if (!S || !FSlateApplication::IsInitialized() || !TeleportRows.Contains(TeleportDragId))
	{
		StopTeleportDrag(false);
		return;
	}
	FSlateApplication& App = FSlateApplication::Get();
	if (!App.GetPressedMouseButtons().Contains(EKeys::LeftMouseButton))
	{
		StopTeleportDrag(true); // released (also when the button-up went to another widget)
		return;
	}
	const float CursorY = App.GetCursorPos().Y;

	DragAutoScroll(TeleportScroll, CursorY, DeltaTime);

	// starred locations stay above the others: the row moves among the rows of its own kind;
	// its place = number of those rows whose middle is above the cursor (positions from the last drawn frame)
	const bool bFavorite = S->IsFavoriteTeleport(TeleportDragId);
	TArray<int32> Group;
	TArray<int32> Others;
	for (const int32 Id : TeleportDragOrder)
	{
		if (Id == TeleportDragId) continue;
		(S->IsFavoriteTeleport(Id) == bFavorite ? Group : Others).Add(Id);
	}
	TArray<TSharedPtr<SWidget>> GroupRows;
	for (const int32 Id : Group) GroupRows.Add(TeleportRows.FindRef(Id));
	const int32 Above = CountRowsAbove(GroupRows, CursorY);
	Group.Insert(TeleportDragId, FMath::Clamp(Above, 0, Group.Num()));
	TArray<int32> NewOrder = bFavorite ? Group : Others;
	NewOrder.Append(bFavorite ? Others : Group);
	if (NewOrder != TeleportDragOrder)
	{
		TeleportDragOrder = NewOrder;
		SlotTeleportRows(NewOrder); // same row widgets, new places: nothing is rebuilt
	}
}

void SPTMenu::SyncTeleportList(bool bAllowRebuild)
{
	const APTSubsystem* S = Sub();
	if (!S || !TeleportList.IsValid() || S->GetTeleportRevision() == TeleportBuiltRevision) return;
	// changed elsewhere (chat, ...) while a row is dragged: let go, the list follows the saved order
	if (TeleportDragId != INDEX_NONE) StopTeleportDrag(false);

	// stars and names of the existing rows: in place, right away (a rebuild made the whole list flicker)
	for (const FPTTeleport& T : S->GetTeleports())
	{
		const bool bFavorite = S->IsFavoriteTeleport(T.Id);
		if (const TWeakPtr<SImage>* Star = TeleportStars.Find(T.Id))
		{
			if (TSharedPtr<SImage> Image = Star->Pin())
			{
				Image->SetImage(Icon(bFavorite ? TEXT("star") : TEXT("star_outline")));
				Image->SetColorAndOpacity(FSlateColor(bFavorite ? FLinearColor(1.f, 0.78f, 0.15f) : FLinearColor(1.f, 1.f, 1.f, 0.6f)));
			}
		}
		if (const TWeakPtr<SButton>* Button = TeleportStarButtons.Find(T.Id))
		{
			if (TSharedPtr<SButton> B = Button->Pin())
			{
				B->SetToolTipText(bFavorite ? LOCTEXT("TpUnfavorite", "Remove from the teleport bar") : LOCTEXT("TpFavorite", "Add to the teleport bar"));
			}
		}
		if (const TWeakPtr<SEditableTextBox>* Box = TeleportNameBoxes.Find(T.Id))
		{
			// renamed elsewhere (chat): show the new name, but never while the box is being typed in
			TSharedPtr<SEditableTextBox> NameBox = Box->Pin();
			if (NameBox.IsValid() && !NameBox->HasKeyboardFocus() && NameBox->GetText().ToString() != T.Name)
			{
				NameBox->SetText(FText::FromString(T.Name));
			}
		}
	}

	// rows added, deleted or moved (a star moves a row to the top): only before a frame (OnSlatePreTick),
	// never inside a click on a row. New rows are made, deleted ones dropped, the rest only change places.
	const TArray<int32> Order = S->GetTeleportDisplayOrder();
	if (Order != TeleportShownOrder)
	{
		if (!bAllowRebuild) return;
		for (const FPTTeleport& T : S->GetTeleports())
		{
			if (!TeleportRows.Contains(T.Id)) MakeTeleportRow(T);
		}
		for (auto It = TeleportRows.CreateIterator(); It; ++It)
		{
			if (Order.Contains(It.Key())) continue;
			TeleportRowBorders.Remove(It.Key());
			TeleportStars.Remove(It.Key());
			TeleportStarButtons.Remove(It.Key());
			TeleportNameBoxes.Remove(It.Key());
			It.RemoveCurrent();
		}
		SlotTeleportRows(Order);
	}
	TeleportBuiltRevision = S->GetTeleportRevision();
}

TSharedRef<SWidget> SPTMenu::MakeTeleportPage()
{
	SAssignNew(TeleportList, SVerticalBox);
	RebuildTeleportList();

	auto SaveNow = [this]()
	{
		if (APTSubsystem* S = Sub())
		{
			TeleportStatus = S->SaveCurrentLocation(NewTeleportName);
			NewTeleportName.Reset();
			if (NewTeleportBox.IsValid()) NewTeleportBox->SetText(FText::GetEmpty());
		}
	};

	TSharedRef<SWidget> Locations = MakeGroup(LOCTEXT("GrpTeleports", "Saved locations"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
			[
				SAssignNew(NewTeleportBox, SEditableTextBox)
				.HintText(LOCTEXT("TpNameHint", "Name for the current location (optional)"))
				.Font(Font(10))
				.BackgroundColor(FSlateColor(ControlBg))
				.ForegroundColor(FSlateColor(TextTitle))
				.OnTextChanged_Lambda([this](const FText& T) { NewTeleportName = T.ToString(); })
				.OnTextCommitted_Lambda([SaveNow](const FText&, ETextCommit::Type Type) { if (Type == ETextCommit::OnEnter) SaveNow(); })
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox).WidthOverride(210.f).HeightOverride(28.f)
				[
					MakeButton(LOCTEXT("TpSave", "Save current location"), SaveNow)
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SBox).HeightOverride(330.f)
			[
				SAssignNew(TeleportScroll, SScrollBox)
				+ SScrollBox::Slot()
				[
					TeleportList.ToSharedRef()
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(4.f, 6.f, 0.f, 0.f)
		[
			TrackAccent(SNew(STextBlock).Font(Font(10, true))
			.Text_Lambda([this]() { return TeleportStatus.IsEmpty() ? LOCTEXT("TpHelpDrag", "Star = show on the teleport bar. Click a name to rename it. Drag the dots to change the order.") : TeleportStatus; }))
		]);

	TSharedRef<SWidget> Position = MakeGroup(LOCTEXT("GrpPosition", "Position"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(4.f, 0.f, 0.f, 8.f)
		[
			SNew(STextBlock).Font(Font(10)).ColorAndOpacity(FSlateColor(TextNormal))
			.Text_Lambda([this]()
			{
				FVector L;
				const APTSubsystem* S = Sub();
				if (!S || !S->GetPlayerLocation(L)) return FText::GetEmpty();
				return FText::FromString(FString::Printf(TEXT("X %.0f   Y %.0f   Z %.0f  (m)"), L.X / 100.0, L.Y / 100.0, L.Z / 100.0));
			})
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeLabeledButton(LOCTEXT("TpBackLabel", "Before last teleport"), LOCTEXT("TpBack", "Back"),
				[this]() { if (APTSubsystem* S = Sub()) TeleportStatus = S->TeleportBack(); })
		]);

	auto MakeTpBarToggle = [this](const FText& Label, bool FPTSettings::* Member)
	{
		return MakeToggle(Label,
			[this, Member]() { APTSubsystem* S = Sub(); return S ? S->GetSettings().*Member : false; },
			[this, Member](bool b) { if (APTSubsystem* S = Sub()) { S->GetSettings().*Member = b; S->SaveSettings(); } });
	};
	TSharedRef<SWidget> Bar = MakeGroup(LOCTEXT("GrpTpBar", "Teleport bar"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f)[MakeTpBarToggle(LOCTEXT("TpBarShow", "Show"), &FPTSettings::bTpBarVisible)]
			+ SHorizontalBox::Slot().FillWidth(1.f)[MakeTpBarToggle(LOCTEXT("TpBarLock", "Lock"), &FPTSettings::bTpBarLocked)]
			+ SHorizontalBox::Slot().FillWidth(1.f)[MakeTpBarToggle(LOCTEXT("TpBarVertical", "Vertical"), &FPTSettings::bTpBarVertical)]
		]
		+ SVerticalBox::Slot().AutoHeight()[MakeBarSizeSliders(&FPTSettings::TpBarWidth, &FPTSettings::TpBarHeight)]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("TpBarInfo", "Teleport bar: starred locations and Back on screen.\nMove: drag it by the colored strip."))]);

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)[Locations]
		+ SVerticalBox::Slot().AutoHeight()[MakeTwoColumns(Position, Bar)];
}

void SPTMenu::RefreshSortingOptions()
{
	SortingOptions.Reset();
	const FString Chosen = SortingChoice.IsValid() ? SortingChoice->World : FString();
	SortingChoice.Reset();
	if (APTSubsystem* S = Sub())
	{
		for (const FPTSavedSorting& Entry : S->ListSavedBlueprintSortings())
		{
			TSharedPtr<FPTSavedSorting> Option = MakeShared<FPTSavedSorting>(Entry);
			if (Option->World == Chosen) SortingChoice = Option;
			SortingOptions.Add(Option);
		}
	}
	if (SortingCombo.IsValid()) SortingCombo->RefreshOptions();
}

FText SPTMenu::SortingLabel(const TSharedPtr<FPTSavedSorting>& Option)
{
	if (!Option.IsValid()) return FText::GetEmpty();
	return FText::Format(LOCTEXT("BpWorldEntry2", "{0} ({1} new blueprints, {2} categories)"), FText::FromString(Option->World), Option->NewBlueprints, Option->Categories);
}

TSharedRef<SWidget> SPTMenu::MakeFactoryPage()
{
	TSharedPtr<SBorder> LengthTypesBox;
	TSharedPtr<STextBlock> LengthTypesText;
	TSharedPtr<SBorder> InfListBox;
	TSharedPtr<STextBlock> InfListText;
	TSharedRef<SWidget> Building = MakeGroup(LOCTEXT("GrpBuilding", "Building"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("NoCost", "No cost"), PT_SUB_CALL(S->GetNoCost(), false), PT_SUB_SET(SetNoCost), LOCTEXT("TipSetNoCost", "Build and craft without materials"))]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				MakeToggle(LOCTEXT("BeltUnlimited", "Unlimited length"), PT_SUB_CALL(S->GetBeltLengthUnlimited(), false), PT_SUB_SET(SetBeltLengthUnlimited), LOCTEXT("TipSetBeltLengthUnlimited", "No length limit for the types chosen under Types"))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(80.f).HeightOverride(28.f)
				[
					SAssignNew(LengthTypesBox, SBorder)
					.BorderImage(White())
					.Padding(1.f)
					[
						SNew(SButton)
						.ButtonStyle(&DarkButton())
						.HAlign(HAlign_Center)
						.VAlign(VAlign_Center)
						.ContentPadding(0.f)
						.ToolTipText(LOCTEXT("TipLengthTypes", "Choose which ones get unlimited length"))
						.OnClicked_Lambda([this]()
						{
							const bool bOpen = !bLengthPanelOpen; CloseSidePanels(); bLengthPanelOpen = bOpen; CloseInfoPopup();
							RefreshStateVisuals();
							return FReply::Handled();
						})
						[
							SAssignNew(LengthTypesText, STextBlock).Text(LOCTEXT("LengthTypes", "Types")).Font(Font(10, true))
						]
					]
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("StubbyLifts", "Stubby lifts"), PT_SUB_CALL(S->GetStubbyLifts(), false), PT_SUB_SET(SetStubbyLifts), LOCTEXT("TipSetStubbyLifts", "Conveyor lifts can be as short as between two stacked splitters, everywhere"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("BuildingInfo", "No cost: build without materials.\nUnlimited length: no length limit for belts, pipes, lifts, power wires, vehicle paths and railways.\nTypes: choose which of them.\nStubby lifts: lifts as short as the game allows between two stacked splitters, everywhere."))]);

	TSharedRef<SWidget> BlueprintsCard = MakeGroup(LOCTEXT("GrpBlueprints", "Blueprints"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[MakeLabeledButton(LOCTEXT("BpReloadLabel", "New blueprints from folder"), LOCTEXT("BpReloadBtn", "Load"), [this]() { if (APTSubsystem* S = Sub()) BlueprintStatus = S->ReloadBlueprints(); })]
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("BpTabButtonToggle", "Load button in the build menu"), PT_SUB_CALL(S->GetBlueprintTabButton(), true), PT_SUB_SET(SetBlueprintTabButton), LOCTEXT("TipBpTabButtonToggle", "Shows \"Load new blueprints\" next to the tabs while the Blueprints tab is open"))]
		+ SVerticalBox::Slot().AutoHeight().Padding(21.f, 6.f, 0.f, 2.f)
		[
			FitText(SNew(STextBlock).Text(LOCTEXT("BpFromWorld2", "Blueprints from another world")).Font(Font(10)).ColorAndOpacity(FSlateColor(TextNormal)), HAlign_Left)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(21.f, 0.f, 0.f, 3.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 6.f, 0.f)
			[
				SNew(SBox).HeightOverride(30.f)
				[
					SNew(SBorder).BorderImage(White()).Padding(1.f).BorderBackgroundColor(FSlateColor(ControlOutline))
					[
						SAssignNew(SortingCombo, SComboBox<TSharedPtr<FPTSavedSorting>>)
						.OptionsSource(&SortingOptions)
						.ButtonStyle(&DarkButton())
						.ContentPadding(FMargin(8.f, 0.f))
						.MaxListHeight(360.f)
						.ToolTipText(LOCTEXT("TipBpFromWorld2", "Worlds with blueprints or remembered categories"))
						.OnComboBoxOpening_Lambda([this]() { RefreshSortingOptions(); })
						.OnGenerateWidget_Lambda([](TSharedPtr<FPTSavedSorting> Option) -> TSharedRef<SWidget>
						{
							return SNew(SBox).Padding(FMargin(6.f, 3.f))
							[
								SNew(STextBlock).Text(SortingLabel(Option)).Font(Font(10)).ColorAndOpacity(FSlateColor(TextNormal))
							];
						})
						.OnSelectionChanged_Lambda([this](TSharedPtr<FPTSavedSorting> Option, ESelectInfo::Type) { SortingChoice = Option; })
						[
							SNew(STextBlock).Font(Font(10, true)).ColorAndOpacity(FSlateColor(TextNormal))
							.Text_Lambda([this]() { return SortingChoice.IsValid() ? SortingLabel(SortingChoice) : LOCTEXT("BpPickWorld", "Choose a world"); })
						]
					]
				]
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox).WidthOverride(90.f).HeightOverride(30.f)
				[
					MakeButton(LOCTEXT("BpImportBtn", "Take over"), [this]()
					{
						APTSubsystem* S = Sub();
						if (!S) return;
						BlueprintStatus = SortingChoice.IsValid() ? S->ImportFromWorld(*SortingChoice) : LOCTEXT("BpPickWorldFirst", "Choose a world first");
					})
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(21.f, 2.f, 0.f, 2.f)
		[
			TrackAccent(SNew(STextBlock).Font(Font(10, true)).AutoWrapText(true)
			.Visibility_Lambda([this]() { return BlueprintStatus.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
			.Text_Lambda([this]() { return BlueprintStatus; }))
		]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("BlueprintsInfo6",
			"Host / single player only.\n"
			"Load: picks up blueprint files copied into the world's folder while playing. Also in the build menu (Blueprints tab), can be hidden.\n"
			"From another world: copies the blueprints this world lacks and loads them, nothing is overwritten. Categories come along if that world was loaded once with the toolkit."))]);

	AddAccentOnOff(LengthTypesBox, LengthTypesText, [this]() { return bLengthPanelOpen; });

	TSharedRef<SWidget> Production = MakeGroup(LOCTEXT("GrpProduction", "Production"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("NoPower", "No power"), PT_SUB_CALL(S->GetNoPower(), false), PT_SUB_SET(SetNoPower), LOCTEXT("TipSetNoPower", "Machines run without power"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("NoFuel", "No fuel"), PT_SUB_CALL(S->GetNoFuel(), false), PT_SUB_SET(SetNoFuel), LOCTEXT("TipSetNoFuel", "Generators and vehicles run without fuel"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("SinkEverything", "Sink everything (AWESOME Sink)"), PT_SUB_CALL(S->GetSinkEverything(), false), PT_SUB_SET(SetSinkEverything), LOCTEXT("TipSetSinkEverything", "The AWESOME Sink takes every item"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("SinkEverythingInfo", "Sink everything: the AWESOME Sink also takes power shards, somersloops, hard drives, power slugs, creature parts and so on."))]);

	TSharedRef<SWidget> Nodes = MakeGroup(LOCTEXT("GrpNodes", "Resource nodes"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("AllNodesImpure", "All nodes impure"), PT_SUB_CALL(S->IsAllNodesPurity(0), false), [this](bool b) { if (APTSubsystem* S = Sub()) S->SetAllNodesPurity(0, b); }, LOCTEXT("TipSetAllNodesImpure", "Every resource node becomes impure (turns off the other two)"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("AllNodesNormal", "All nodes normal"), PT_SUB_CALL(S->IsAllNodesPurity(1), false), [this](bool b) { if (APTSubsystem* S = Sub()) S->SetAllNodesPurity(1, b); }, LOCTEXT("TipSetAllNodesNormal", "Every resource node becomes normal (turns off the other two)"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("AllNodesPure", "All nodes pure"), PT_SUB_CALL(S->IsAllNodesPurity(2), false), [this](bool b) { if (APTSubsystem* S = Sub()) S->SetAllNodesPurity(2, b); }, LOCTEXT("TipSetAllNodesPure2", "Every resource node becomes pure (turns off the other two)"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("NodeUpgradeToggle", "Node Upgrade"), PT_SUB_CALL(S->GetNodeUpgradeEnabled(), true), PT_SUB_SET(SetNodeUpgradeEnabled), LOCTEXT("TipSetNodeUpgradeEnabled", "Upgrade node purity with the Node Upgrade key"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("NodesInfo2", "All nodes impure / normal / pure: every node incl. oil, wells and geysers; only one at a time. Turning it off restores the original purity, also after switching between them. Node Upgrade is paused while one is on.\nNode Upgrade: look at a node or a machine on it and press its key (default Y, see Settings).\nPrices: Saved/PioneerToolkit_NodeCosts.json, 50 % back on downgrade. No cost makes it free."))]);

	TSharedRef<SWidget> FillTrash = MakeGroup(LOCTEXT("GrpFillTrash", "Fill / trash"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeToggle(LOCTEXT("InfButtons", "Buttons on machine and container windows"),
				[this]() { APTSubsystem* S = Sub(); return !S || S->GetSettings().bInfButtons; },
				[this](bool b) { if (APTSubsystem* S = Sub()) { S->GetSettings().bInfButtons = b; S->SaveSettings(); } })
		]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("InfButtonsInfo", "Infinity: keeps a slot or container full.\nTrash: deletes its content.\nSaved: per save game."))]
		+ SVerticalBox::Slot().AutoHeight().Padding(21.f, 4.f, 0.f, 6.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Font(Font(10)).ColorAndOpacity(FSlateColor(TextNormal))
				.Text_Lambda([this]()
				{
					const APTSubsystem* S = Sub();
					const int32 Fill = S ? S->GetInfCount(EPTInfMode::Fill) : 0;
					const int32 Trash = S ? S->GetInfCount(EPTInfMode::Trash) : 0;
					return FText::Format(LOCTEXT("InfActiveCount", "Active: {0} filling, {1} trashing"), FText::AsNumber(Fill), FText::AsNumber(Trash));
				})
			]
			// opens the list of the jobs (side panel)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(80.f).HeightOverride(28.f)
				[
					SAssignNew(InfListBox, SBorder)
					.BorderImage(White())
					.Padding(1.f)
					[
						SNew(SButton)
						.ButtonStyle(&DarkButton())
						.HAlign(HAlign_Center)
						.VAlign(VAlign_Center)
						.ContentPadding(0.f)
						.ToolTipText(LOCTEXT("TipInfList", "Show what is filled or trashed"))
						.OnClicked_Lambda([this]()
						{
							const bool bOpen = !bInfListPanelOpen; CloseSidePanels(); bInfListPanelOpen = bOpen; CloseInfoPopup();
							RefreshStateVisuals();
							return FReply::Handled();
						})
						[
							SAssignNew(InfListText, STextBlock).Text(LOCTEXT("InfList", "List")).Font(Font(10, true))
						]
					]
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight()[MakeButton(LOCTEXT("InfStopAll", "Stop all"), [this]() { if (APTSubsystem* S = Sub()) S->ClearInfAll(); })]);

	AddAccentOnOff(InfListBox, InfListText, [this]() { return bInfListPanelOpen; });

	TSharedRef<SWidget> MassUpgrade = MakeGroup(LOCTEXT("GrpMassUpgrade", "Mass upgrade"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("MassUpgradeTool", "Mass upgrade tool"),
			[this]() { const APTSubsystem* S = Sub(); return S && S->GetMassUpgradeTool(); },
			[this](bool b) { if (APTSubsystem* S = Sub()) { S->SetMassUpgradeTool(b); bItemGridDirty = true; } },
			LOCTEXT("TipMassUpgradeTool", "A hand tool that changes whole connected lines of belts, lifts, pipes, pumps or power poles to another tier"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeLabeledButton(LOCTEXT("MassUpgradeGive", "Tool into inventory"), LOCTEXT("MassUpgradeGiveBtn", "Give"), [this]()
			{
				if (APTSubsystem* S = Sub()) ShowMassUpgradeResult(S->GiveUpgradeTool());
			})]
		+ SVerticalBox::Slot().AutoHeight().Padding(21.f, 2.f, 0.f, 0.f)
		[
			SNew(STextBlock).Font(Font(9)).ColorAndOpacity(FSlateColor(TextDim))
			.Text_Lambda([this]() { return FPlatformTime::Seconds() - MassUpgradeResultTime < 3.0 ? MassUpgradeResult : FText::GetEmpty(); })
		]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("MassUpgradeInfo",
			"Start: turn it on, then take the tool with Give (it is also in the item list).\n"
			"Use: put it in your hands, aim at a belt, lift, pipe, pump or power pole and left click.\n"
			"Window: everything connected, grouped by type. Pick a new tier per group (also lower ones), see the cost and what you get back, then Upgrade.\n"
			"Items: taken from your inventory and the dimensional depot; refunds that do not fit end up in a crate. No cost makes it free.\n"
			"To-do list: puts the needed parts on the game's to-do list.\n"
			"Off: takes the tool away again."))]);

	auto SpeedToggle = [this](int32 Index, const FText& Label, const FText& Tip)
	{
		return MakeToggle(Label,
			[this, Index]() { const APTSubsystem* S = Sub(); return S && S->GetVehicleSpeedOption(Index); },
			[this, Index](bool b) { if (APTSubsystem* S = Sub()) S->SetVehicleSpeedOption(Index, b); }, Tip);
	};
	TSharedRef<SWidget> Vehicles = MakeGroup(LOCTEXT("GrpVehicles", "Vehicles"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(21.f, 0.f, 0.f, 0.f)[MakeNote(LOCTEXT("VehTrucks", "Tractor, truck, explorer (self-driving)"))]
		+ SVerticalBox::Slot().AutoHeight()[SpeedToggle(0, LOCTEXT("VehCurves", "Full speed in curves"), LOCTEXT("TipVehCurves", "Self-driving vehicles do not slow down in curves"))]
		+ SVerticalBox::Slot().AutoHeight()[SpeedToggle(1, LOCTEXT("VehSlopes", "Full speed uphill"), LOCTEXT("TipVehSlopes", "Self-driving vehicles barely slow down uphill"))]
		+ SVerticalBox::Slot().AutoHeight().Padding(21.f, 6.f, 0.f, 0.f)[MakeNote(LOCTEXT("VehTrains", "Trains"))]
		+ SVerticalBox::Slot().AutoHeight()[SpeedToggle(2, LOCTEXT("TrainCurves", "Full speed in curves"), LOCTEXT("TipTrainCurves", "No extra friction on curved track"))]
		+ SVerticalBox::Slot().AutoHeight()[SpeedToggle(3, LOCTEXT("TrainSlopes", "Full speed uphill"), LOCTEXT("TipTrainSlopes", "Trains barely slow down uphill"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("VehiclesInfo",
			"Curves (vehicles): self-driving trucks, tractors and explorers keep their speed in curves (they follow the path, they do not tip over).\n"
			"Curves (trains): no extra friction on curved track.\n"
			"Uphill: engine and air / rolling resistance 5x stronger together: same top speed on flat ground, uphill only a fifth of the slowdown.\n"
			"Still slowing down: at intersections, behind other vehicles and when arriving at a station (needed to stop and dock).\n"
			"Driving yourself: vehicles drive like normal, trains get the same values."))]);

	return MakeTwoColumns(
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)[Building]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)[Vehicles]
		+ SVerticalBox::Slot().AutoHeight()[BlueprintsCard],
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)[FillTrash]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)[Nodes]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)[Production]
		+ SVerticalBox::Slot().AutoHeight()[MassUpgrade]);
}

TSharedRef<SWidget> SPTMenu::MakeResearchPage()
{
	TSharedRef<SWidget> Times = MakeGroup(LOCTEXT("GrpResearchTime", "Research time"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("NoResearchTime", "No research time (MAM + HUB)"), PT_SUB_CALL(S->GetNoResearchTime(), false), PT_SUB_SET(SetNoResearchTime), LOCTEXT("TipSetNoResearchTime", "MAM research and HUB milestones finish at once"))]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
		[
			MakeSlider(LOCTEXT("HddTime", "Hard drive research time"), 3.f, 600.f,
				[this]() { const APTSubsystem* S = Sub(); return S ? S->GetHardDriveTime() : 600.f; },
				[this](float V) { if (APTSubsystem* S = Sub()) S->SetHardDriveTime(V); },
				[](float V)
				{
					const int32 Sec = FMath::RoundToInt(V);
					return FText::FromString(FString::Printf(TEXT("%d:%02d min"), Sec / 60, Sec % 60));
				})
		]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("HddInfo", "Applies to: newly started research.\nHard drives: always use this slider, even with \"No research time\" on."))]);

	// compact: 2 x 3 buttons with the action written on them, click twice to confirm
	auto Tile = [this](const FText& Label, TFunction<FText()> Action) -> TSharedRef<SWidget>
	{
		TSharedRef<bool> bArmed = MakeShared<bool>(false);
		return SNew(SBox).HeightOverride(34.f).Padding(FMargin(3.f))
			[
				SNew(SButton)
				.ButtonStyle(&DarkButton())
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				.ContentPadding(FMargin(4.f, 0.f))
				.OnClicked_Lambda([this, bArmed, Action]()
				{
					if (!*bArmed) { *bArmed = true; return FReply::Handled(); }
					*bArmed = false;
					ResearchStatus = Action();
					return FReply::Handled();
				})
				[
					FitText(SNew(STextBlock)
					.Font(Font(10, true))
					.Text_Lambda([bArmed, Label]() { return *bArmed ? NSLOCTEXT("PioneerToolkit", "T_Sure_Click_again", "Sure? Click again") : Label; })
					.ColorAndOpacity_Lambda([bArmed]() { return FSlateColor(*bArmed ? Hex(255, 170, 60) : TextNormal); }))
				]
			];
	};
	auto TileRow = [](TSharedRef<SWidget> A, TSharedRef<SWidget> B) -> TSharedRef<SWidget>
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f)[A]
			+ SHorizontalBox::Slot().FillWidth(1.f)[B];
	};

	TSharedRef<SWidget> Unlock = MakeGroup(LOCTEXT("GrpUnlock", "Unlock"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(14.f, 0.f, 0.f, 0.f)
		[
			TileRow(
				Tile(LOCTEXT("CompleteMilestone", "Complete milestone"), [this]() { APTSubsystem* S = Sub(); return S ? S->CompleteCurrentMilestone() : FText::GetEmpty(); }),
				Tile(LOCTEXT("AllMilestones", "All milestones"), [this]() { APTSubsystem* S = Sub(); return S ? S->UnlockAllMilestones() : FText::GetEmpty(); }))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(14.f, 0.f, 0.f, 0.f)
		[
			TileRow(
				Tile(LOCTEXT("AllResearch", "All MAM researches"), [this]() { APTSubsystem* S = Sub(); return S ? S->UnlockAllResearch() : FText::GetEmpty(); }),
				Tile(LOCTEXT("AllAlternates", "All alternate recipes"), [this]() { APTSubsystem* S = Sub(); return S ? S->UnlockAllAlternates() : FText::GetEmpty(); }))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(14.f, 0.f, 0.f, 0.f)
		[
			TileRow(
				Tile(LOCTEXT("AllAwesome", "All AWESOME Shop"), [this]() { APTSubsystem* S = Sub(); return S ? S->UnlockAllAwesomeShop() : FText::GetEmpty(); }),
				Tile(LOCTEXT("BlueprintDesigner", "Blueprint Designers"), [this]() { APTSubsystem* S = Sub(); return S ? S->UnlockBlueprintDesigners() : FText::GetEmpty(); }))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(21.f, 6.f, 0.f, 0.f)
		[
			TrackAccent(SNew(STextBlock).Font(Font(10, true))
			.Text_Lambda([this]() { return ResearchStatus.IsEmpty() ? LOCTEXT("UnlockInfo", "Click twice to confirm.") : ResearchStatus; }))
		]);

	// top: settings and unlock buttons, below: both lists side by side at the same height
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 14.f)
		[
			MakeTwoColumns(Times, Unlock)
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeTwoColumns(MakeResearchBrowser(false), MakeResearchBrowser(true))
		];
}

// rows without hover / selection look: the row draws itself (item grid, research lists)
static const FTableRowStyle& PT_PlainRowStyle()
{
	static FTableRowStyle PlainRow = []()
	{
		FTableRowStyle Style = FCoreStyle::Get().GetWidgetStyle<FTableRowStyle>("TableView.Row");
		const FSlateNoResource None;
		Style.SetEvenRowBackgroundBrush(None).SetOddRowBackgroundBrush(None)
			.SetEvenRowBackgroundHoveredBrush(None).SetOddRowBackgroundHoveredBrush(None)
			.SetActiveBrush(None).SetActiveHoveredBrush(None).SetInactiveBrush(None).SetInactiveHoveredBrush(None)
			.SetSelectorFocusedBrush(None);
		return Style;
	}();
	return PlainRow;
}

void SPTMenu::UpdateSchematicRows()
{
	APTSubsystem* S = Sub();
	if (!S) return;
	const TArray<FPTSchematicEntry>& All = S->GetSchematicList();
	if (SchematicIndexPool.Num() != All.Num())
	{
		// list changed (or first time): one brush and one row entry per schematic, made once
		SchematicIndexPool.Reset(All.Num());
		SchematicBrushes.Reset(All.Num());
		for (int32 i = 0; i < All.Num(); ++i)
		{
			SchematicIndexPool.Add(MakeShared<int32>(i));
			TSharedPtr<FSlateBrush> Brush = MakeShared<FSlateBrush>();
			Brush->SetResourceObject(All[i].Icon);
			Brush->ImageSize = FVector2D(32.f, 32.f);
			SchematicBrushes.Add(Brush);
		}
		bSchematicRowsDirty = true;
	}
	const int32 Revision = S->GetPurchasedRevision();
	if (!bSchematicRowsDirty && Revision == SchematicRowsRevision && SchematicRowsFilter[0] == SchematicFilter && SchematicRowsFilter[1] == UnresearchFilter) return;
	bSchematicRowsDirty = false;
	SchematicRowsRevision = Revision;
	SchematicRowsFilter[0] = SchematicFilter;
	SchematicRowsFilter[1] = UnresearchFilter;
	SchematicRows[0].Reset();
	SchematicRows[1].Reset();
	for (int32 i = 0; i < All.Num(); ++i)
	{
		const bool bUnlocked = S->IsSchematicUnlocked(All[i].Class);
		const FString& Filter = bUnlocked ? UnresearchFilter : SchematicFilter;
		if (!Filter.IsEmpty() && !All[i].SearchText.Contains(Filter)) continue;
		SchematicRows[bUnlocked ? 1 : 0].Add(SchematicIndexPool[i]);
	}
	for (const TSharedPtr<SListView<TSharedPtr<int32>>>& View : SchematicView)
	{
		if (View.IsValid()) View->RequestListRefresh();
	}
}

TSharedRef<ITableRow> SPTMenu::MakeSchematicRow(int32 Index, bool bUnlockedList, const TSharedRef<STableViewBase>& Owner)
{
	APTSubsystem* S = Sub();
	if (!S || !S->GetSchematicList().IsValidIndex(Index) || !SchematicBrushes.IsValidIndex(Index))
	{
		return SNew(STableRow<TSharedPtr<int32>>, Owner).Style(&PT_PlainRowStyle()).ShowSelection(false)[SNullWidget::NullWidget];
	}
	const FPTSchematicEntry& Entry = S->GetSchematicList()[Index];
	const TSharedPtr<FSlateBrush> Brush = SchematicBrushes[Index];
	const TSubclassOf<UFGSchematic> Schematic = Entry.Class;
	auto OnClick = [this, Schematic, bUnlockedList]()
	{
		if (APTSubsystem* Sx = Sub())
		{
			ResearchStatus = bUnlockedList ? Sx->UnresearchSchematic(Schematic) : Sx->UnlockSchematic(Schematic);
		}
		return FReply::Handled();
	};
	const FLinearColor OutlineColor = bUnlockedList ? FLinearColor(0.75f, 0.12f, 0.1f) : ControlOutline;

	return SNew(STableRow<TSharedPtr<int32>>, Owner)
		.Style(&PT_PlainRowStyle())
		.ShowSelection(false)
		.Padding(FMargin(0.f, 0.f, 0.f, 4.f))
		[
			SNew(SBorder)
			.BorderImage(White())
			.BorderBackgroundColor(FSlateColor(ControlBg))
			.Padding(FMargin(4.f, 3.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
				[
					SNew(SButton)
					.ButtonStyle(&FlatButton())
					.ToolTipText(bUnlockedList ? LOCTEXT("ClickToUnresearch", "Click to unresearch") : LOCTEXT("ClickToUnlock", "Click to unlock"))
					.OnClicked_Lambda(OnClick)
					[
						SNew(SBorder)
						.BorderImage(White())
						.Padding(1.f)
						.BorderBackgroundColor(FSlateColor(OutlineColor))
						[
							SNew(SImage).Image(Brush.Get()).DesiredSizeOverride(FVector2D(32.f, 32.f))
						]
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).Text(Entry.Name).Font(Font(10, true)).ColorAndOpacity(FSlateColor(TextTitle))
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).Text(Entry.Info).Font(Font(8)).ColorAndOpacity(FSlateColor(TextDim)).AutoWrapText(true)
					]
				]
			]
		];
}

TSharedRef<SWidget> SPTMenu::MakeResearchBrowser(bool bUnlockedList)
{
	FString* Filter = bUnlockedList ? &UnresearchFilter : &SchematicFilter;
	const int32 Side = bUnlockedList ? 1 : 0;
	SAssignNew(SchematicView[Side], SListView<TSharedPtr<int32>>)
	.ListItemsSource(&SchematicRows[Side])
	.SelectionMode(ESelectionMode::None)
	.OnGenerateRow_Lambda([this, bUnlockedList](TSharedPtr<int32> Row, const TSharedRef<STableViewBase>& Owner)
	{
		return MakeSchematicRow(Row.IsValid() ? *Row : INDEX_NONE, bUnlockedList, Owner);
	});
	UpdateSchematicRows();
	TSharedRef<SWidget> List = SchematicView[Side].ToSharedRef();

	// "Risk" button in the title line of the researched list
	TSharedPtr<SWidget> RiskButton;
	if (bUnlockedList)
	{
		RiskButton = MakeHeaderButton(LOCTEXT("RiskBtn", "Risk"), Hex(255, 110, 90), [this]() { return bUnresearchRiskOpen; },
			[this]() { const bool bOpen = !bUnresearchRiskOpen; CloseSidePanels(); bUnresearchRiskOpen = bOpen; }, LOCTEXT("RiskTip", "What can go wrong when unresearching"));
	}

	return MakeGroup(bUnlockedList ? LOCTEXT("GrpResearched", "Researched (click = unresearch)") : LOCTEXT("GrpBrowser", "Research browser"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
		[
			SNew(SEditableTextBox)
			.HintText(LOCTEXT("SearchResearch", "Search, e.g. Miner Mk.3"))
			.Font(Font(10))
			.BackgroundColor(FSlateColor(ControlBg))
			.ForegroundColor(FSlateColor(TextTitle))
			.OnTextChanged_Lambda([Filter](const FText& T) { *Filter = T.ToString().TrimStartAndEnd().ToLower(); }) // lists follow in Tick
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SBox).HeightOverride(322.f)
			[
				List // scrolls by itself
			]
		]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(bUnlockedList
			? LOCTEXT("UnresearchInfo", "Unresearch: click the icon (removes its recipes too).")
			: LOCTEXT("BrowserInfo", "Unlock: click the icon, instantly and free."))],
		RiskButton);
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

void SPTMenu::RebuildItemGrid()
{
	APTSubsystem* S = Sub();
	if (!S || !ItemGrid.IsValid()) return;
	ItemGridFavoritesRevision = S->GetFavoritesRevision();

	const TArray<FPTItemEntry>& List = S->GetItemList();
	if (ItemBrushes.Num() != List.Num())
	{
		// item list changed (or first build): make the brushes once (tiles are made by the tile view when shown)
		ItemBrushes.Reset();
		for (const FPTItemEntry& Entry : List)
		{
			TSharedPtr<FSlateBrush> Brush = MakeShared<FSlateBrush>();
			Brush->SetResourceObject(Entry.Icon);
			Brush->ImageSize = FVector2D(44.f, 44.f);
			ItemBrushes.Add(Brush);
		}
	}

	// favorites first, in the order they were marked, then everything else in the normal order; only matches of the search
	ItemGridFilter = ItemFilter;
	auto Matches = [this, &List](int32 Index) { return ItemFilter.IsEmpty() || List[Index].SearchName.Contains(ItemFilter); };
	TArray<int32> Order;
	for (const FString& Favorite : S->GetFavoriteItems())
	{
		const int32 Index = List.IndexOfByPredicate([&Favorite](const FPTItemEntry& E) { return E.ClassName == Favorite; });
		if (Index != INDEX_NONE && Matches(Index)) Order.Add(Index);
	}
	for (int32 i = 0; i < List.Num(); ++i)
	{
		if (!S->IsFavoriteItem(List[i].ClassName) && Matches(i)) Order.Add(i);
	}

	if (ItemIndexPool.Num() != List.Num())
	{
		ItemIndexPool.Reset(List.Num());
		for (int32 i = 0; i < List.Num(); ++i) ItemIndexPool.Add(MakeShared<int32>(i));
	}
	ItemRows.Reset(Order.Num());
	for (const int32 Index : Order) ItemRows.Add(ItemIndexPool[Index]);
	ItemGrid->RequestListRefresh();
}

TSharedRef<SWidget> SPTMenu::MakeItemTile(int32 Index)
{
	APTSubsystem* S = Sub();
	const FPTItemEntry& Entry = S->GetItemList()[Index];
	const TSharedPtr<FSlateBrush> Brush = ItemBrushes[Index];
	const TSubclassOf<UFGItemDescriptor> ItemClass = Entry.Class;
	const FString ClassName = Entry.ClassName;
	// favorite state is read live, so the tile never has to be rebuilt for it
	auto IsFavorite = [this, ClassName]() { const APTSubsystem* Sx = Sub(); return Sx && Sx->IsFavoriteItem(ClassName); };

	// the star asks its tile whether the mouse is over it; the tile only exists after SAssignNew, so it is filled in below
	TSharedRef<TWeakPtr<SOverlay>> TileRef = MakeShared<TWeakPtr<SOverlay>>();
	TSharedPtr<SOverlay> Tile;
	SAssignNew(Tile, SOverlay)
	+ SOverlay::Slot()
	[
		SNew(SButton)
		.ButtonStyle(&FlatButton())
		.ToolTipText(Entry.Name)
		.OnClicked_Lambda([this, ItemClass]()
		{
			if (APTSubsystem* Sx = Sub()) ItemStatus = Sx->GiveItem(ItemClass, Sx->GetSettings().GiveAmount);
			return FReply::Handled();
		})
		[
			SNew(SBorder)
			.BorderImage(White())
			.BorderBackgroundColor(FSlateColor(ControlBg))
			.Padding(4.f)
			[
				SNew(SImage).Image(Brush.Get()).DesiredSizeOverride(FVector2D(44.f, 44.f))
			]
		]
	]
	+ SOverlay::Slot()
	.HAlign(HAlign_Right)
	.VAlign(VAlign_Top)
	[
		SNew(SButton)
		.ButtonStyle(&FlatButton())
		.ContentPadding(FMargin(1.f))
		.ToolTipText_Lambda([IsFavorite]() { return IsFavorite() ? LOCTEXT("Unfavorite", "Remove from favorites") : LOCTEXT("Favorite", "Add to favorites"); })
		.Visibility_Lambda([IsFavorite, TileRef]()
		{
			// favorites always show their star, the others only while the mouse is over the item
			const TSharedPtr<SOverlay> T = TileRef->Pin();
			return IsFavorite() || (T.IsValid() && T->IsHovered()) ? EVisibility::Visible : EVisibility::Collapsed;
		})
		.OnClicked_Lambda([this, ClassName]()
		{
			if (APTSubsystem* Sx = Sub()) Sx->ToggleFavoriteItem(ClassName);
			bItemGridDirty = true; // new order next frame, not inside this click
			return FReply::Handled();
		})
		[
			SNew(SImage)
			.Image_Lambda([IsFavorite]() { return Icon(IsFavorite() ? TEXT("star") : TEXT("star_outline")); })
			.DesiredSizeOverride(FVector2D(15.f, 15.f))
			.ColorAndOpacity_Lambda([IsFavorite]() { return FSlateColor(IsFavorite() ? FLinearColor(1.f, 0.78f, 0.15f) : FLinearColor(1.f, 1.f, 1.f, 0.85f)); })
		]
	];
	*TileRef = Tile;
	return Tile.ToSharedRef();
}

TSharedRef<SWidget> SPTMenu::MakeItemsPage()
{
	SAssignNew(ItemGrid, STileView<TSharedPtr<int32>>)
	.ListItemsSource(&ItemRows)
	.SelectionMode(ESelectionMode::None)
	.ItemWidth(57.f)  // 44 icon + 2 x 4 padding + 5 gap
	.ItemHeight(57.f)
	.ItemAlignment(EListItemAlignment::LeftAligned)
	.OnGenerateTile_Lambda([this](TSharedPtr<int32> Row, const TSharedRef<STableViewBase>& Owner) -> TSharedRef<ITableRow>
	{
		const int32 Index = Row.IsValid() ? *Row : INDEX_NONE;
		const APTSubsystem* S = Sub();
		const bool bValid = S && ItemBrushes.IsValidIndex(Index) && const_cast<APTSubsystem*>(S)->GetItemList().IsValidIndex(Index);
		return SNew(STableRow<TSharedPtr<int32>>, Owner)
			.Style(&PT_PlainRowStyle())
			.ShowSelection(false)
			.Padding(FMargin(0.f, 0.f, 5.f, 5.f))
			[
				bValid ? MakeItemTile(Index) : SNullWidget::NullWidget
			];
	});
	RebuildItemGrid();
	TSharedRef<SWidget> Grid = ItemGrid.ToSharedRef();

	TSharedRef<SWidget> FavoritesButton = MakeHeaderButton(LOCTEXT("FavPanelBtn", "Favorites"), FLinearColor(1.f, 0.78f, 0.15f),
		[this]() { return bFavoritesPanelOpen; },
		[this]() { const bool bOpen = !bFavoritesPanelOpen; CloseSidePanels(); bFavoritesPanelOpen = bOpen; CloseInfoPopup(); },
		LOCTEXT("FavPanelTip", "List of the favorites: sort the favorites bar"));
	TSharedRef<SWidget> Items = MakeGroup(LOCTEXT("GrpItemList", "Items"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
		[
			SNew(SEditableTextBox)
			.HintText(LOCTEXT("Search", "Type to search"))
			.Font(Font(10))
			.BackgroundColor(FSlateColor(ControlBg))
			.ForegroundColor(FSlateColor(TextTitle))
			.OnTextChanged_Lambda([this](const FText& T) { ItemFilter = T.ToString().TrimStartAndEnd().ToLower(); bItemGridDirty = true; })
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SBox).HeightOverride(300.f)
			[
				Grid // scrolls by itself
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4.f, 0.f, 16.f, 0.f)
			[
				SNew(STextBlock).Text(LOCTEXT("GiveMe", "Give me")).Font(Font(10)).ColorAndOpacity(FSlateColor(TextNormal))
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				MakeChoiceRow({ 1, 10, 100, 1000 },
					[this]() { const APTSubsystem* S = Sub(); return S ? const_cast<APTSubsystem*>(S)->GetSettings().GiveAmount : 100; },
					[this](int32 V) { if (APTSubsystem* S = Sub()) { S->GetSettings().GiveAmount = V; S->SaveSettings(); } },
					FString())
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(4.f, 8.f, 0.f, 0.f)
		[
			TrackAccent(SNew(STextBlock).Font(Font(10, true))
			.Text_Lambda([this]() { return ItemStatus.IsEmpty() ? LOCTEXT("ClickItem", "Click an item to get the selected amount.") : ItemStatus; }))
		], FavoritesButton);

	TSharedRef<SWidget> Slots = MakeGroup(LOCTEXT("GrpSlots", "Inventory"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[MakeToggle(LOCTEXT("TrashEverything", "Trash everything (trash can destroys any item)"), PT_SUB_CALL(S->GetTrashEverything(), false), PT_SUB_SET(SetTrashEverything), LOCTEXT("TipSetTrashEverything", "The inventory trash can destroys any item"))]
		+ SVerticalBox::Slot().AutoHeight().Padding(4.f, 0.f, 0.f, 6.f)
		[
			SNew(STextBlock).Font(Font(10)).ColorAndOpacity(FSlateColor(TextNormal))
			.Text_Lambda([this]()
			{
				const APTSubsystem* S = Sub();
				return FText::Format(LOCTEXT("SlotCount", "Current slots: {0}  (adding is permanent)"), FText::AsNumber(S ? S->GetInventorySlotCount() : 0));
			})
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeChoiceRow({ 10, 25, 50, 100 },
				[]() { return -1; },
				[this](int32 V) { if (APTSubsystem* S = Sub()) ItemStatus = S->AddInventorySlots(V); },
				TEXT("+"))
		]);

	auto MakeBarToggle = [this](const FText& Label, bool FPTSettings::* Member)
	{
		return MakeToggle(Label,
			[this, Member]() { APTSubsystem* S = Sub(); return S ? S->GetSettings().*Member : false; },
			[this, Member](bool b) { if (APTSubsystem* S = Sub()) { S->GetSettings().*Member = b; S->SaveSettings(); } });
	};
	TSharedRef<SWidget> FavBar = MakeGroup(LOCTEXT("GrpFavBar", "Favorites bar"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f)[MakeBarToggle(LOCTEXT("FavBarShow", "Show"), &FPTSettings::bFavBarVisible)]
			+ SHorizontalBox::Slot().FillWidth(1.f)[MakeBarToggle(LOCTEXT("FavBarLock", "Lock"), &FPTSettings::bFavBarLocked)]
			+ SHorizontalBox::Slot().FillWidth(1.f)[MakeBarToggle(LOCTEXT("FavBarVertical", "Vertical"), &FPTSettings::bFavBarVertical)]
		]
		+ SVerticalBox::Slot().AutoHeight()[MakeBarSizeSliders(&FPTSettings::FavBarWidth, &FPTSettings::FavBarHeight)]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("FavBarInfo", "Click: gives you the set amount.\nMove: drag it by the colored strip."))]);

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)[Items]
		+ SVerticalBox::Slot().AutoHeight()[MakeTwoColumns(FavBar, Slots)];
}

void SPTMenu::RebuildResourceFilter()
{
	APTSubsystem* S = Sub();
	if (!S || !ResourceFilterList.IsValid()) return;
	ResourceFilterList->ClearChildren();
	ResourceBrushes.Reset();

	const TArray<FPTResourceType> Types = S->GetResourceTypes();
	if (Types.Num() == 0)
	{
		ResourceFilterList->AddSlot().AutoHeight()[MakeNote(LOCTEXT("ResNone", "No resource nodes found."))];
		return;
	}
	for (const FPTResourceType& Type : Types)
	{
		TSharedPtr<FSlateBrush> Brush = MakeShared<FSlateBrush>();
		Brush->SetResourceObject(Type.Icon);
		Brush->ImageSize = FVector2D(26.f, 26.f);
		ResourceBrushes.Add(Brush);
		const FString ClassName = Type.ClassName;
		auto IsShown = [this, ClassName]() { const APTSubsystem* Sx = Sub(); return Sx && Sx->IsResourceTypeShown(ClassName); };

		ResourceFilterList->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 2.f)
		[
			SNew(SButton)
			.ButtonStyle(&FlatButton())
			.ContentPadding(0.f)
			.OnClicked_Lambda([this, ClassName, IsShown]() { if (APTSubsystem* Sx = Sub()) Sx->SetResourceTypeShown(ClassName, !IsShown()); return FReply::Handled(); })
			[
				SNew(SBorder)
				.BorderImage(White())
				.BorderBackgroundColor(FSlateColor(ControlBg))
				.Padding(FMargin(8.f, 3.f))
				[
					SNew(SHorizontalBox)
					// check box like the toggles
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
					[
						SNew(SBorder)
						.BorderImage(White())
						.Padding(1.f)
						.BorderBackgroundColor(FSlateColor(ControlOutline))
						[
							SNew(SBorder)
							.BorderImage(White())
							.BorderBackgroundColor_Lambda([this, IsShown]() { return FSlateColor(IsShown() ? GetAccent() : ControlBg); })
							[
								SNew(SBox).WidthOverride(10.f).HeightOverride(10.f)
							]
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
					[
						SNew(SImage).Image(Brush.Get()).DesiredSizeOverride(FVector2D(26.f, 26.f))
						.ColorAndOpacity_Lambda([IsShown]() { return FSlateColor(FLinearColor(1.f, 1.f, 1.f, IsShown() ? 1.f : 0.35f)); })
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock).Text(Type.Name).Font(Font(10))
							.ColorAndOpacity_Lambda([IsShown]() { return FSlateColor(IsShown() ? TextTitle : TextDim); })
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock)
							.Visibility(Type.MaxRate > 0.f ? EVisibility::Visible : EVisibility::Collapsed)
							.Text(FText::Format(LOCTEXT("ResRate", "{0} / {1} {2}/min"),
								FText::AsNumber(FMath::RoundToInt(Type.CurrentRate)), FText::AsNumber(FMath::RoundToInt(Type.MaxRate)),
								FText::FromString(Type.bFluid ? TEXT("m³") : TEXT(""))))
							.ToolTipText(LOCTEXT("ResRateTip", "Mined now / world maximum (every node with the best extractor at 250 %)"))
							.Font(Font(8)).ColorAndOpacity(FSlateColor(TextDim))
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(FText::FromString(FString::Printf(TEXT("%d / %d"), Type.Used, Type.Count)))
						.ToolTipText(LOCTEXT("ResUsedTip", "Nodes with a miner or extractor / all nodes"))
						.Font(Font(9)).ColorAndOpacity(FSlateColor(TextDim))
					]
				]
			]
		];
	}
}

TSharedRef<SWidget> SPTMenu::MakePurityButton(int32 Purity, const FText& Label, const FLinearColor& Color)
{
	auto IsShown = [this, Purity]() { const APTSubsystem* S = Sub(); return S && S->IsResourcePurityShown(Purity); };
	return SNew(SBox).HeightOverride(28.f)
	[
		SNew(SBorder)
		.BorderImage(White())
		.Padding(1.f)
		.BorderBackgroundColor_Lambda([IsShown, Color]() { return FSlateColor(IsShown() ? Color : ControlOutline); })
		[
			SNew(SButton)
			.ButtonStyle(&DarkButton())
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			.ContentPadding(0.f)
			.OnClicked_Lambda([this, Purity, IsShown]() { if (APTSubsystem* S = Sub()) S->SetResourcePurityShown(Purity, !IsShown()); return FReply::Handled(); })
			[
				SNew(STextBlock).Text(Label).Font(Font(9, true))
				.ColorAndOpacity_Lambda([IsShown, Color]() { return FSlateColor(IsShown() ? Color : TextDim); })
			]
		]
	];
}

TSharedRef<SWidget> SPTMenu::MakeCreatureOptionButton(int32 Kind, bool bNames, const FText& Label)
{
	auto IsOn = [this, Kind, bNames]() { const APTSubsystem* S = Sub(); return S && (bNames ? S->GetSettings().bCreatureNames[Kind] : S->GetSettings().bCreatureNumbers[Kind]); };
	return SNew(SBox).HeightOverride(28.f)
	[
		SNew(SBorder)
		.BorderImage(White())
		.Padding(1.f)
		.BorderBackgroundColor_Lambda([this, IsOn]() { return FSlateColor(IsOn() ? GetAccent() : ControlOutline); })
		[
			SNew(SButton)
			.ButtonStyle(&DarkButton())
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			.ContentPadding(0.f)
			.OnClicked_Lambda([this, Kind, bNames]()
			{
				if (APTSubsystem* S = Sub())
				{
					bool& Value = bNames ? S->GetSettings().bCreatureNames[Kind] : S->GetSettings().bCreatureNumbers[Kind];
					Value = !Value;
					S->SaveSettings();
				}
				return FReply::Handled();
			})
			[
				SNew(STextBlock).Text(Label).Font(Font(9, true))
				.ColorAndOpacity_Lambda([this, IsOn]() { return FSlateColor(IsOn() ? GetAccent() : TextDim); })
			]
		]
	];
}

void SPTMenu::RebuildCreatureFilter(bool bPassive)
{
	const int32 Index = bPassive ? 1 : 0;
	APTSubsystem* S = Sub();
	if (!S || !CreatureFilterList[Index].IsValid()) return;
	CreatureFilterList[Index]->ClearChildren();
	CreatureBrushes[Index].Reset();

	const TArray<FPTCreatureType> Types = S->GetCreatureTypes(bPassive);
	if (Types.Num() == 0)
	{
		CreatureFilterList[Index]->AddSlot().AutoHeight()[MakeNote(LOCTEXT("CreatureNone", "No creatures found."))];
		return;
	}
	for (const FPTCreatureType& Type : Types)
	{
		TSharedPtr<FSlateBrush> Brush = MakeShared<FSlateBrush>();
		Brush->SetResourceObject(Type.Icon);
		Brush->ImageSize = FVector2D(26.f, 26.f);
		CreatureBrushes[Index].Add(Brush);
		const FString ClassName = Type.ClassName;
		auto IsShown = [this, ClassName]() { const APTSubsystem* Sx = Sub(); return Sx && Sx->IsCreatureTypeShown(ClassName); };

		CreatureFilterList[Index]->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 2.f)
		[
			SNew(SButton)
			.ButtonStyle(&FlatButton())
			.ContentPadding(0.f)
			.OnClicked_Lambda([this, ClassName, IsShown]() { if (APTSubsystem* Sx = Sub()) Sx->SetCreatureTypeShown(ClassName, !IsShown()); return FReply::Handled(); })
			[
				SNew(SBorder)
				.BorderImage(White())
				.BorderBackgroundColor(FSlateColor(ControlBg))
				.Padding(FMargin(8.f, 3.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
					[
						SNew(SBorder)
						.BorderImage(White())
						.Padding(1.f)
						.BorderBackgroundColor(FSlateColor(ControlOutline))
						[
							SNew(SBorder)
							.BorderImage(White())
							.BorderBackgroundColor_Lambda([this, IsShown]() { return FSlateColor(IsShown() ? GetAccent() : ControlBg); })
							[
								SNew(SBox).WidthOverride(10.f).HeightOverride(10.f)
							]
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
					[
						SNew(SBox).WidthOverride(26.f).HeightOverride(26.f)
						[
							SNew(SImage).Image(Brush.Get())
							.Visibility(Type.Icon ? EVisibility::Visible : EVisibility::Hidden)
							.ColorAndOpacity_Lambda([IsShown]() { return FSlateColor(FLinearColor(1.f, 1.f, 1.f, IsShown() ? 1.f : 0.35f)); })
						]
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(STextBlock).Text(Type.Name).Font(Font(10))
						.ColorAndOpacity_Lambda([IsShown]() { return FSlateColor(IsShown() ? TextTitle : TextDim); })
					]
				]
			]
		];
	}
}

TSharedRef<SWidget> SPTMenu::MakeCreatureFilterPanel(bool bPassive)
{
	const int32 Index = bPassive ? 1 : 0;
	SAssignNew(CreatureFilterList[Index], SVerticalBox);

	return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(WindowOutline)).Padding(1.f)
	[
		SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(ContentBg)).Padding(FMargin(14.f, 10.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text(bPassive ? LOCTEXT("CreatureFilterPassive", "Passive creature health") : LOCTEXT("CreatureFilterEnemy", "Enemy health"))
					.Font(Font(10, true)).ColorAndOpacity(FSlateColor(TextTitle))
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SButton)
					.ButtonStyle(&FlatButton())
					.ToolTipText(LOCTEXT("CreatureFilterClose", "Close"))
					.OnClicked_Lambda([this, Index]() { bCreatureFilterOpen[Index] = false; return FReply::Handled(); })
					[
						SNew(STextBlock).Text(FText::FromString(TEXT("X"))).Font(Font(11, true)).ColorAndOpacity(FSlateColor(Hex(150, 150, 150)))
					]
				]
			]
			// shown over the bar
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 4.f, 0.f)[MakeCreatureOptionButton(Index, true, LOCTEXT("CreatureNames", "Name"))]
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(4.f, 0.f, 0.f, 0.f)[MakeCreatureOptionButton(Index, false, LOCTEXT("CreatureNumbers", "Health numbers"))]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 4.f, 0.f)
				[
					SNew(SBox).HeightOverride(28.f)[MakeButton(LOCTEXT("CreatureAll", "All"), [this, bPassive]() { if (APTSubsystem* S = Sub()) S->SetAllCreatureTypesShown(bPassive, true); })]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(4.f, 0.f, 0.f, 0.f)
				[
					SNew(SBox).HeightOverride(28.f)[MakeButton(LOCTEXT("CreatureNoneBtn", "None"), [this, bPassive]() { if (APTSubsystem* S = Sub()) S->SetAllCreatureTypesShown(bPassive, false); })]
				]
			]
			+ SVerticalBox::Slot().FillHeight(1.f)
			[
				SNew(SScrollBox)
				.ScrollBarThickness(FVector2D(4.f, 4.f))
				+ SScrollBox::Slot()
				[
					CreatureFilterList[Index].ToSharedRef()
				]
			]
		]
	];
}

TSharedRef<SWidget> SPTMenu::MakeRiskPanel()
{
	return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(WindowOutline)).Padding(1.f)
	[
		SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(ContentBg)).Padding(FMargin(14.f, 10.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text(LOCTEXT("RiskTitle", "Unresearch: risk")).Font(Font(10, true)).ColorAndOpacity(FSlateColor(Hex(255, 110, 90)))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SButton)
					.ButtonStyle(&FlatButton())
					.ContentPadding(FMargin(4.f, 0.f))
					.OnClicked_Lambda([this]() { bUnresearchRiskOpen = false; return FReply::Handled(); })
					[
						SNew(STextBlock).Text(FText::FromString(TEXT("X"))).Font(Font(11, true)).ColorAndOpacity(FSlateColor(TextNormal))
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).Font(Font(10)).ColorAndOpacity(FSlateColor(TextNormal)).AutoWrapText(true)
				.Text(LOCTEXT("RiskText", "The game itself can not take back a research or milestone. Unresearching removes the unlock and its recipes, but things that depend on it can break: buildings you already placed, recipes set in machines, later milestones or scripted events.\n\nSome of it can stay broken in your save.\n\nMake a backup save before you unresearch anything. Use it at your own risk."))
			]
		]
	];
}

void SPTMenu::RebuildCollectibleFilter()
{
	if (!CollectibleFilterList.IsValid()) return;
	CollectibleFilterList->ClearChildren();
	CollectibleBrushes.Reset();

	for (int32 Type = 0; Type < APTSubsystem::NumCollectibleTypes; ++Type)
	{
		TSharedPtr<FSlateBrush> Brush = MakeShared<FSlateBrush>();
		Brush->SetResourceObject(APTSubsystem::GetCollectibleIcon(Type));
		Brush->ImageSize = FVector2D(26.f, 26.f);
		CollectibleBrushes.Add(Brush);
		const FLinearColor Color = APTSubsystem::GetCollectibleColor(Type);
		auto IsShown = [this, Type]() { const APTSubsystem* Sx = Sub(); return Sx && Sx->IsCollectibleShown(Type); };

		CollectibleFilterList->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 2.f)
		[
			SNew(SButton)
			.ButtonStyle(&FlatButton())
			.ContentPadding(0.f)
			.OnClicked_Lambda([this, Type, IsShown]() { if (APTSubsystem* Sx = Sub()) Sx->SetCollectibleShown(Type, !IsShown()); return FReply::Handled(); })
			[
				SNew(SBorder)
				.BorderImage(White())
				.BorderBackgroundColor(FSlateColor(ControlBg))
				.Padding(FMargin(8.f, 3.f))
				[
					SNew(SHorizontalBox)
					// check box like the toggles
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
					[
						SNew(SBorder)
						.BorderImage(White())
						.Padding(1.f)
						.BorderBackgroundColor(FSlateColor(ControlOutline))
						[
							SNew(SBorder)
							.BorderImage(White())
							.BorderBackgroundColor_Lambda([this, IsShown]() { return FSlateColor(IsShown() ? GetAccent() : ControlBg); })
							[
								SNew(SBox).WidthOverride(10.f).HeightOverride(10.f)
							]
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
					[
						SNew(SImage).Image(Brush.Get()).DesiredSizeOverride(FVector2D(26.f, 26.f))
						.ColorAndOpacity_Lambda([IsShown]() { return FSlateColor(FLinearColor(1.f, 1.f, 1.f, IsShown() ? 1.f : 0.35f)); })
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock).Text(APTSubsystem::GetCollectibleName(Type)).Font(Font(10))
							.ColorAndOpacity_Lambda([IsShown]() { return FSlateColor(IsShown() ? TextTitle : TextDim); })
						]
						// the dot color on the map
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 1.f, 4.f, 0.f)
							[
								SNew(SBox).WidthOverride(8.f).HeightOverride(8.f)
								[
									SNew(SImage).Image(Icon(TEXT("dot"))).ColorAndOpacity(FSlateColor(Color))
								]
							]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
							[
								SNew(STextBlock).Text(LOCTEXT("ColOnMap", "on the map")).Font(Font(8)).ColorAndOpacity(FSlateColor(TextDim))
							]
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text_Lambda([this, Type]() { const APTSubsystem* Sx = Sub(); return FText::AsNumber(Sx ? Sx->GetCollectibleCount(Type) : 0); })
						.ToolTipText(LOCTEXT("ColCountTip", "Left to find"))
						.Font(Font(9)).ColorAndOpacity(FSlateColor(TextDim))
					]
				]
			]
		];
	}
}

TSharedRef<SWidget> SPTMenu::MakeCollectibleFilterPanel()
{
	SAssignNew(CollectibleFilterList, SVerticalBox);

	return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(WindowOutline)).Padding(1.f)
	[
		SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(ContentBg)).Padding(FMargin(14.f, 10.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
				[
					SNew(STextBlock).Text(LOCTEXT("ColFilterTitle", "Collectibles on map")).Font(Font(10, true)).ColorAndOpacity(FSlateColor(TextTitle))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					MakeInfoButton(LOCTEXT("ColFilterTitleInfo", "Collectibles on map"), LOCTEXT("ColFilterInfo", "Shown: only checked collectibles are drawn on the map while \"Show collectibles on map\" is on.\nRight: how many are left to find in the whole world, also in parts of the map that are not loaded.\nCollected: they disappear."))
				]
				+ SHorizontalBox::Slot().FillWidth(1.f)
				[
					SNew(SSpacer)
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SButton)
					.ButtonStyle(&FlatButton())
					.ToolTipText(LOCTEXT("ColFilterClose", "Close"))
					.OnClicked_Lambda([this]() { bCollectibleFilterOpen = false; CloseInfoPopup(); return FReply::Handled(); })
					[
						SNew(STextBlock).Text(FText::FromString(TEXT("X"))).Font(Font(11, true)).ColorAndOpacity(FSlateColor(Hex(150, 150, 150)))
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 4.f, 0.f)
				[
					SNew(SBox).HeightOverride(28.f)[MakeButton(LOCTEXT("ColAll", "All"), [this]() { if (APTSubsystem* S = Sub()) S->SetAllCollectiblesShown(true); })]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(4.f, 0.f, 0.f, 0.f)
				[
					SNew(SBox).HeightOverride(28.f)[MakeButton(LOCTEXT("ColNoneBtn", "None"), [this]() { if (APTSubsystem* S = Sub()) S->SetAllCollectiblesShown(false); })]
				]
			]
			+ SVerticalBox::Slot().FillHeight(1.f)
			[
				CollectibleFilterList.ToSharedRef()
			]
		]
	];
}

TSharedRef<SWidget> SPTMenu::MakeLockedCheckRow(const FText& Name, const FText& Desc, TFunction<bool()> IsOn, TFunction<bool()> IsLast, TFunction<void()> Toggle)
{
	// check box row like the collectible filter; colors only change through RefreshStateVisuals.
	// IsLast: the only one still checked, it can not be unchecked (Toggle refuses it) and shows "last one"
	TSharedPtr<SBorder> Box;
	TSharedPtr<STextBlock> NameText, LockedText;
	TSharedRef<SWidget> Row = SNew(SButton)
		.ButtonStyle(&FlatButton())
		.ContentPadding(0.f)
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
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						FitText(SAssignNew(NameText, STextBlock).Text(Name).Font(Font(10)), HAlign_Left)
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						FitText(SNew(STextBlock).Text(Desc).Font(Font(8)).ColorAndOpacity(FSlateColor(TextDim)), HAlign_Left)
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f, 0.f, 0.f)
				[
					SAssignNew(LockedText, STextBlock)
					.Text(LOCTEXT("TimeBarLocked", "last one"))
					.ToolTipText(LOCTEXT("TipTimeBarLocked", "At least one value stays shown"))
					.Font(Font(8))
					.ColorAndOpacity(FSlateColor(TextDim))
				]
			]
		];

	TWeakPtr<SBorder> WeakBox = Box;
	TWeakPtr<STextBlock> WeakName = NameText;
	TWeakPtr<STextBlock> WeakLocked = LockedText;
	AddStateVisual(MoveTemp(IsOn),
		[WeakBox, WeakName](bool bOn, const FLinearColor& Accent)
		{
			if (TSharedPtr<SBorder> B = WeakBox.Pin()) B->SetBorderBackgroundColor(FSlateColor(bOn ? Accent : ControlBg));
			if (TSharedPtr<STextBlock> T = WeakName.Pin()) T->SetColorAndOpacity(FSlateColor(bOn ? TextTitle : TextDim));
		});
	// "last one": this is the only value left, it can not be unchecked (Hidden keeps the row layout as it is)
	AddStateVisual(MoveTemp(IsLast),
		[WeakLocked](bool bOn, const FLinearColor&)
		{
			if (TSharedPtr<STextBlock> T = WeakLocked.Pin()) T->SetVisibility(bOn ? EVisibility::Visible : EVisibility::Hidden);
		});
	return Row;
}

TSharedRef<SWidget> SPTMenu::MakeTimeBarPartRow(int32 Part, const FText& Name, const FText& Desc)
{
	return MakeLockedCheckRow(Name, Desc,
		[this, Part]() { const APTSubsystem* Sx = Sub(); return !Sx || Sx->IsTimeBarPartShown(Part); },
		[this, Part]() { const APTSubsystem* Sx = Sub(); return Sx && Sx->IsTimeBarPartShown(Part) && Sx->GetTimeBarPartCount() <= 1; },
		// the last value still shown stays on: SetTimeBarPartShown refuses to hide it
		[this, Part]() { if (APTSubsystem* Sx = Sub()) Sx->SetTimeBarPartShown(Part, !Sx->IsTimeBarPartShown(Part)); });
}

TSharedRef<SWidget> SPTMenu::MakeLengthTypeRow(int32 Type, const FText& Name, const FText& Desc)
{
	return MakeLockedCheckRow(Name, Desc,
		[this, Type]() { const APTSubsystem* Sx = Sub(); return !Sx || Sx->IsLengthTypeShown(Type); },
		[this, Type]() { const APTSubsystem* Sx = Sub(); return Sx && Sx->IsLengthTypeShown(Type) && Sx->GetLengthTypeCount() <= 1; },
		[this, Type]() { if (APTSubsystem* Sx = Sub()) Sx->SetLengthTypeShown(Type, !Sx->IsLengthTypeShown(Type)); });
}

TSharedRef<SWidget> SPTMenu::MakeLengthPanel()
{
	return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(WindowOutline)).Padding(1.f)
	[
		SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(ContentBg)).Padding(FMargin(14.f, 10.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
				[
					SNew(STextBlock).Text(LOCTEXT("LengthPanelTitle", "Unlimited length")).Font(Font(10, true)).ColorAndOpacity(FSlateColor(TextTitle))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					MakeInfoButton(LOCTEXT("LengthPanelTitle", "Unlimited length"), LOCTEXT("LengthPanelInfo", "Checked: these get no length limit while \"Unlimited length\" is on. Unchecked ones keep the normal limit of the game.\nAt least one always stays checked."))
				]
				+ SHorizontalBox::Slot().FillWidth(1.f)
				[
					SNew(SSpacer)
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SButton)
					.ButtonStyle(&FlatButton())
					.ToolTipText(LOCTEXT("ResFilterClose", "Close"))
					.OnClicked_Lambda([this]() { bLengthPanelOpen = false; CloseInfoPopup(); RefreshStateVisuals(); return FReply::Handled(); })
					[
						SNew(STextBlock).Text(FText::FromString(TEXT("X"))).Font(Font(11, true)).ColorAndOpacity(FSlateColor(Hex(150, 150, 150)))
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 2.f)[MakeLengthTypeRow(0, LOCTEXT("LengthBelts", "Belts"), LOCTEXT("LengthBeltsDesc", "All conveyor belts"))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 2.f)[MakeLengthTypeRow(1, LOCTEXT("LengthPipes", "Pipes"), LOCTEXT("LengthPipesDesc", "All pipelines"))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 2.f)[MakeLengthTypeRow(2, LOCTEXT("LengthLifts", "Conveyor lifts"), LOCTEXT("LengthLiftsDesc", "All conveyor lifts"))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 2.f)[MakeLengthTypeRow(3, LOCTEXT("LengthWires", "Power wires"), LOCTEXT("LengthWiresDesc", "Between poles and power towers"))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 2.f)[MakeLengthTypeRow(4, LOCTEXT("LengthPaths", "Vehicle paths"), LOCTEXT("LengthPathsDesc", "Paths for tractors, trucks and explorers"))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 2.f)[MakeLengthTypeRow(5, LOCTEXT("LengthRails", "Railways"), LOCTEXT("LengthRailsDesc", "Built as normal track pieces"))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
			[
				MakeNote(LOCTEXT("LengthNote", "At least one always stays checked, so \"Unlimited length\" always does something."))
			]
		]
	];
}

TSharedRef<SWidget> SPTMenu::MakeTimeBarPanel()
{
	return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(WindowOutline)).Padding(1.f)
	[
		SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(ContentBg)).Padding(FMargin(14.f, 10.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
				[
					SNew(STextBlock).Text(LOCTEXT("TimeBarPanelTitle", "Time bar")).Font(Font(10, true)).ColorAndOpacity(FSlateColor(TextTitle))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					MakeInfoButton(LOCTEXT("TimeBarPanelTitle", "Time bar"), LOCTEXT("TimeBarPanelInfo", "Shown: only checked values are in the time bar at the top of the screen while \"Show time bar\" is on.\nAt least one value always stays checked, so the bar is never empty."))
				]
				+ SHorizontalBox::Slot().FillWidth(1.f)
				[
					SNew(SSpacer)
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SButton)
					.ButtonStyle(&FlatButton())
					.ToolTipText(LOCTEXT("ResFilterClose", "Close"))
					.OnClicked_Lambda([this]() { bTimeBarPanelOpen = false; CloseInfoPopup(); RefreshStateVisuals(); return FReply::Handled(); })
					[
						SNew(STextBlock).Text(FText::FromString(TEXT("X"))).Font(Font(11, true)).ColorAndOpacity(FSlateColor(Hex(150, 150, 150)))
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 2.f)
			[
				MakeTimeBarPartRow(0, LOCTEXT("TimeBarSession", "Session"), LOCTEXT("TimeBarSessionDesc", "Time since the game was started"))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 2.f)
			[
				MakeTimeBarPartRow(1, LOCTEXT("TimeBarIngame", "In-game time"), LOCTEXT("TimeBarIngameDesc", "Time of day in your world"))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 2.f)
			[
				MakeTimeBarPartRow(2, LOCTEXT("TimeBarLocal", "Local time"), LOCTEXT("TimeBarLocalDesc", "Clock of your PC"))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
			[
				MakeNote(LOCTEXT("TimeBarNote", "At least one value always stays shown, so the time bar is never empty."))
			]
		]
	];
	SyncCustomSwatches();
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
	bFavoritesPanelOpen = false;
	bTimeBarPanelOpen = false;
	bLengthPanelOpen = false;
	bInfListPanelOpen = false;
}

TSharedRef<SWidget> SPTMenu::MakeLanguageButton()
{
	// flag of the language shown now; click opens / closes the language panel
	return SNew(SButton)
		.ButtonStyle(&FlatButton())
		.ContentPadding(FMargin(2.f))
		.ToolTipText(LOCTEXT("LanguageTip", "Language"))
		.OnClicked_Lambda([this]()
		{
			const bool bOpen = !bLanguagePanelOpen;
			CloseSidePanels();
			bLanguagePanelOpen = bOpen;
			CloseInfoPopup();
			return FReply::Handled();
		})
		[
			SNew(SBorder)
			.BorderImage(White())
			.Padding(1.f)
			.BorderBackgroundColor_Lambda([this]() { return FSlateColor(bLanguagePanelOpen ? GetAccent() : FLinearColor::Transparent); })
			[
				SNew(SImage)
				.Image_Lambda([]() { const PTLoc::FLanguage* L = PTLoc::FindLanguage(PTLoc::GetActiveCode()); return Icon(L ? L->FlagIcon : FString(TEXT("flag_en"))); })
				.DesiredSizeOverride(FVector2D(24.f, 16.f))
			]
		];
}

TSharedRef<SWidget> SPTMenu::MakeLanguageRow(const FString& Setting, const FString& FlagIcon, TAttribute<FText> Name)
{
	auto IsChosen = [this, Setting]() { const APTSubsystem* S = Sub(); return S && S->GetLanguageSetting() == Setting; };
	// Auto row: the flag of the game's language
	TSharedRef<SImage> Flag = SNew(SImage).DesiredSizeOverride(FVector2D(30.f, 20.f));
	if (FlagIcon.IsEmpty())
	{
		Flag->SetImage(TAttribute<const FSlateBrush*>::CreateLambda([]() { const PTLoc::FLanguage* L = PTLoc::FindLanguage(PTLoc::GetGameLanguageCode()); return Icon(L ? L->FlagIcon : FString(TEXT("flag_en"))); }));
	}
	else
	{
		Flag->SetImage(Icon(FlagIcon));
	}
	return SNew(SBox).HeightOverride(34.f)
	[
		SNew(SBorder)
		.BorderImage(White())
		.Padding(1.f)
		.BorderBackgroundColor_Lambda([this, IsChosen]() { return FSlateColor(IsChosen() ? GetAccent() : ControlOutline); })
		[
			SNew(SButton)
			.ButtonStyle(&DarkButton())
			.ContentPadding(FMargin(8.f, 0.f))
			.VAlign(VAlign_Center)
			.OnClicked_Lambda([this, Setting]() { if (APTSubsystem* S = Sub()) S->SetLanguage(Setting); return FReply::Handled(); })
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
				[
					SNew(SBox).WidthOverride(30.f).HeightOverride(20.f)
					[
						Flag
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text(Name).Font(Font(10, true))
					.ColorAndOpacity_Lambda([this, IsChosen]() { return FSlateColor(IsChosen() ? GetAccent() : TextNormal); })
				]
			]
		]
	];
}

TSharedRef<SWidget> SPTMenu::MakeLanguagePanel()
{
	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	// Auto: follows the game's language (English when the toolkit does not have it)
	List->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
	[
		// the flag in front shows which language the game runs in
		MakeLanguageRow(TEXT("auto"), FString(), LOCTEXT("LanguageAuto", "Auto"))
	];
	for (const PTLoc::FLanguage& L : PTLoc::GetLanguages())
	{
		List->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[MakeLanguageRow(L.Code, L.FlagIcon, L.NativeName)];
	}

	return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(WindowOutline)).Padding(1.f)
	[
		SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(ContentBg)).Padding(FMargin(14.f, 10.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
				[
					SNew(STextBlock).Text(LOCTEXT("LanguageTitle", "Language")).Font(Font(10, true)).ColorAndOpacity(FSlateColor(TextTitle))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					MakeInfoButton(LOCTEXT("LanguageTitleInfo", "Language"), LOCTEXT("LanguageInfo", "Auto: the toolkit uses the language the game runs in (English if the toolkit does not have it).\nFlag: the toolkit always uses this language, whatever the game uses."))
				]
				+ SHorizontalBox::Slot().FillWidth(1.f)
				[
					SNew(SSpacer)
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SButton)
					.ButtonStyle(&FlatButton())
					.ToolTipText(LOCTEXT("LanguageClose", "Close"))
					.OnClicked_Lambda([this]() { bLanguagePanelOpen = false; CloseInfoPopup(); return FReply::Handled(); })
					[
						SNew(STextBlock).Text(FText::FromString(TEXT("X"))).Font(Font(11, true)).ColorAndOpacity(FSlateColor(Hex(150, 150, 150)))
					]
				]
			]
			+ SVerticalBox::Slot().FillHeight(1.f)
			[
				SNew(SScrollBox)
				+ SScrollBox::Slot()
				[
					List
				]
			]
		]
	];
}

TSharedRef<SWidget> SPTMenu::MakeResourceFilterPanel()
{
	SAssignNew(ResourceFilterList, SVerticalBox);

	return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(WindowOutline)).Padding(1.f)
	[
		SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(ContentBg)).Padding(FMargin(14.f, 10.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
				[
					SNew(STextBlock).Text(LOCTEXT("ResFilterTitle", "Resources on map")).Font(Font(10, true)).ColorAndOpacity(FSlateColor(TextTitle))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					MakeInfoButton(LOCTEXT("ResFilterTitleInfo", "Resources on map"), LOCTEXT("ResFilterInfo", "Shown: only checked resources and purities are put on the map while \"Show all resources on map\" is on.\nRight: used / all nodes.\nBelow the name: mined now / world maximum per minute (best extractor at 250 % on every node)."))
				]
				+ SHorizontalBox::Slot().FillWidth(1.f)
				[
					SNew(SSpacer)
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SButton)
					.ButtonStyle(&FlatButton())
					.ToolTipText(LOCTEXT("ResFilterClose", "Close"))
					.OnClicked_Lambda([this]() { bResourceFilterOpen = false; CloseInfoPopup(); return FReply::Handled(); })
					[
						SNew(STextBlock).Text(FText::FromString(TEXT("X"))).Font(Font(11, true)).ColorAndOpacity(FSlateColor(Hex(150, 150, 150)))
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 4.f, 0.f)
				[
					SNew(SBox).HeightOverride(28.f)[MakeButton(LOCTEXT("ResAll", "All"), [this]() { if (APTSubsystem* S = Sub()) S->SetAllResourceTypesShown(true); })]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(4.f, 0.f, 0.f, 0.f)
				[
					SNew(SBox).HeightOverride(28.f)[MakeButton(LOCTEXT("ResNoneBtn", "None"), [this]() { if (APTSubsystem* S = Sub()) S->SetAllResourceTypesShown(false); })]
				]
			]
			// purity
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 3.f, 0.f)[MakePurityButton(0, LOCTEXT("PurImpure", "Impure"), FLinearColor(0.85f, 0.25f, 0.2f))]
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(3.f, 0.f, 3.f, 0.f)[MakePurityButton(1, LOCTEXT("PurNormal", "Normal"), FLinearColor(0.95f, 0.65f, 0.15f))]
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(3.f, 0.f, 0.f, 0.f)[MakePurityButton(2, LOCTEXT("PurPure", "Pure"), FLinearColor(0.3f, 0.85f, 0.35f))]
			]
			+ SVerticalBox::Slot().FillHeight(1.f)
			[
				SAssignNew(ResourceScroll, SScrollBox)
				.ScrollBarVisibility(EVisibility::Collapsed)
				.ConsumeMouseWheel(EConsumeMouseWheel::Never) // everything fits: no scrolling needed
				+ SScrollBox::Slot()
				[
					ResourceFilterList.ToSharedRef()
				]
			]
		]
	];
}

TSharedRef<SWidget> SPTMenu::MakeWorldPage()
{
	// quick time buttons
	struct FTimePreset { const TCHAR* Icon; const TCHAR* Name; float Hours; };
	static const FTimePreset TimePresets[] =
	{
		{ TEXT("t_sunrise"), TEXT("Sunrise (6:00)"), 6.f },
		{ TEXT("w_clear"),   TEXT("Noon (12:00)"),   12.f },
		{ TEXT("t_sunset"),  TEXT("Sunset (18:00)"), 18.f },
		{ TEXT("t_moon"),    TEXT("Midnight (0:00)"), 0.f },
	};
	TSharedRef<SHorizontalBox> TimeButtons = SNew(SHorizontalBox);
	for (const FTimePreset& P : TimePresets)
	{
		const float Hours = P.Hours;
		TimeButtons->AddSlot().FillWidth(1.f).HAlign(HAlign_Center) // spread evenly over the card
		[
			SNew(SButton)
			.ButtonStyle(&FlatButton())
			.ContentPadding(0.f)
			.ToolTipText(FText::FromString(P.Name))
			.OnClicked_Lambda([this, Hours]() { if (APTSubsystem* S = Sub()) S->SetTimeOfDayHours(Hours); return FReply::Handled(); })
			[
				SNew(SBorder)
				.BorderImage(White())
				.Padding(1.f)
				.BorderBackgroundColor_Lambda([this, Hours]()
				{
					// highlight the preset the clock is at (within 30 minutes)
					const APTSubsystem* S = Sub();
					const float Now = S ? S->GetTimeOfDayHours() : -10.f;
					const float Distance = FMath::Abs(FMath::Fmod(Now - Hours + 36.f, 24.f) - 12.f); // hours, across midnight
					return FSlateColor(Distance < 0.5f ? GetAccent() : ControlOutline);
				})
				[
					SNew(SBorder)
					.BorderImage(White())
					.BorderBackgroundColor(FSlateColor(ControlBg))
					.Padding(5.f)
					[
						SNew(SImage).Image(Icon(P.Icon)).DesiredSizeOverride(FVector2D(28.f, 28.f)).ColorAndOpacity(FSlateColor(FLinearColor(0.85f, 0.85f, 0.85f)))
					]
				]
			]
		];
	}

	TSharedRef<SWidget> Time = MakeGroup(LOCTEXT("GrpTime", "Time"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeSlider(LOCTEXT("TimeOfDay", "Time of day"), 0.f, 23.99f,
				[this]() { const APTSubsystem* S = Sub(); return S ? S->GetTimeOfDayHours() : 12.f; },
				[this](float V) { if (APTSubsystem* S = Sub()) S->SetTimeOfDayHours(V); },
				[](float V)
				{
					const int32 TotalMinutes = FMath::FloorToInt(V * 60.f);
					return FText::FromString(FString::Printf(TEXT("%02d:%02d"), TotalMinutes / 60, TotalMinutes % 60));
				})
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(21.f, 6.f, 0.f, 4.f)[TimeButtons]
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("PauseTime", "Pause time of day"), PT_SUB_CALL(S->IsTimeOfDayPaused(), false), PT_SUB_SET(SetTimeOfDayPaused), LOCTEXT("TipSetTimeOfDayPaused", "The sun stops moving"))]);

	TSharedRef<SWidget> Game = MakeGroup(LOCTEXT("GrpGame", "Game"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("PauseGame", "Pause game"), PT_SUB_CALL(S->IsGamePausedPT(), false), PT_SUB_SET(SetGamePausedPT), LOCTEXT("TipSetGamePausedPT", "Everything stops, you can still move"))]
		+ SVerticalBox::Slot().AutoHeight().Padding(21.f, 12.f, 0.f, 2.f)
		[
			SNew(STextBlock).Text(LOCTEXT("GrpGameSpeed", "Game speed")).Font(Font(10)).ColorAndOpacity(FSlateColor(TextNormal))
		]
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("GameSpeedOn", "Speed up the game"), PT_SUB_CALL(S->IsGameSpeedActive(), false), PT_SUB_SET(SetGameSpeedActive), LOCTEXT("TipSetGameSpeedActive", "Runs the whole game faster"))]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
		[
			MakeSlider(LOCTEXT("GameSpeedValue", "Speed"), 1.f, 10.f,
				[this]() { const APTSubsystem* S = Sub(); return S ? S->GetGameSpeed() : 2.f; },
				[this](float V) { if (APTSubsystem* S = Sub()) S->SetGameSpeed(V); },
				[](float V) { return FText::FromString(FString::Printf(TEXT("%.1fx"), FMath::RoundToFloat(V * 2.f) / 2.f)); })
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[MakeKeyRow(3, LOCTEXT("GameSpeedKey", "Toggle key"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("GameSpeedHud", "Show game speed on screen"), PT_SUB_CALL(S->GetShowGameSpeedHud(), true), PT_SUB_SET(SetShowGameSpeedHud), LOCTEXT("TipSetShowGameSpeedHud", "Game speed at the left of the screen"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("GameSpeedInfo", "Game speed: factories, day and night and creatures all run faster.\nKey: switches between 1x and this speed.\nStart: every game starts at 1x."))]);

	// "Display" tab (built here, shown by MakeDisplayPage): on screen, map
	TSharedPtr<SBorder> TimeBarPartsBox;
	TSharedPtr<STextBlock> TimeBarPartsText;
	DisplayScreenCard = MakeGroup(LOCTEXT("GrpScreen", "On screen"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("ShowFps", "Show FPS"), PT_SUB_CALL(S->GetShowFps(), false), PT_SUB_SET(SetShowFps), LOCTEXT("TipSetShowFps", "Frames per second at the top right"))]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				MakeToggle(LOCTEXT("ShowTimeBar", "Show time bar"), PT_SUB_CALL(S->GetShowTimeBar(), false), PT_SUB_SET(SetShowTimeBar), LOCTEXT("TipSetShowTimeBar", "Session, in-game and local time at the top"))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(80.f).HeightOverride(28.f)
				[
					SAssignNew(TimeBarPartsBox, SBorder)
					.BorderImage(White())
					.Padding(1.f)
					[
						SNew(SButton)
						.ButtonStyle(&DarkButton())
						.HAlign(HAlign_Center)
						.VAlign(VAlign_Center)
						.ContentPadding(0.f)
						.ToolTipText(LOCTEXT("TipTimeBarValues", "Choose which times the bar shows"))
						.OnClicked_Lambda([this]()
						{
							const bool bOpen = !bTimeBarPanelOpen; CloseSidePanels(); bTimeBarPanelOpen = bOpen; CloseInfoPopup();
							RefreshStateVisuals();
							return FReply::Handled();
						})
						[
							SAssignNew(TimeBarPartsText, STextBlock).Text(LOCTEXT("TimeBarValues", "Values")).Font(Font(10, true))
						]
					]
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeSlider(LOCTEXT("TimeBarBg", "Time bar background"), 0.f, 100.f,
				[this]() { APTSubsystem* S = Sub(); return S ? S->GetSettings().TimeBarBgOpacity * 100.f : 45.f; },
				[this](float V) { if (APTSubsystem* S = Sub()) { S->GetSettings().TimeBarBgOpacity = FMath::RoundToFloat(V) / 100.f; S->SaveSettings(); } },
				[](float V) { return FText::FromString(FString::Printf(TEXT("%d %%"), FMath::RoundToInt(V))); })
		]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("ScreenInfo", "Time bar: session (since the game started), in-game time and the time of your PC, at the top of the screen.\nBackground: how dark the box behind the time bar is (0 % = text only).\nClick SESSION in the time bar (cursor shown, e.g. while this menu is open) to see the playtime of this save."))]);

	TSharedPtr<SBorder> ResFilterBox, ColFilterBox;
	TSharedPtr<STextBlock> ResFilterText, ColFilterText;
	DisplayMapCard = MakeGroup(LOCTEXT("GrpMap", "Map"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[MakeConfirmButton(LOCTEXT("RevealMap", "Reveal the whole map"), LOCTEXT("RevealBtn", "Reveal"),
			[this]() { APTSubsystem* S = Sub(); return S ? S->RevealMap() : FText::GetEmpty(); }, nullptr)]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				MakeToggle(LOCTEXT("ShowResources", "Show all resources on map"), PT_SUB_CALL(S->GetShowResourcesOnMap(), false), PT_SUB_SET(SetShowResourcesOnMap), LOCTEXT("TipSetShowResourcesOnMap", "All resource nodes on the map"))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(80.f).HeightOverride(28.f)
				[
					SAssignNew(ResFilterBox, SBorder)
					.BorderImage(White())
					.Padding(1.f)
					[
						SNew(SButton)
						.ButtonStyle(&DarkButton())
						.HAlign(HAlign_Center)
						.VAlign(VAlign_Center)
						.ContentPadding(0.f)
						.OnClicked_Lambda([this]()
						{
							const bool bOpen = !bResourceFilterOpen; CloseSidePanels(); bResourceFilterOpen = bOpen; CloseInfoPopup();
							if (bResourceFilterOpen) RebuildResourceFilter(); // types of the world right now
							return FReply::Handled();
						})
						[
							SAssignNew(ResFilterText, STextBlock).Text(LOCTEXT("ResFilter", "Filter")).Font(Font(10, true))
						]
					]
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				MakeToggle(LOCTEXT("ShowCollectibles", "Show collectibles on map"), PT_SUB_CALL(S->GetShowCollectibles(), false), PT_SUB_SET(SetShowCollectibles), LOCTEXT("TipSetShowCollectibles", "Somersloops, mercer spheres, hard drives and power slugs on the map"))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(80.f).HeightOverride(28.f)
				[
					SAssignNew(ColFilterBox, SBorder)
					.BorderImage(White())
					.Padding(1.f)
					[
						SNew(SButton)
						.ButtonStyle(&DarkButton())
						.HAlign(HAlign_Center)
						.VAlign(VAlign_Center)
						.ContentPadding(0.f)
						.OnClicked_Lambda([this]()
						{
							const bool bOpen = !bCollectibleFilterOpen; CloseSidePanels(); bCollectibleFilterOpen = bOpen; CloseInfoPopup();
							if (bCollectibleFilterOpen) RebuildCollectibleFilter(); // item icons are loaded by now
							return FReply::Handled();
						})
						[
							SAssignNew(ColFilterText, STextBlock).Text(LOCTEXT("ColFilter", "Filter")).Font(Font(10, true))
						]
					]
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("MapInfo", "Reveal: no more fog of war on the map (click twice).\nFilter: which resources / collectibles are drawn."))]);

	AddAccentOnOff(TimeBarPartsBox, TimeBarPartsText, [this]() { return bTimeBarPanelOpen; });
	AddAccentOnOff(ResFilterBox, ResFilterText, [this]() { return bResourceFilterOpen; });
	AddAccentOnOff(ColFilterBox, ColFilterText, [this]() { return bCollectibleFilterOpen; });

	TSharedRef<SWrapBox> WeatherButtons = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(6.f, 6.f));
	for (int32 i = 0; i < APTSubsystem::GetWeatherCount(); ++i)
	{
		TSharedPtr<SBorder> WeatherBox;
		TSharedPtr<SImage> WeatherImage;
		WeatherButtons->AddSlot()
		[
			SNew(SButton)
			.ButtonStyle(&FlatButton())
			.ContentPadding(0.f)
			.ToolTipText(FText::FromString(APTSubsystem::GetWeatherName(i)))
			.OnClicked_Lambda([this, i]() { if (APTSubsystem* S = Sub()) S->SetForcedWeather(i); RefreshStateVisuals(); return FReply::Handled(); })
			[
				SAssignNew(WeatherBox, SBorder)
				.BorderImage(White())
				.Padding(1.f)
				[
					SNew(SBorder)
					.BorderImage(White())
					.BorderBackgroundColor(FSlateColor(ControlBg))
					.Padding(6.f)
					[
						SAssignNew(WeatherImage, SImage)
						.Image(Icon(APTSubsystem::GetWeatherIcon(i)))
						.DesiredSizeOverride(FVector2D(34.f, 34.f))
					]
				]
			]
		];
		TWeakPtr<SBorder> WeakBox = WeatherBox;
		TWeakPtr<SImage> WeakImage = WeatherImage;
		AddStateVisual([this, i]() { const APTSubsystem* S = Sub(); return S && S->GetForcedWeather() == i; },
			[WeakBox, WeakImage](bool bOn, const FLinearColor& Accent)
			{
				if (TSharedPtr<SBorder> B = WeakBox.Pin()) B->SetBorderBackgroundColor(FSlateColor(bOn ? Accent : ControlOutline));
				if (TSharedPtr<SImage> I = WeakImage.Pin()) I->SetColorAndOpacity(FSlateColor(bOn ? Accent : FLinearColor(0.85f, 0.85f, 0.85f)));
			});
	}

	TSharedRef<SWidget> Weather = MakeGroup(LOCTEXT("GrpWeather", "Weather"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[MakeToggle(LOCTEXT("NoFog", "No fog"), PT_SUB_CALL(S->GetNoFog(), false), PT_SUB_SET(SetNoFog), LOCTEXT("TipSetNoFog", "Removes the fog"))]
		+ SVerticalBox::Slot().AutoHeight()[WeatherButtons]
		+ SVerticalBox::Slot().AutoHeight().Padding(4.f, 8.f, 0.f, 0.f)
		[
			TrackAccent(SNew(STextBlock).Font(Font(10, true))
			.Text_Lambda([this]() { const APTSubsystem* S = Sub(); return FText::FromString(S ? APTSubsystem::GetWeatherName(S->GetForcedWeather()) : FString()); }))
		]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("WeatherInfo", "Weather: kept until you pick Game default.\nChange: fades in within a few seconds."))]);

	DisplayStopwatchCard = MakeGroup(LOCTEXT("GrpStopwatch", "Stopwatch"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(21.f, 0.f, 12.f, 0.f)
			[
				SNew(SBox).MinDesiredWidth(110.f)
				[
					SNew(STextBlock).Font(Font(14, true))
					.Text_Lambda([this]() { const APTSubsystem* S = Sub(); return SPTStopwatchBar::FormatTime(S ? S->GetStopwatchSeconds() : 0.0); })
					.ColorAndOpacity_Lambda([this]() { const APTSubsystem* S = Sub(); return FSlateColor(S && S->IsStopwatchRunning() ? GetAccent() : TextTitle); })
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 6.f, 0.f)
			[
				SNew(SBox).HeightOverride(28.f)
				[
					SNew(SButton)
					.ButtonStyle(&DarkButton())
					.HAlign(HAlign_Center)
					.VAlign(VAlign_Center)
					.OnClicked_Lambda([this]() { if (APTSubsystem* S = Sub()) S->ToggleStopwatch(); return FReply::Handled(); })
					[
						SNew(STextBlock).Font(Font(10, true)).ColorAndOpacity(FSlateColor(TextNormal))
						.Text_Lambda([this]() { const APTSubsystem* S = Sub(); return S && S->IsStopwatchRunning() ? LOCTEXT("SwStop", "Stop") : LOCTEXT("SwStart", "Start"); })
					]
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SNew(SBox).HeightOverride(28.f)
				[
					MakeButton(LOCTEXT("SwReset", "Reset"), [this]() { if (APTSubsystem* S = Sub()) S->ResetStopwatch(); })
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[MakeKeyRow(4, LOCTEXT("SwKey", "Start / stop key"))]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
		[
			MakeSlider(LOCTEXT("SwShow", "Show after stop"), 1.f, 61.f,
				[this]() { APTSubsystem* S = Sub(); return S ? S->GetSettings().StopwatchShowSeconds : 5.f; },
				[this](float V) { if (APTSubsystem* S = Sub()) { S->GetSettings().StopwatchShowSeconds = FMath::RoundToFloat(V); S->SaveSettings(); } },
				[](float V) { const int32 Sec = FMath::RoundToInt(V); return Sec >= 61 ? LOCTEXT("SwAlways", "Always") : FText::FromString(FString::Printf(TEXT("%d s"), Sec)); })
		]
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("SwLock", "Lock position"),
			[this]() { APTSubsystem* S = Sub(); return S && S->GetSettings().bStopwatchLocked; },
			[this](bool b) { if (APTSubsystem* S = Sub()) { S->GetSettings().bStopwatchLocked = b; S->SaveSettings(); } })]);

	return MakeTwoColumns(
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)[Time]
		+ SVerticalBox::Slot().AutoHeight()[Weather],
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Game]);
}

TSharedRef<SWidget> SPTMenu::MakeDisplayPage()
{
	// the cards are made with the World page (MakeWorldPage runs first)
	return MakeTwoColumns(
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)[DisplayScreenCard.ToSharedRef()]
		+ SVerticalBox::Slot().AutoHeight()[DisplayStopwatchCard.ToSharedRef()],
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[DisplayMapCard.ToSharedRef()]);
}

TSharedRef<SWidget> SPTMenu::MakeChatPage()
{
	auto MakeSettingToggle = [this](const FText& Label, bool FPTSettings::* Member)
	{
		return MakeToggle(Label,
			[this, Member]() { APTSubsystem* S = Sub(); return S && S->GetSettings().*Member; },
			[this, Member](bool b) { if (APTSubsystem* S = Sub()) { S->GetSettings().*Member = b; S->SaveSettings(); } });
	};
	auto MakeFloatSlider = [this](const FText& Label, float Min, float Max, float FPTSettings::* Member, TFunction<FText(float)> Format, float Step)
	{
		return MakeSlider(Label, Min, Max,
			[this, Member]() { APTSubsystem* S = Sub(); return S ? S->GetSettings().*Member : 0.f; },
			[this, Member, Step](float V) { if (APTSubsystem* S = Sub()) { S->GetSettings().*Member = FMath::RoundToFloat(V / Step) * Step; S->SaveSettings(); } },
			Format);
	};

	// position presets, two rows of three
	struct FPos { FText Label; int32 Mode; };
	const FPos Positions[] = {
		{ LOCTEXT("ChatPosOriginal", "Original"), 5 }, { LOCTEXT("ChatPosBottomLeft", "Bottom left"), 0 }, { LOCTEXT("ChatPosMiddleLeft", "Middle left"), 1 },
		{ LOCTEXT("ChatPosFree", "Free"), 4 }, { LOCTEXT("ChatPosBottomRight", "Bottom right"), 2 }, { LOCTEXT("ChatPosMiddleRight", "Middle right"), 3 } };
	TSharedRef<SVerticalBox> PosGrid = SNew(SVerticalBox);
	TSharedPtr<SHorizontalBox> PosRow;
	for (int32 i = 0; i < UE_ARRAY_COUNT(Positions); ++i)
	{
		if (i % 3 == 0)
		{
			PosRow = SNew(SHorizontalBox);
			PosGrid->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)[PosRow.ToSharedRef()];
		}
		const int32 Mode = Positions[i].Mode;
		TSharedPtr<SBorder> PosBox;
		TSharedPtr<STextBlock> PosText;
		PosRow->AddSlot().FillWidth(1.f).Padding(2.f, 0.f)
		[
			SNew(SBox).HeightOverride(28.f)
			[
				SAssignNew(PosBox, SBorder)
				.BorderImage(White())
				.Padding(1.f)
				[
					SNew(SButton)
					.ButtonStyle(&DarkButton())
					.HAlign(HAlign_Center)
					.VAlign(VAlign_Center)
					.ContentPadding(FMargin(4.f, 0.f))
					.OnClicked_Lambda([this, Mode]()
					{
						if (APTSubsystem* S = Sub())
						{
							S->GetSettings().ChatPosMode = Mode;
							S->SaveSettings();
						}
						RefreshStateVisuals();
						return FReply::Handled();
					})
					[
						FitText(SAssignNew(PosText, STextBlock).Text(Positions[i].Label).Font(Font(10, true)))
					]
				]
			]
		];
		AddAccentOnOff(PosBox, PosText, [this, Mode]() { APTSubsystem* S = Sub(); return S && S->GetSettings().ChatPosMode == Mode; });
	}

	// live preview of the closed chat while the menu is open
	TSharedPtr<SBorder> PreviewBox;
	TSharedPtr<STextBlock> PreviewText;
	TSharedRef<SWidget> PreviewButton =
		SNew(SBox).HeightOverride(28.f)
		[
			SAssignNew(PreviewBox, SBorder)
			.BorderImage(White())
			.Padding(1.f)
			[
				SNew(SButton)
				.ButtonStyle(&DarkButton())
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				.ContentPadding(FMargin(4.f, 0.f))
				.IsEnabled_Lambda([this]() { APTSubsystem* S = Sub(); return S && S->GetOwnChat(); })
				.OnClicked_Lambda([this]()
				{
					if (APTSubsystem* S = Sub()) S->SetChatPreview(!S->IsChatPreview());
					RefreshStateVisuals();
					return FReply::Handled();
				})
				[
					SAssignNew(PreviewText, STextBlock).Font(Font(10, true))
				]
			]
		];
	{
		TWeakPtr<SBorder> WeakBox = PreviewBox;
		TWeakPtr<STextBlock> WeakText = PreviewText;
		AddStateVisual([this]() { APTSubsystem* S = Sub(); return S && S->IsChatPreview(); },
			[WeakBox, WeakText](bool bOn, const FLinearColor& Accent)
			{
				if (TSharedPtr<SBorder> B = WeakBox.Pin()) B->SetBorderBackgroundColor(FSlateColor(bOn ? Accent : ControlOutline));
				if (TSharedPtr<STextBlock> T = WeakText.Pin())
				{
					T->SetText(bOn ? LOCTEXT("ChatPreviewOff", "Hide chat preview") : LOCTEXT("ChatPreviewOn", "Show chat preview"));
					T->SetColorAndOpacity(FSlateColor(bOn ? Accent : TextNormal));
				}
			});
	}

	TSharedRef<SWidget> ChatWindowCard = MakeGroup(LOCTEXT("GrpChatWindow", "Chat window"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(17.f, 0.f, 2.f, 8.f)[PreviewButton]
		+ SVerticalBox::Slot().AutoHeight().Padding(21.f, 0.f, 0.f, 4.f)
		[
			SNew(STextBlock).Text(LOCTEXT("ChatPos", "Position")).Font(Font(10)).ColorAndOpacity(FSlateColor(TextNormal))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(15.f, 0.f, 0.f, 0.f)[PosGrid]
		+ SVerticalBox::Slot().AutoHeight()[MakeSettingToggle(LOCTEXT("ChatLock", "Lock position"), &FPTSettings::bChatLocked)]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("ChatFreeInfo", "Free: drag the chat preview, or the open chat by its title."))]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)
		[
			MakeFloatSlider(LOCTEXT("ChatWidth", "Width"), 300.f, 1200.f, &FPTSettings::ChatWidth,
				[](float V) { return FText::FromString(FString::Printf(TEXT("%d px"), FMath::RoundToInt(V / 10.f) * 10)); }, 10.f)
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeFloatSlider(LOCTEXT("ChatHeight", "Height"), 100.f, 700.f, &FPTSettings::ChatHeight,
				[](float V) { return FText::FromString(FString::Printf(TEXT("%d px"), FMath::RoundToInt(V / 10.f) * 10)); }, 10.f)
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeSlider(LOCTEXT("ChatFont", "Font size"), 8.f, 18.f,
				[this]() { APTSubsystem* S = Sub(); return S ? (float)S->GetSettings().ChatFontSize : 11.f; },
				[this](float V) { if (APTSubsystem* S = Sub()) { S->GetSettings().ChatFontSize = FMath::RoundToInt(V); S->SaveSettings(); } },
				[](float V) { return FText::AsNumber(FMath::RoundToInt(V)); })
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeFloatSlider(LOCTEXT("ChatBg", "Background (closed chat)"), 0.f, 0.95f, &FPTSettings::ChatBgOpacity,
				[](float V) { const int32 P = FMath::RoundToInt(V * 20.f) * 5; return P == 0 ? LOCTEXT("ChatBgNone", "Text only") : FText::FromString(FString::Printf(TEXT("%d %%"), P)); }, 0.05f)
		]);

	TSharedRef<SWidget> Behaviour = MakeGroup(LOCTEXT("GrpChat", "Chat"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("OwnChat", "Toolkit chat window"), PT_SUB_CALL(S->GetOwnChat(), false), PT_SUB_SET(SetOwnChat), LOCTEXT("TipSetOwnChat", "Use the toolkit chat instead of the game chat"))]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeFloatSlider(LOCTEXT("ChatFade", "New messages visible for"), 3.f, 61.f, &FPTSettings::ChatFadeSeconds,
				[](float V) { const int32 Sec = FMath::RoundToInt(V); return Sec >= 61 ? LOCTEXT("ChatAlways", "Always") : FText::FromString(FString::Printf(TEXT("%d s"), Sec)); }, 1.f)
		]
		+ SVerticalBox::Slot().AutoHeight()[MakeSettingToggle(LOCTEXT("ChatTime", "Show time stamps"), &FPTSettings::bChatTimestamps)]
		+ SVerticalBox::Slot().AutoHeight()[MakeSettingToggle(LOCTEXT("ChatHideSys", "Hide system messages"), &FPTSettings::bChatHideSystem)]
		+ SVerticalBox::Slot().AutoHeight()[MakeSettingToggle(LOCTEXT("ChatSaveLog", "Keep chat after restart (last 100 lines)"), &FPTSettings::bChatSaveLog)]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("OwnChatInfo", "Chat key: opens the chat.\nEnter: sends.\nEsc: closes.\nPage Up / Down: scrolls.\nArrow Up / Down: brings back your last 10 inputs."))]);

	TSharedRef<SWidget> Commands = MakeGroup(LOCTEXT("GrpCommands", "Commands"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[MakeNote(LOCTEXT("CmdFly", "!fly  -  toggle fly,   !fly on / off"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeNote(LOCTEXT("CmdFlySpeed", "!fly s | m | f | vf  -  fly speed,   !flyspeeds  -  list"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeNote(LOCTEXT("CmdMenu", "!menu  -  opens this menu"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeNote(LOCTEXT("CmdTp", "!tp <name>  -  teleport,   !tp  -  list,   !tp back"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeNote(LOCTEXT("CmdSpeed", "!speed <1-10>  -  game speed,   !speed off"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeNote(LOCTEXT("CmdTime", "!day,  !night,  !time <hh> or <hh:mm>"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeNote(LOCTEXT("CmdSml", "/help  -  commands of SML and other mods"))]);

	return MakeTwoColumns(
		SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight()[ChatWindowCard],
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)[Behaviour]
		+ SVerticalBox::Slot().AutoHeight()[Commands]);
}

TSharedRef<SWidget> SPTMenu::MakeColorSwatch(const FLinearColor& Color, TFunction<void()> OnClick, const FText& Tooltip,
	TSharedPtr<SBorder>* OutOutline, TSharedPtr<SBorder>* OutFill)
{
	TSharedPtr<SBorder> Outline;
	TSharedPtr<SBorder> Fill;
	TSharedRef<SWidget> Result = SNew(SButton)
		.ButtonStyle(&FlatButton())
		.ToolTipText(Tooltip)
		.OnClicked_Lambda([OnClick]() { OnClick(); return FReply::Handled(); })
		[
			SAssignNew(Outline, SBorder)
			.BorderImage(White())
			.BorderBackgroundColor(FSlateColor(ControlOutline))
			.Padding(2.f)
			[
				SAssignNew(Fill, SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(Color)).Padding(0.f)
				[
					SNew(SBox).WidthOverride(22.f).HeightOverride(14.f)
				]
			]
		];
	if (OutOutline) *OutOutline = Outline;
	if (OutFill) *OutFill = Fill;
	return Result;
}

TSharedRef<SWidget> SPTMenu::MakeCustomSwatch(int32 Index)
{
	auto SavedColor = [this, Index](FLinearColor& Out)
	{
		const APTSubsystem* S = Sub();
		if (!S) return false;
		const TArray<FLinearColor>& Saved = const_cast<APTSubsystem*>(S)->GetSettings().CustomColors;
		if (!Saved.IsValidIndex(Index)) return false;
		Out = Saved[Index];
		return true;
	};
	TSharedPtr<SBorder> Outline;
	TSharedPtr<SBorder> Fill;
	TSharedRef<SWidget> Swatch = MakeColorSwatch(FLinearColor::Black, [this, SavedColor]()
	{
		FLinearColor C;
		if (!SavedColor(C)) return;
		if (APTSubsystem* S = Sub()) { S->GetSettings().Accent = C; S->SaveSettings(); }
		RefreshStateVisuals();
	}, LOCTEXT("ColorSavedTip", "Saved color: click to use it"), &Outline, &Fill);
	Swatch->SetVisibility(EVisibility::Collapsed); // shown by SyncCustomSwatches when this saved color exists

	FCustomSwatch& Entry = CustomSwatches.AddDefaulted_GetRef();
	Entry.Index = Index;
	Entry.Root = Swatch;
	Entry.Fill = Fill;
	// white outline while it is the menu color
	TWeakPtr<SBorder> WeakOutline = Outline;
	AddStateVisual([this, SavedColor]() { FLinearColor C; return SavedColor(C) && GetAccent().Equals(C, 0.01f); }, [WeakOutline](bool bOn, const FLinearColor&)
	{
		if (TSharedPtr<SBorder> B = WeakOutline.Pin()) B->SetBorderBackgroundColor(FSlateColor(bOn ? FLinearColor::White : ControlOutline));
	});
	return Swatch;
}

void SPTMenu::SyncCustomSwatches()
{
	const APTSubsystem* S = Sub();
	const int32 Count = S ? const_cast<APTSubsystem*>(S)->GetSettings().CustomColors.Num() : 0;
	for (const FCustomSwatch& Entry : CustomSwatches)
	{
		TSharedPtr<SWidget> Root = Entry.Root.Pin();
		if (!Root.IsValid()) continue;
		const bool bUsed = S && Entry.Index < Count;
		Root->SetVisibility(bUsed ? EVisibility::Visible : EVisibility::Collapsed);
		if (bUsed)
		{
			if (TSharedPtr<SBorder> Fill = Entry.Fill.Pin()) Fill->SetBorderBackgroundColor(FSlateColor(const_cast<APTSubsystem*>(S)->GetSettings().CustomColors[Entry.Index]));
		}
	}
	if (CustomSwatchRow.IsValid()) CustomSwatchRow->SetVisibility(Count > 0 ? EVisibility::Visible : EVisibility::Collapsed);
	if (PickerSavedEmpty.IsValid()) PickerSavedEmpty->SetVisibility(Count > 0 ? EVisibility::Collapsed : EVisibility::Visible);
}

void SPTMenu::ApplyPickerColor(bool bSave)
{
	if (!PickerHsv.IsValid()) return;
	if (APTSubsystem* S = Sub())
	{
		S->GetSettings().Accent = PTColor::FromHsv(*PickerHsv);
		if (bSave) S->SaveSettings();
	}
	SyncPickerWidgets();
	// the rest of the menu follows in OnSlatePreTick (once per frame, not per mouse move)
	bAccentRefreshPending = true;
}

void SPTMenu::SyncPickerWidgets()
{
	if (!PickerHsv.IsValid()) return;
	const FVector3f Hsv = *PickerHsv;
	const FLinearColor Color = PTColor::FromHsv(Hsv);
	for (const TSharedPtr<SPTColorBar>& Bar : PickerBars)
	{
		if (Bar.IsValid()) Bar->Redraw();
	}
	const int32 Numbers[3] = { FMath::RoundToInt(Hsv.X * 360.f) % 360, FMath::RoundToInt(Hsv.Y * 100.f), FMath::RoundToInt(Hsv.Z * 100.f) };
	for (int32 i = 0; i < 3; ++i)
	{
		if (PickerNumbers[i].IsValid()) PickerNumbers[i]->SetText(FText::AsNumber(Numbers[i]));
	}
	if (PickerPreview.IsValid()) PickerPreview->SetBorderBackgroundColor(FSlateColor(Color));
	// the code field is not changed while the player types into it
	if (PickerHexBox.IsValid() && !PickerHexBox->HasKeyboardFocus()) PickerHexBox->SetText(FText::AsCultureInvariant(PTColor::ToHex(Color)));
	if (PickerHexError.IsValid()) PickerHexError->SetVisibility(EVisibility::Collapsed);
}

void SPTMenu::SaveCurrentColor()
{
	if (APTSubsystem* S = Sub())
	{
		FPTSettings& Settings = S->GetSettings();
		const FString Code = PTColor::ToHex(Settings.Accent);
		const bool bAlready = Settings.CustomColors.ContainsByPredicate([&Code](const FLinearColor& C) { return PTColor::ToHex(C) == Code; });
		if (bAlready || Settings.CustomColors.Num() >= FPTSettings::MaxCustomColors) return;
		FLinearColor Clean;
		PTColor::ParseHex(Code, Clean); // stored exactly as its code
		Settings.CustomColors.Add(Clean);
		S->SaveSettings();
	}
	SyncCustomSwatches();
	RefreshStateVisuals();
}

void SPTMenu::RemoveCurrentColor()
{
	if (APTSubsystem* S = Sub())
	{
		FPTSettings& Settings = S->GetSettings();
		const FString Code = PTColor::ToHex(Settings.Accent);
		if (Settings.CustomColors.RemoveAll([&Code](const FLinearColor& C) { return PTColor::ToHex(C) == Code; }) == 0) return;
		S->SaveSettings(); // the menu keeps the color, it is only no longer in the saved list
	}
	SyncCustomSwatches();
	RefreshStateVisuals();
}

TSharedRef<SWidget> SPTMenu::MakeColorPanel()
{
	PickerHsv = MakeShared<FVector3f>(PTColor::ToHsv(GetAccent()));
	PickerBars.Reset();

	// one row per bar, same look as the rows of the other side panels: name left, value right, bar below
	auto MakeBarRow = [this](SPTColorBar::EKind Kind, int32 Axis, const FText& Name, const FText& Range)
	{
		TSharedPtr<SPTColorBar> Bar;
		TSharedRef<SWidget> Row = SNew(SBorder)
			.BorderImage(White())
			.BorderBackgroundColor(FSlateColor(ControlBg))
			.Padding(FMargin(8.f, 5.f, 8.f, 7.f))
			.ToolTipText(Range)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						FitText(SNew(STextBlock).Text(Name).Font(Font(10)).ColorAndOpacity(FSlateColor(TextNormal)), HAlign_Left)
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SAssignNew(PickerNumbers[Axis], STextBlock).Font(Font(10, true)).ColorAndOpacity(FSlateColor(TextTitle))
					]
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBox).HeightOverride(16.f)
					[
						SAssignNew(Bar, SPTColorBar)
						.Kind(Kind)
						.Hsv(PickerHsv)
						.OnValue([this, Axis](float Value, bool bFinished)
						{
							if (!PickerHsv.IsValid()) return;
							(*PickerHsv)[Axis] = Value;
							ApplyPickerColor(bFinished);
						})
					]
				]
			];
		PickerBars.Add(Bar);
		return Row;
	};

	TSharedRef<SWrapBox> Saved = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(6.f, 6.f));
	for (int32 i = 0; i < FPTSettings::MaxCustomColors; ++i) Saved->AddSlot()[MakeCustomSwatch(i)];

	auto CanSave = [this]()
	{
		const APTSubsystem* S = Sub();
		if (!S) return false;
		const FPTSettings& Settings = const_cast<APTSubsystem*>(S)->GetSettings();
		const FString Code = PTColor::ToHex(Settings.Accent);
		return Settings.CustomColors.Num() < FPTSettings::MaxCustomColors
			&& !Settings.CustomColors.ContainsByPredicate([&Code](const FLinearColor& C) { return PTColor::ToHex(C) == Code; });
	};
	auto IsSaved = [this]()
	{
		const APTSubsystem* S = Sub();
		if (!S) return false;
		const FPTSettings& Settings = const_cast<APTSubsystem*>(S)->GetSettings();
		const FString Code = PTColor::ToHex(Settings.Accent);
		return Settings.CustomColors.ContainsByPredicate([&Code](const FLinearColor& C) { return PTColor::ToHex(C) == Code; });
	};
	TSharedRef<SWidget> SaveButton = MakeButton(LOCTEXT("ColorSave", "Save color"), [this]() { SaveCurrentColor(); });
	TSharedRef<SWidget> RemoveButton = MakeButton(LOCTEXT("ColorRemove", "Remove"), [this]() { RemoveCurrentColor(); });
	SaveButton->SetToolTipText(LOCTEXT("ColorSaveTip", "Keep this color under Saved colors (up to 12)"));
	RemoveButton->SetToolTipText(LOCTEXT("ColorRemoveTip", "Take the chosen color out of Saved colors"));

	TSharedRef<SWidget> Panel = SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(WindowOutline)).Padding(1.f)
	[
		SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(ContentBg)).Padding(FMargin(14.f, 10.f))
		[
			SNew(SVerticalBox)
			// title
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
				[
					SNew(STextBlock).Text(LOCTEXT("MenuColor", "Menu color")).Font(Font(10, true)).ColorAndOpacity(FSlateColor(TextTitle))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					MakeInfoButton(LOCTEXT("MenuColor", "Menu color"), LOCTEXT("ColorPanelInfo", "Drag the bars or click on them: hue, saturation and brightness, like the game's color picker. The menu shows the color right away.\nColor code: paste a code like #FF8800 and press Enter.\nSave color keeps the color under Saved colors (up to 12, also shown in the Menu card). Remove takes the chosen saved color out again."))
				]
				+ SHorizontalBox::Slot().FillWidth(1.f)
				[
					SNew(SSpacer)
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SButton)
					.ButtonStyle(&FlatButton())
					.ToolTipText(LOCTEXT("ResFilterClose", "Close"))
					.OnClicked_Lambda([this]() { bColorPanelOpen = false; CloseInfoPopup(); RefreshStateVisuals(); return FReply::Handled(); })
					[
						SNew(STextBlock).Text(FText::FromString(TEXT("X"))).Font(Font(11, true)).ColorAndOpacity(FSlateColor(Hex(150, 150, 150)))
					]
				]
			]
			// the three bars
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 2.f)
			[
				MakeBarRow(SPTColorBar::EKind::Hue, 0, LOCTEXT("ColorHue", "Hue"), LOCTEXT("ColorHueRange", "Hue: 0 - 360"))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 2.f)
			[
				MakeBarRow(SPTColorBar::EKind::Saturation, 1, LOCTEXT("ColorSaturation", "Saturation"), LOCTEXT("ColorSaturationRange", "Saturation: 0 - 100"))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 2.f)
			[
				MakeBarRow(SPTColorBar::EKind::Brightness, 2, LOCTEXT("ColorBrightness", "Brightness"), LOCTEXT("ColorBrightnessRange", "Brightness: 0 - 100"))
			]
			// preview + color code, same row look
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SBorder)
				.BorderImage(White())
				.BorderBackgroundColor(FSlateColor(ControlBg))
				.Padding(FMargin(8.f, 5.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
					[
						SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(ControlOutline)).Padding(1.f)
						[
							SAssignNew(PickerPreview, SBorder).BorderImage(White()).Padding(0.f)
							[
								SNew(SBox).WidthOverride(34.f).HeightOverride(22.f)
							]
						]
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SAssignNew(PickerHexBox, SEditableTextBox)
						.Font(Font(10))
						.BackgroundColor(FSlateColor(ContentBg))
						.ForegroundColor(FSlateColor(TextTitle))
						.HintText(LOCTEXT("ColorHexHint", "#RRGGBB"))
						.ToolTipText(LOCTEXT("ColorHexTip", "Color code: paste or type a code like #FF8800 and press Enter"))
						.SelectAllTextWhenFocused(true)
						.OnTextCommitted_Lambda([this](const FText& Text, ETextCommit::Type Type)
						{
							if (Type == ETextCommit::OnCleared) { SyncPickerWidgets(); return; } // Esc: show the current code again
							FLinearColor Parsed;
							if (PTColor::ParseHex(Text.ToString(), Parsed))
							{
								*PickerHsv = PTColor::ToHsv(Parsed);
								ApplyPickerColor(true);
								if (PickerHexBox.IsValid()) PickerHexBox->SetText(FText::AsCultureInvariant(PTColor::ToHex(Parsed)));
							}
							else if (!Text.IsEmptyOrWhitespace() && PickerHexError.IsValid())
							{
								PickerHexError->SetVisibility(EVisibility::Visible);
							}
							else
							{
								SyncPickerWidgets();
							}
						})
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SAssignNew(PickerHexError, SBox)
				.Visibility(EVisibility::Collapsed)
				[
					SNew(STextBlock).Text(LOCTEXT("ColorHexInvalid", "Not a color code. Example: #FF8800")).Font(Font(9)).ColorAndOpacity(FSlateColor(Hex(255, 110, 90))).AutoWrapText(true)
				]
			]
			// saved colors: sub title like the other panels, swatches in a row box
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 12.f, 0.f, 6.f)
			[
				SNew(STextBlock).Text(LOCTEXT("ColorSavedTitle", "Saved colors")).Font(Font(10, true)).ColorAndOpacity(FSlateColor(TextTitle))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 2.f)
			[
				SNew(SBorder)
				.BorderImage(White())
				.BorderBackgroundColor(FSlateColor(ControlBg))
				.Padding(FMargin(8.f, 7.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						Saved
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SAssignNew(PickerSavedEmpty, SBox)
						[
							SNew(STextBlock).Text(LOCTEXT("ColorSavedEmpty", "No saved colors yet.")).Font(Font(9)).ColorAndOpacity(FSlateColor(TextDim)).AutoWrapText(true)
						]
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 6.f, 0.f)
				[
					SNew(SBox).HeightOverride(28.f)[SaveButton]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f)
				[
					SNew(SBox).HeightOverride(28.f)[RemoveButton]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
			[
				MakeNote(LOCTEXT("ColorNote", "Up to 12 saved colors. They are also shown in the Menu card."))
			]
		]
	];

	// Save / Remove only when they can do something (follows the menu color and the saved list, no binding)
	TWeakPtr<SWidget> WeakSave = SaveButton;
	TWeakPtr<SWidget> WeakRemove = RemoveButton;
	AddStateVisual(CanSave, [WeakSave](bool bOn, const FLinearColor&) { if (TSharedPtr<SWidget> W = WeakSave.Pin()) W->SetEnabled(bOn); });
	AddStateVisual(IsSaved, [WeakRemove](bool bOn, const FLinearColor&) { if (TSharedPtr<SWidget> W = WeakRemove.Pin()) W->SetEnabled(bOn); });
	// menu color changed elsewhere (color square, saved color): the picker follows; its own changes are left alone
	AddStateVisual([]() { return false; }, [this](bool, const FLinearColor& Accent)
	{
		if (!PickerHsv.IsValid()) return;
		if (PTColor::ToHex(PTColor::FromHsv(*PickerHsv)) != PTColor::ToHex(Accent)) *PickerHsv = PTColor::ToHsv(Accent);
		SyncPickerWidgets();
	});
	return Panel;
}

TSharedRef<SWidget> SPTMenu::MakeSettingsPage()
{
	TSharedRef<SWrapBox> Swatches = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(6.f, 6.f));
	const FLinearColor Colors[] = { Hex(0, 210, 225), Hex(149, 184, 6), Hex(255, 140, 26), Hex(230, 60, 70), Hex(166, 77, 255), Hex(240, 240, 240) };
	for (const FLinearColor& C : Colors)
	{
		TSharedPtr<SBorder> SwatchBox;
		Swatches->AddSlot()
		[
			MakeColorSwatch(C, [this, C]()
			{
				if (APTSubsystem* S = Sub()) { S->GetSettings().Accent = C; S->SaveSettings(); }
				RefreshStateVisuals();
			}, FText::GetEmpty(), &SwatchBox)
		];
		TWeakPtr<SBorder> WeakSwatch = SwatchBox;
		AddStateVisual([this, C]() { return GetAccent().Equals(C, 0.01f); }, [WeakSwatch](bool bOn, const FLinearColor&)
		{
			if (TSharedPtr<SBorder> B = WeakSwatch.Pin()) B->SetBorderBackgroundColor(FSlateColor(bOn ? FLinearColor::White : ControlOutline));
		});
	}
	// "+": opens the color picker panel (outline in the menu color while it is open)
	{
		TSharedPtr<SBorder> PlusOutline;
		TSharedPtr<STextBlock> PlusText;
		Swatches->AddSlot()
		[
			SNew(SButton)
			.ButtonStyle(&FlatButton())
			.ToolTipText(LOCTEXT("ColorCustomTip", "Own color: color picker, color code and saved colors"))
			.OnClicked_Lambda([this]()
			{
				const bool bOpen = !bColorPanelOpen;
				CloseSidePanels();
				bColorPanelOpen = bOpen;
				CloseInfoPopup();
				RefreshStateVisuals();
				return FReply::Handled();
			})
			[
				SAssignNew(PlusOutline, SBorder)
				.BorderImage(White())
				.Padding(1.f)
				[
					SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(ControlBg)).Padding(0.f).HAlign(HAlign_Center).VAlign(VAlign_Center)
					[
						SNew(SBox).WidthOverride(24.f).HeightOverride(16.f).HAlign(HAlign_Center).VAlign(VAlign_Center)
						[
							SAssignNew(PlusText, STextBlock).Text(FText::AsCultureInvariant(FString(TEXT("+")))).Font(Font(11, true))
						]
					]
				]
			]
		];
		AddAccentOnOff(PlusOutline, PlusText, [this]() { return bColorPanelOpen; });
	}
	// saved colors (pool, hidden while unused)
	TSharedRef<SWrapBox> SavedSwatches = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(6.f, 6.f));
	for (int32 i = 0; i < FPTSettings::MaxCustomColors; ++i) SavedSwatches->AddSlot()[MakeCustomSwatch(i)];
	TSharedRef<SWidget> SavedRow = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f, 0.f, 6.f)
		[
			SNew(STextBlock).Text(LOCTEXT("ColorSavedTitle", "Saved colors")).Font(Font(10)).ColorAndOpacity(FSlateColor(TextNormal))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SavedSwatches
		];
	CustomSwatchRow = SavedRow;

	TSharedRef<SWidget> MenuGroup = MakeGroup(LOCTEXT("GrpMenu", "Menu"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(21.f, 0.f, 0.f, 6.f)
		[
			SNew(STextBlock).Text(LOCTEXT("MenuColor", "Menu color")).Font(Font(10)).ColorAndOpacity(FSlateColor(TextNormal))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(21.f, 0.f, 0.f, 0.f)
		[
			Swatches
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(21.f, 0.f, 0.f, 0.f)
		[
			SavedRow
		]);

	TSharedRef<SWidget> Info = MakeGroup(LOCTEXT("GrpInfo", "Info"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[MakeNote(PT_TitleWithVersion())]
		+ SVerticalBox::Slot().AutoHeight()[MakeNote(FText::Format(LOCTEXT("SettingsFile", "Settings and fly speeds: {0}"), FText::FromString(PT_ShortPath(FPTSettings::GetFilePath()))))]);

	TSharedRef<SWidget> Keys = MakeGroup(LOCTEXT("GrpKeys", "Key bindings"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[MakeKeyRow(0, LOCTEXT("KeyMenu", "Open menu"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeKeyRow(1, LOCTEXT("KeyNodeUpgrade", "Node Upgrade"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeKeyRow(2, LOCTEXT("KeyChat", "Open chat"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeKeyRow(3, LOCTEXT("KeyGameSpeed", "Game speed"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeKeyRow(4, LOCTEXT("KeyStopwatch", "Stopwatch"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeKeyRow(5, LOCTEXT("KeyHeal", "Heal me"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeKeyRow(6, LOCTEXT("KeyFly", "Fly on / off"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("KeysInfo", "Change: click, then press the new key (Esc cancels, Backspace clears the game speed, stopwatch, heal and fly key).\nSame key: if the key is already used, the other action loses it (no key). Keys of Open menu, Node Upgrade and Open chat are never taken away: change those first."))]);

	TSharedRef<SWidget> Perf = MakeGroup(LOCTEXT("GrpPerf", "Performance"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("PerfShow", "Show performance graph"),
			[this]() { const APTSubsystem* S = Sub(); return S && S->GetSettings().bPerfBarOn; },
			[this](bool b) { if (APTSubsystem* S = Sub()) { S->GetSettings().bPerfBarOn = b; if (b) PTPerf::GResetRequested = true; S->SaveSettings(); } },
			LOCTEXT("TipPerfShow", "Frame time graph with spikes and the cost of this toolkit, on screen"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("PerfLock", "Lock position"),
			[this]() { const APTSubsystem* S = Sub(); return S && S->GetSettings().bPerfBarLocked; },
			[this](bool b) { if (APTSubsystem* S = Sub()) { S->GetSettings().bPerfBarLocked = b; S->SaveSettings(); } },
			LOCTEXT("TipPerfLock", "Hide the drag strip"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeLabeledButton(LOCTEXT("PerfStats", "Statistics"), LOCTEXT("PerfReset", "Reset"), []() { PTPerf::GResetRequested = true; })]
		+ SVerticalBox::Slot().AutoHeight()[MakeLabeledButton(LOCTEXT("PerfPos", "Position"), LOCTEXT("PerfPosReset", "Reset"), [this]()
			{
				if (APTSubsystem* S = Sub()) { S->GetSettings().PerfBarPos = FVector2D(40.f, 300.f); S->SaveSettings(); }
			})]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("PerfInfo",
			"Graph: time of every frame, newest on the right, lines at 60 and 30 fps. Red = spike (a frame over 40 ms, at low fps over twice the usual frame), grey = regular spike (same rhythm, e.g. every 2 s from the game itself), orange = below 30 fps, pink = time used by this toolkit.\n"
			"Game / Draw / GPU: time of the game thread, the render thread and the graphics card. The biggest one limits your fps (\"GPU bound\" = lower graphics settings help, \"CPU bound\" = big factories / many creatures).\n"
			"Toolkit: what this mod costs per frame (tick = its logic, ui = its overlays, hooks = its changes inside the game, summed over all threads). Normally well below 1 %.\n"
			"Log: while the graph is on, every spike (with what happened in that frame) and a summary every 10 s go to Saved/Logs/PioneerToolkit_Perf.log.\n"
			"Move: drag it by the colored strip on its left."))]);

	return MakeTwoColumns(
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 14.f)[Keys]
		+ SVerticalBox::Slot().AutoHeight()[MenuGroup],
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 14.f)[Perf]
		+ SVerticalBox::Slot().AutoHeight()[Info]);
}

TSharedRef<SWidget> SPTMenu::MakeRoseSlider(TFunction<float()> Get, TFunction<void(float)> Set, float Min, float Max,
	TFunction<FText()> ValueText, const FText& Tooltip)
{
	// small bar like the other sliders
	auto Frac = [Get, Min, Max]() { return FMath::Clamp((Get() - Min) / (Max - Min), 0.f, 1.f); };
	return SNew(SHorizontalBox)
		.ToolTipText(Tooltip)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(90.f).HeightOverride(9.f)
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
					.Value_Lambda([Get]() { return Get(); })
					.OnValueChanged_Lambda([Set, Min, Max](float V) { Set(FMath::Clamp(V, Min, Max)); })
				]
			]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f, 0.f, 0.f)
		[
			SNew(SBox).WidthOverride(34.f)
			[
				SNew(STextBlock).Visibility(EVisibility::HitTestInvisible).Font(Font(9, true)).ColorAndOpacity(FSlateColor(Hex(150, 150, 150)))
				.Text_Lambda([ValueText]() { return ValueText(); })
			]
		];
}

TSharedRef<SWidget> SPTMenu::MakeRoseBar()
{
	// easter egg reward, a row at the bottom of the window once the rose was found (until the game is closed, not saved):
	// the player decides what stays, nothing is forced on them
	auto Label = [](const FText& T)
	{
		return SNew(STextBlock).Visibility(EVisibility::HitTestInvisible).Font(Font(10)).ColorAndOpacity(FSlateColor(TextNormal)).Text(T);
	};
	return SNew(SVerticalBox)
		.Visibility_Lambda([]() { return GRoseFound ? EVisibility::Visible : EVisibility::Collapsed; })
		+ SVerticalBox::Slot().AutoHeight().Padding(24.f, 0.f)
		[
			SNew(SBorder).BorderImage(White()).Padding(0.f).BorderBackgroundColor_Lambda([]() { return CardColor(GroupOutline); })
			[
				SNew(SBox).HeightOverride(1.f)
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(24.f, 3.f, 24.f, 5.f)
		[
			SNew(SHorizontalBox)
			// how see-through the cards are
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
			[
				Label(LOCTEXT("RoseBarMenuAlpha", "Menu transparency"))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				MakeRoseSlider([]() { return GCardSeeThrough; }, [](float V) { GCardSeeThrough = V; }, 0.f, CardMaxSeeThrough,
					[]() { return FText::FromString(FString::Printf(TEXT("%d %%"), FMath::RoundToInt(GCardSeeThrough * 100.f))); },
					LOCTEXT("CardSeeThroughTip", "How see-through the cards are"))
			]
			// Iris on/off and her size
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(22.f, 0.f, 0.f, 0.f)
			[
				SNew(SBox).WidthOverride(80.f)
				[
					MakeToggle(LOCTEXT("RoseBarIris", "Iris"), []() { return !GIrisHidden; },
						[this](bool b)
						{
							GIrisHidden = !b;
							if (Iris.IsValid()) { if (b) Iris->Show(true); else Iris->Hide(); }
						},
						LOCTEXT("RoseBarIrisTip", "Iris next to the window"))
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				MakeRoseSlider([]() { return GIrisHeight; },
					[this](float V)
					{
						GIrisHeight = FMath::RoundToFloat(V);
						if (Iris.IsValid()) Iris->Invalidate(EInvalidateWidgetReason::Layout);
					},
					IrisMinHeight, IrisMaxHeight,
					[]() { return FText::AsNumber(FMath::RoundToInt(GIrisHeight)); },
					LOCTEXT("RoseBarIrisSizeTip", "How tall Iris is"))
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SNew(SSpacer)
			]
			// back to the normal look (the rose and Iris can still be switched back on here)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(130.f)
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
			]
		];
}

#undef PT_SUB_CALL
#undef PT_SUB_SET
#undef LOCTEXT_NAMESPACE
