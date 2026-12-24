// Display & Map page and its side panels: resource filter, collectibles, time bar.
// Part of SPTMenu: the menu is split by page, the window itself and the shared building blocks are in SPTMenu.cpp.
#include "UI/SPTMenuInternal.h"

#define LOCTEXT_NAMESPACE "PioneerToolkit"

using namespace PTStyle;
using namespace PTMenuUtil;

TSharedRef<SWidget> SPTMenu::MakeDisplayPage()
{
	TSharedPtr<SBorder> TimeBarPartsBox;
	TSharedPtr<STextBlock> TimeBarPartsText;
	TSharedRef<SWidget> Screen = MakeGroup(LOCTEXT("GrpScreen", "On screen"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("ShowFps", "Show FPS"), PT_SUB_CALL(S->GetShowFps(), false), PT_SUB_SET(SetShowFps), LOCTEXT("TipSetShowFps", "Frames per second at the top right"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("OwnNotices", "Toolkit notifications"), PT_SUB_CALL(S->GetOwnNotices(), false), PT_SUB_SET(SetOwnNotices), LOCTEXT("TipOwnNotices", "The game's messages at the top left (power out, unlocks, autosave, ...) as toolkit toasts"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeLabeledButton(LOCTEXT("NoticesPlace", "Notification position"), LOCTEXT("NoticesMove", "Move"),
			[this]() { if (APTSubsystem* S = Sub()) S->SetPlacingNotices(!S->IsPlacingNotices()); })]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				MakeToggle(LOCTEXT("ShowTimeBar", "Show time bar"), PT_SUB_CALL(S->GetShowTimeBar(), false), PT_SUB_SET(SetShowTimeBar), LOCTEXT("TipSetShowTimeBar", "Session, in-game and local time at the top"))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(80.f).HeightOverride(28.f).Visibility(IsPanelInPage(TEXT("TimeBar")) ? EVisibility::Collapsed : EVisibility::Visible)
				[
					SAssignNew(TimeBarPartsBox, SBorder)
					.BorderImage(ControlFrame())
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
							SAssignNew(TimeBarPartsText, STextBlock).Text(LOCTEXT("TimeBarValues", "Values")).Font(Font(FontSize::Body, true))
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
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("ScreenInfo2", "Toolkit notifications: the game's messages at the top left (power out, unlocks with what they unlock, autosave countdown, ...) show up as toasts in the toolkit's look, with the game's icon. Off by default, only changes your own screen.\nNotification position: Move shows a sample, drag it anywhere on screen. Right click puts it back to the default place, Move again finishes.\nTime bar: session (since the game started), in-game time and the time of your PC, at the top of the screen.\nValues: choose which of these times the bar shows.\nBackground: how dark the box behind the time bar is (0 % = text only).\nClick the time bar (cursor shown, e.g. while this menu is open) to see the playtime of this save."))]);

	TSharedPtr<SBorder> ResFilterBox, ColFilterBox;
	TSharedPtr<STextBlock> ResFilterText, ColFilterText;
	TSharedRef<SWidget> Map = MakeGroup(LOCTEXT("GrpMap", "Map"),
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
				SNew(SBox).WidthOverride(80.f).HeightOverride(28.f).Visibility(IsPanelInPage(TEXT("ResourceFilter")) ? EVisibility::Collapsed : EVisibility::Visible)
				[
					SAssignNew(ResFilterBox, SBorder)
					.BorderImage(ControlFrame())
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
							SAssignNew(ResFilterText, STextBlock).Text(LOCTEXT("ResFilter", "Filter")).Font(Font(FontSize::Body, true))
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
					.BorderImage(ControlFrame())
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
							SAssignNew(ColFilterText, STextBlock).Text(LOCTEXT("ColFilter", "Filter")).Font(Font(FontSize::Body, true))
						]
					]
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("MapInfo", "Reveal: no more fog of war on the map (click twice).\nFilter: which resources / collectibles are drawn."))]);

	AddAccentOnOff(TimeBarPartsBox, TimeBarPartsText, [this]() { return bTimeBarPanelOpen; });
	AddAccentOnOff(ResFilterBox, ResFilterText, [this]() { return bResourceFilterOpen; });
	AddAccentOnOff(ColFilterBox, ColFilterText, [this]() { return bCollectibleFilterOpen; });

	TSharedRef<SWidget> Stopwatch = MakeGroup(LOCTEXT("GrpStopwatch", "Stopwatch"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(21.f, 0.f, 12.f, 0.f)
			[
				SNew(SBox).MinDesiredWidth(110.f)
				[
					SNew(STextBlock).Font(Font(FontSize::Display, true))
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
						SNew(STextBlock).Font(Font(FontSize::Body, true)).ColorAndOpacity(FSlateColor(TextNormal))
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
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, Spacing::Block, 0.f, 0.f)[MakeKeyRow(4, LOCTEXT("SwKey", "Start / stop key"))]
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

	TSharedRef<SWidget> Screenshots = MakeGroup(LOCTEXT("GrpScreenshots", "Screenshots"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("HideHud", "Hide HUD for screenshots"), PT_SUB_CALL(S->GetHideHudForShots(), false), PT_SUB_SET(SetHideHudForShots), LOCTEXT("TipHideHud", "Hides the game's HUD and everything of the toolkit on screen"))]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, Spacing::Block, 0.f, 0.f)[MakeKeyRow(7, LOCTEXT("HideHudKey", "Hide HUD key"))]
		+ SVerticalBox::Slot().AutoHeight().Padding(21.f, Spacing::Block, 0.f, 0.f)
		[
			SNew(SBox).HeightOverride(28.f)
			[
				MakeButton(LOCTEXT("OpenPhotoMode", "Open photo mode"), [this]() { if (APTSubsystem* S = Sub()) S->RequestPhotoMode(); })
			]
		]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("ScreenshotsInfo", "Photo mode: the toolkit's bars, time bar, FPS, stopwatch and chat hide on their own and come back afterwards.\nHide HUD: the game's HUD and the toolkit's widgets disappear until you switch it off again (key, or this menu). Esc still opens the game menu.\nOpen photo mode: closes this menu and starts the game's photo mode, like its own key."))]);

	TSharedRef<SWidget> InspectCard = MakeGroup(LOCTEXT("GrpInspect", "Machines"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				MakeToggle(LOCTEXT("Inspect", "Machine inspect"), PT_SUB_CALL(S->GetInspect(), false), PT_SUB_SET(SetInspect), LOCTEXT("TipInspect", "A window with the numbers of the machine you look at"))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				MakePanelButton(LOCTEXT("FlySpeedEdit", "Edit"), LOCTEXT("TipInspectEdit", "Choose what the window shows and where it is"), &bInspectPanelOpen)
			]
		]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("InspectInfo", "Look at a machine (production machine, miner, extractor or generator) and the window shows its efficiency, clock speed, power, input and output per minute and what it is doing.\nInput and output: at the machine's clock speed, not reduced by the efficiency.\nEdit: choose the lines and drag the window to its place.\nMultiplayer: the numbers need the toolkit on the server."))]);

	AddCard(TEXT("Screen"), EPTCardPlace::Left, Screen);
	AddCard(TEXT("Stopwatch"), EPTCardPlace::Left, Stopwatch);
	AddCard(TEXT("Map"), EPTCardPlace::Right, Map);
	AddCard(TEXT("Inspect"), EPTCardPlace::Right, InspectCard);
	AddCard(TEXT("Screenshots"), EPTCardPlace::Right, Screenshots);
	return ArrangePage(BuildingPage);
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

		ResourceFilterList->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Row)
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
							SNew(STextBlock).Text(Type.Name).Font(Font(FontSize::Body))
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
							.Font(Font(FontSize::Tiny)).ColorAndOpacity(FSlateColor(TextDim))
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(FText::FromString(FString::Printf(TEXT("%d / %d"), Type.Used, Type.Count)))
						.ToolTipText(LOCTEXT("ResUsedTip", "Nodes with a miner or extractor / all nodes"))
						.Font(Font(FontSize::Small)).ColorAndOpacity(FSlateColor(TextDim))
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
				SNew(STextBlock).Text(Label).Font(Font(FontSize::Small, true))
				.ColorAndOpacity_Lambda([IsShown, Color]() { return FSlateColor(IsShown() ? Color : TextDim); })
			]
		]
	];
}

