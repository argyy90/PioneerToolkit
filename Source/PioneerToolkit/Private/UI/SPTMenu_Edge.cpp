// Menu layout "Edge": a bar along the left or right edge of the screen, the game stays visible next to it.
// Part of SPTMenu: the pages only hand in their cards (AddCard), here they stand one below the other.
#include "UI/SPTMenuInternal.h"

#define LOCTEXT_NAMESPACE "PioneerToolkit"

using namespace PTStyle;
using namespace PTMenuUtil;

float SPTMenu::GetEdgeWidth() const
{
	return bEdgeCollapsed ? EdgeRailWidth : EdgeWidth;
}

void SPTMenu::SetEdgeCollapsed(bool bCollapsed)
{
	if (bCollapsed == bEdgeCollapsed) return;
	bEdgeCollapsed = bCollapsed;
	if (bCollapsed) CloseSidePanels(); // they belong to the page that is hidden now
	CloseInfoPopup();
	if (APTSubsystem* S = Sub())
	{
		S->GetSettings().bMenuEdgeCollapsed = bCollapsed;
		S->SaveSettings();
	}
}

TSharedRef<SWidget> SPTMenu::MakeEdgeTextButton(TAttribute<FText> Label, const FText& Tooltip, TFunction<bool()> IsOn, TFunction<void()> OnClick)
{
	// text only, over the whole width of the rail
	TSharedPtr<SButton> Button;
	TSharedPtr<STextBlock> Text;
	SAssignNew(Button, SButton)
		.ButtonStyle(&FlatButton())
		.HAlign(HAlign_Fill)
		.VAlign(VAlign_Center)
		.ToolTipText(Tooltip)
		.OnClicked_Lambda([this, OnClick]() { OnClick(); RefreshStateVisuals(); return FReply::Handled(); });
	TWeakPtr<SButton> WeakButton = Button;
	Button->SetContent(
		SNew(SBox).HeightOverride(34.f).VAlign(VAlign_Center).Padding(FMargin(4.f, 0.f))
		[
			FitText(SAssignNew(Text, STextBlock).Text(Label).Font(Font(FontSize::Small, true))
			.ColorAndOpacity_Lambda([this, WeakButton, IsOn]()
			{
				const TSharedPtr<SButton> B = WeakButton.Pin();
				const bool bLit = B.IsValid() && B->IsHovered();
				if (PTTheme::Active())
				{
					const bool bOnAccent = IsRailInAccent();
					return FSlateColor(IsOn && IsOn() && !bOnAccent ? PTTheme::RailSelected(GetAccent()) : PTTheme::RailText(GetAccent(), bLit || (IsOn && IsOn()), bOnAccent));
				}
				return FSlateColor(IsOn && IsOn() ? GetAccent() : bLit ? TextTitle : TextMuted);
			}))
		]);
	return Button.ToSharedRef();
}

TSharedRef<SWidget> SPTMenu::MakeEdgeRail()
{
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	for (const FPTMenuTab& Tab : GetTabs())
	{
		// the name stands below the icon: only "Quick" needs a tooltip
		const FText Tooltip = Tab.Page == QuickTab ? LOCTEXT("TabQuick", "Quick (favorite switches)") : FText::GetEmpty();
		Box->AddSlot().AutoHeight()[MakeTabButton(Tab.Page, Tab.Icon, Tooltip)];
	}
	Box->AddSlot().FillHeight(1.f)[SNew(SSpacer)];
	Box->AddSlot().AutoHeight()
	[
		MakeEdgeTextButton(LOCTEXT("RoseBarIrisTest", "Iris"), LOCTEXT("RoseBarIrisTestTip", "Iris settings and animations"),
			[this]() { return ActiveTab == 9 && !bEdgeCollapsed; },
			[this]()
			{
				CloseSidePanels();
				if (bEdgeCollapsed) { SetActiveTab(9); SetEdgeCollapsed(false); }
				else SetActiveTab(ActiveTab == 9 ? IrisReturnTab : 9);
			})
	];
	// multiplayer: the "Players" window
	Box->AddSlot().AutoHeight()
	[
		SNew(SBox).Visibility_Lambda([this]() { return IsMultiplayer() ? EVisibility::Visible : EVisibility::Collapsed; })
		[
			MakeEdgeTextButton(LOCTEXT("PlayerListBtn", "Players"), LOCTEXT("PlayerListBtnTip", "Who is in this game: state, health, distance, ping and online time. Go to or bring a player"),
				[this]() { const APTSubsystem* S = Sub(); return S && S->IsPlayerListOpen(); },
				[this]()
				{
					APTSubsystem* S = Sub();
					if (!S) return;
					if (S->IsPlayerListOpen()) S->ClosePlayerList();
					else { CloseSidePanels(); S->OpenPlayerList(); }
				})
		]
	];
	Box->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Block)
	[
		MakeEdgeTextButton(TAttribute<FText>::CreateLambda([this]() { return bEdgeCollapsed ? LOCTEXT("EdgeExpand", "Expand") : LOCTEXT("EdgeCollapse", "Collapse"); }),
			LOCTEXT("EdgeCollapseTip", "Show only the icons. A click on a page opens the bar again"), nullptr, [this]() { SetEdgeCollapsed(!bEdgeCollapsed); })
	];
	return SNew(SBox).WidthOverride(EdgeRailWidth)
		[
			SNew(SBorder).BorderImage(White()).BorderBackgroundColor_Lambda([this]() { return FSlateColor(IsRailInAccent() ? GetAccent() : SidebarBg); }).Padding(0.f)
			[
				Box
			]
		];
}