TSharedRef<SWidget> SPTMenu::MakeResourceFilterPanel()
{
	SAssignNew(ResourceFilterList, SVerticalBox);

	return MakeSidePanel(LOCTEXT("ResFilterTitle", "Resources on map"), LOCTEXT("ResFilterInfo", "Shown: only checked resources and purities are put on the map while \"Show all resources on map\" is on.\nRight: used / all nodes.\nBelow the name: mined now / world maximum per minute (best extractor at 250 % on every node)."), [this]() { bResourceFilterOpen = false; },
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Section)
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
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Section)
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
		]);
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

		CollectibleFilterList->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Row)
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
							SNew(STextBlock).Text(APTSubsystem::GetCollectibleName(Type)).Font(Font(FontSize::Body))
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
								SNew(STextBlock).Text(LOCTEXT("ColOnMap", "on the map")).Font(Font(FontSize::Tiny)).ColorAndOpacity(FSlateColor(TextDim))
							]
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text_Lambda([this, Type]() { const APTSubsystem* Sx = Sub(); return FText::AsNumber(Sx ? Sx->GetCollectibleCount(Type) : 0); })
						.ToolTipText(LOCTEXT("ColCountTip", "Left to find"))
						.Font(Font(FontSize::Small)).ColorAndOpacity(FSlateColor(TextDim))
					]
				]
			]
		];
	}
}

TSharedRef<SWidget> SPTMenu::MakeCollectibleFilterPanel()
{
	SAssignNew(CollectibleFilterList, SVerticalBox);

	return MakeSidePanel(LOCTEXT("ColFilterTitle", "Collectibles on map"), LOCTEXT("ColFilterInfo", "Shown: only checked collectibles are drawn on the map while \"Show collectibles on map\" is on.\nRight: how many are left to find in the whole world, also in parts of the map that are not loaded.\nCollected: they disappear."), [this]() { bCollectibleFilterOpen = false; },
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Section)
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
		]);
}

TSharedRef<SWidget> SPTMenu::MakeInspectPartRow(EPTInspectPart Part, const FText& Name, const FText& Desc)
{
	return MakeLockedCheckRow(Name, Desc,
		[this, Part]() { const APTSubsystem* Sx = Sub(); return !Sx || Sx->IsInspectPartShown(Part); },
		[]() { return false; }, // all of them can go: the machine's name always stays
		[this, Part]() { if (APTSubsystem* Sx = Sub()) Sx->SetInspectPart(Part, !Sx->IsInspectPartShown(Part)); });
}

TSharedRef<SWidget> SPTMenu::MakeInspectPanel()
{
	TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
	const auto Add = [this, &Rows](EPTInspectPart Part, const FText& Name, const FText& Desc)
	{
		Rows->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Row)[MakeInspectPartRow(Part, Name, Desc)];
	};
	Add(EPTInspectPart::Efficiency, LOCTEXT("InspectEfficiency", "Efficiency"), LOCTEXT("InspectEfficiencyDesc", "How much of the time the machine really works"));
	Add(EPTInspectPart::Clock, LOCTEXT("InspectClock", "Clock Speed"), LOCTEXT("InspectClockDesc", "Set in the machine's window"));
	Add(EPTInspectPart::Boost, LOCTEXT("InspectBoost", "Production boost"), LOCTEXT("InspectBoostDesc", "Only shown for machines with Somersloops"));
	Add(EPTInspectPart::Power, LOCTEXT("InspectPower", "Power"), LOCTEXT("InspectPowerDesc", "Used while working, or produced by a generator"));
	Add(EPTInspectPart::Input, LOCTEXT("InspectInput", "Input"), LOCTEXT("InspectInputDesc", "What goes in per minute"));
	Add(EPTInspectPart::Output, LOCTEXT("InspectOutput", "Output"), LOCTEXT("InspectOutputDesc", "What comes out per minute"));
	Add(EPTInspectPart::Status, LOCTEXT("InspectStatus", "Status"), LOCTEXT("InspectStatusDesc", "Running, no power, waiting for input, output full, ..."));

	return MakeSidePanel(LOCTEXT("Inspect", "Machine inspect"), LOCTEXT("InspectPanelInfo", "Checked: these lines are in the window. Lines a machine does not have are left out.\nWhile this panel is open the window shows a sample: drag it with the mouse to where you want it."), [this]() { bInspectPanelOpen = false; },
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Rows]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, Spacing::Block, 0.f, 0.f)
		[
			MakeSlider(LOCTEXT("InspectBg", "Background"), 0.f, 100.f,
				[this]() { APTSubsystem* S = Sub(); return S ? S->GetSettings().InspectBgOpacity * 100.f : 72.f; },
				[this](float V) { if (APTSubsystem* S = Sub()) { S->GetSettings().InspectBgOpacity = FMath::RoundToFloat(V) / 100.f; S->SaveSettings(); } },
				[](float V) { return FText::FromString(FString::Printf(TEXT("%d %%"), FMath::RoundToInt(V))); })
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, Spacing::Block, 0.f, 0.f)
		[
			SNew(SBox).HeightOverride(28.f)[MakeButton(LOCTEXT("IrisPlaceReset", "Default place"), [this]() { if (APTSubsystem* S = Sub()) S->ResetInspectPos(); })]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, Spacing::Block, 0.f, 0.f)
		[
			MakeNote(LOCTEXT("InspectNote", "The window on the screen is a sample now: drag it to where you want it. Right click puts it back to the default place."))
		]);
}