TSharedRef<SWidget> SPTMenu::ArrangeEdgePage(int32 Page)
{
	// one column: within each band first the wide card, then the left cards, then the right ones
	TSharedRef<SVerticalBox> Column = SNew(SVerticalBox);
	int32 LastBand = 0;
	for (const FPTMenuCard& Card : PageCards)
	{
		if (Card.Page == Page) LastBand = FMath::Max(LastBand, Card.Band);
	}
	for (int32 Band = 0; Band <= LastBand; ++Band)
	{
		for (const EPTCardPlace Place : { EPTCardPlace::Wide, EPTCardPlace::Left, EPTCardPlace::Right })
		{
			for (const FPTMenuCard& Card : PageCards)
			{
				if (Card.Page != Page || Card.Band != Band || Card.Place != Place) continue;
				// the space at the right keeps the scroll bar off the buttons
				Column->AddSlot().AutoHeight().Padding(0.f, Column->NumSlots() == 0 ? 0.f : 8.f, 8.f, 0.f)[Card.Widget.ToSharedRef()];
			}
		}
	}
	return Column;
}

TSharedRef<SWidget> SPTMenu::MakeEdgeFrame()
{
	auto Line = []() -> TSharedRef<SWidget>
	{
		return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(GroupOutline)).Padding(0.f)[SNew(SBox).HeightOverride(1.f)];
	};
	TSharedRef<SWidget> Header = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
		[
			FitText(SNew(STextBlock).Font(Font(FontSize::Display, true)).ColorAndOpacity(FSlateColor(TextTitle))
				.Text_Lambda([this]() { return ShortPageName(ActiveTab); }), HAlign_Left)
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
		[
			MakeTitleButton(LOCTEXT("EdgeSwitch", "Switch side"), LOCTEXT("EdgeSwitchTip", "Puts the bar at the other side of the screen"),
				[this]() { if (APTSubsystem* S = Sub()) S->SetMenuEdgeRight(!bEdgeRight); })
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)[MakeActiveButton()]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[MakeWindowCloseButton()];

	TSharedRef<SWidget> Content = SNew(SOverlay)
		.Visibility_Lambda([this]() { return bEdgeCollapsed ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible; })
		+ SOverlay::Slot()[MakeThemePattern(false)]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom)[MakeThemePageArt()]
		+ SOverlay::Slot()[MakeBackLayer(1.45f)]
		+ SOverlay::Slot()
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(14.f, 10.f, 8.f, 8.f)[Header]
			+ SVerticalBox::Slot().AutoHeight().Padding(14.f, 0.f)[Line()]
			+ SVerticalBox::Slot().FillHeight(1.f).Padding(14.f, 10.f, 6.f, 0.f)[Pages.ToSharedRef()]
			+ SVerticalBox::Slot().AutoHeight()[MakeHostOnlyBar()]
			+ SVerticalBox::Slot().AutoHeight()[MakeCompatBar()]
		];

	TSharedRef<SWidget> Footer = SNew(SVerticalBox)
		.Visibility_Lambda([this]() { return bEdgeCollapsed ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible; })
		+ SVerticalBox::Slot().AutoHeight()[Line()]
		+ SVerticalBox::Slot().AutoHeight().Padding(12.f, 6.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)[MakeLogo()]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[FitText(MakeWelcome(), HAlign_Left)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f)
			[
				SNew(STextBlock).Font(Font(FontSize::Small)).ColorAndOpacity(FSlateColor(TextMuted)).Text(TitleWithVersion())
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)[MakeChristmasButton()]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[MakeLanguageButton()]
		];

	// the rail stands at the edge of the screen, the page on its free side
	TSharedRef<SHorizontalBox> Body = SNew(SHorizontalBox);
	if (!bEdgeRight) Body->AddSlot().AutoWidth()[MakeEdgeRail()];
	Body->AddSlot().FillWidth(1.f)[Content];
	if (bEdgeRight) Body->AddSlot().AutoWidth()[MakeEdgeRail()];

	return SNew(SBox)
		.Visibility(EVisibility::SelfHitTestInvisible) // only the bar takes clicks
		.HAlign(bEdgeRight ? HAlign_Right : HAlign_Left)
		[
			SAssignNew(Window, SBox)
			.WidthOverride_Lambda([this]() { return FOptionalSize(GetEdgeWidth()); })
			[
				SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(ContentBg)).Padding(0.f)
				[
					SNew(SOverlay)
					+ SOverlay::Slot()
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()[MakeThemeTopLine()]
						+ SVerticalBox::Slot().FillHeight(1.f)[Body]
						+ SVerticalBox::Slot().AutoHeight()[Footer]
					]
					+ SOverlay::Slot()[MakeFrontLayer()]
				]
			]
		];
}

#undef LOCTEXT_NAMESPACE