TSharedRef<SWidget> SPTMenu::MakeTimeBarPartRow(int32 Part, const FText& Name, const FText& Desc)
{
	return MakeLockedCheckRow(Name, Desc,
		[this, Part]() { const APTSubsystem* Sx = Sub(); return !Sx || Sx->IsTimeBarPartShown(Part); },
		[this, Part]() { const APTSubsystem* Sx = Sub(); return Sx && Sx->IsTimeBarPartShown(Part) && Sx->GetTimeBarPartCount() <= 1; },
		// the last value still shown stays on: SetTimeBarPartShown refuses to hide it
		[this, Part]() { if (APTSubsystem* Sx = Sub()) Sx->SetTimeBarPartShown(Part, !Sx->IsTimeBarPartShown(Part)); });
}

TSharedRef<SWidget> SPTMenu::MakeTimeBarPanel()
{
	return MakeSidePanel(LOCTEXT("TimeBarPanelTitle", "Time bar"), LOCTEXT("TimeBarPanelInfo", "Shown: only checked values are in the time bar at the top of the screen while \"Show time bar\" is on.\nAt least one value always stays checked, so the bar is never empty."), [this]() { bTimeBarPanelOpen = false; },
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Row)
		[
			MakeTimeBarPartRow(0, LOCTEXT("TimeBarSession", "Session"), LOCTEXT("TimeBarSessionDesc", "Time since the game was started"))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Row)
		[
			MakeTimeBarPartRow(1, LOCTEXT("TimeBarIngame", "In-game time"), LOCTEXT("TimeBarIngameDesc", "Time of day in your world"))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Row)
		[
			MakeTimeBarPartRow(2, LOCTEXT("TimeBarLocal", "Local time"), LOCTEXT("TimeBarLocalDesc", "Clock of your PC"))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, Spacing::Block, 0.f, 0.f)
		[
			MakeLegend({
				{ LOCTEXT("TimeBarSession", "Session"), LOCTEXT("TimeBarSessionDesc", "Time since the game was started") },
				{ LOCTEXT("TimeBarIngame", "In-game time"), LOCTEXT("TimeBarIngameDesc", "Time of day in your world") },
				{ LOCTEXT("TimeBarLocal", "Local time"), LOCTEXT("TimeBarLocalDesc", "Clock of your PC") } })
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, Spacing::Block, 0.f, 0.f)
		[
			MakeNote(LOCTEXT("TimeBarNote", "At least one value always stays shown, so the time bar is never empty."))
		]);
}

#undef LOCTEXT_NAMESPACE
