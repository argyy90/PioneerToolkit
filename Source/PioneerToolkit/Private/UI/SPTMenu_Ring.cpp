// Menu layout "Ring": the pages on a ring in the middle of the screen, the cards of the open page left and right of it.
// A side panel opens in the middle in place of the ring; some panels are cards of their page instead (IsPanelInPage).
// Part of SPTMenu: the pages only hand in their cards (AddCard), here they get their column.
#include "UI/SPTMenuInternal.h"
#include "UI/SPTMenuRing.h"

#define LOCTEXT_NAMESPACE "PioneerToolkit"

using namespace PTStyle;
using namespace PTMenuUtil;

namespace
{
	struct FRingPage
	{
		TArray<FName> Left;
		TArray<FName> Right;
	};

	/** which card stands where, from top to bottom (ids of AddCard and of AddSidePanel). A card that is not listed
	    comes last on the right, so a new one can never be missing */
	const TMap<int32, FRingPage>& RingPages()
	{
		static const TMap<int32, FRingPage> Table = {
			{ 0, { { "Fly", "FlyBar", "FlySpeeds", "Combat" }, { "Player", "Hoverpack" } } },
			{ 1, { { "Building", "Vehicles", "Blueprints", "FillTrash", "MassUpgrade" }, { "Nodes", "Production", "Length" } } },
			{ 2, { { "ResearchTime", "Browser" }, { "Unlock", "Researched" } } },
			{ 3, { { "Items" }, { "FavBar", "Inventory", "ItemFavorites" } } },
			{ 4, { { "Time", "Weather", "Creatures" }, { "Game" } } },
			{ 5, { { "ChatWindow", "Chat" }, { "Commands" } } },
			{ 6, { { "Keys", "Profiles" }, { "Menu", "Layout", "Theme", "Color", "Performance" } } },
			{ 7, { { "Locations" }, { "Position", "TeleportBar", "Players" } } },
			{ 8, { { "Screen", "TimeBar", "Stopwatch", "Screenshots" }, { "Map", "Inspect", "ResourceFilter" } } },
			{ 9, { { "Iris", "Rose" }, { "Place", "PlayerModel", "Wings", "Equipment" } } },
			{ 10, { { "Favorites" }, { "MostUsed", "QuickBar" } } } };
		return Table;
	}

	/** side panels that are cards of their page (all of them are listed above) */
	const TSet<FName>& PanelsInPages()
	{
		static const TSet<FName> Panels = { "FlySpeeds", "Hoverpack", "Length", "ItemFavorites", "Color", "Players", "TimeBar", "ResourceFilter" };
		return Panels;
	}
}

bool SPTMenu::IsPanelInPage(FName PanelId) const
{
	return Layout == EPTMenuLayout::Ring && PanelsInPages().Contains(PanelId);
}

bool SPTMenu::IsPanelInPage(const bool* OpenFlag) const
{
	const TPair<const bool*, FName> Flags[] = {
		{ &bFlySpeedPanelOpen, "FlySpeeds" }, { &bHoverpackPanelOpen, "Hoverpack" }, { &bLengthPanelOpen, "Length" }, { &bFavoritesPanelOpen, "ItemFavorites" },
		{ &bColorPanelOpen, "Color" }, { &bPlayersPanelOpen, "Players" }, { &bTimeBarPanelOpen, "TimeBar" }, { &bResourceFilterOpen, "ResourceFilter" } };
	for (const TPair<const bool*, FName>& Flag : Flags)
	{
		if (Flag.Key == OpenFlag) return IsPanelInPage(Flag.Value);
	}
	return false;
}

float SPTMenu::GetRingGap() const
{
	return FMath::Clamp(GetScreenSize().X * 0.34f, 500.f, 652.f);
}

float SPTMenu::GetRingCardWidth() const
{
	return FMath::Clamp((GetScreenSize().X - GetRingGap() - 48.f) * 0.5f, 340.f, 600.f);
}

TSharedRef<SWidget> SPTMenu::MakeRingColumns(TSharedRef<SWidget> Left, TSharedRef<SWidget> Right)
{
	// each column is centered next to the ring and scrolls when it is taller than the screen
	auto Column = [this](TSharedRef<SWidget> Cards) -> TSharedRef<SWidget>
	{
		return SNew(SBox).WidthOverride_Lambda([this]() { return FOptionalSize(GetRingCardWidth()); })
			[
				SNew(SScrollBox).ScrollBarThickness(FVector2D(4.f, 4.f)) + SScrollBox::Slot()[Cards]
			];
	};
	return SNew(SHorizontalBox)
		.Visibility(EVisibility::SelfHitTestInvisible)
		+ SHorizontalBox::Slot().FillWidth(1.f)[SNew(SSpacer)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Column(Left)]
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SBox).Visibility(EVisibility::HitTestInvisible).WidthOverride_Lambda([this]() { return FOptionalSize(GetRingGap()); })
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Column(Right)]
		+ SHorizontalBox::Slot().FillWidth(1.f)[SNew(SSpacer)];
}

TSharedRef<SWidget> SPTMenu::ArrangeRingPage(int32 Page)
{
	const FRingPage* Places = RingPages().Find(Page);
	TSharedRef<SVerticalBox> Columns[2] = { SNew(SVerticalBox), SNew(SVerticalBox) };
	auto Put = [this, &Columns](const TSharedPtr<SWidget>& Card, bool bLeft)
	{
		if (!Card.IsValid()) return;
		TSharedRef<SVerticalBox> Column = Columns[bLeft ? 0 : 1];
		Column->AddSlot().AutoHeight().Padding(0.f, Column->NumSlots() == 0 ? 0.f : 10.f, 0.f, 0.f)[MakeRingCard(Card.ToSharedRef(), bLeft)];
	};
	auto PutAll = [this, Page, &Put](const TArray<FName>& Ids, bool bLeft)
	{
		for (const FName Id : Ids)
		{
			const FPTMenuCard* Card = PageCards.FindByPredicate([Page, Id](const FPTMenuCard& C) { return C.Page == Page && C.Id == Id; });
			Put(Card ? Card->Widget : PagePanels.FindRef(Id), bLeft);
		}
	};
	if (Places)
	{
		PutAll(Places->Left, true);
		PutAll(Places->Right, false);
	}
	for (const FPTMenuCard& Card : PageCards)
	{
		if (Card.Page == Page && !(Places && (Places->Left.Contains(Card.Id) || Places->Right.Contains(Card.Id)))) Put(Card.Widget, false);
	}
	return MakeRingColumns(Columns[0], Columns[1]);
}

TSharedRef<SWidget> SPTMenu::MakeRingFrame()
{
	TArray<SPTMenuRing::FEntry> Entries;
	for (const FPTMenuTab& Tab : GetTabs())
	{
		if (Tab.Page == SkinsPage) continue; // below the ring, see MakeSkinsButton
		SPTMenuRing::FEntry& Entry = Entries.AddDefaulted_GetRef();
		Entry.Page = Tab.Page;
		Entry.Icon = Icon(Tab.Icon);
		Entry.Name = ShortPageName(Tab.Page);
	}

	TSharedRef<SWidget> Ring = SNew(SOverlay)
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SPTMenuRing)
			.Entries(Entries)
			.ActivePage_Lambda([this]() { return ActiveTab; })
			.Accent_Lambda([this]() { return GetAccent(); })
			.Gauge_Lambda([this]() { return (float)FMath::Max(0, ActiveCount); })
			.ArtWidth_Lambda([this]() { return GetRingGap(); })
			.Caption(PTTheme::Current() == PTTheme::EId::DayShift ? LOCTEXT("ThemeDayShift", "Day shift").ToUpper() : FText::GetEmpty())
			.OnPick([this](int32 Page) { SetActiveTab(Page); RefreshStateVisuals(); })
		]
		// the middle: who plays, which page is open, how much is switched on
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(SPTMenuRing::HoleRadius * 1.6f).Visibility(EVisibility::SelfHitTestInvisible)
			[
				SNew(SVerticalBox)
				.Visibility(EVisibility::SelfHitTestInvisible)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 8.f)[MakeLogo()]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[FitText(MakeWelcome())]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 6.f, 0.f, 10.f)
				[
					FitText(SNew(STextBlock).Visibility(EVisibility::HitTestInvisible).Font(Font(20, true)).ColorAndOpacity(FSlateColor(PTTheme::Active() ? TextTitle : FLinearColor::White))
						.Text_Lambda([this]() { return ShortPageName(ActiveTab); }))
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[MakeActiveButton()]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 10.f, 0.f, 0.f)
				[
					SNew(STextBlock).Visibility(EVisibility::HitTestInvisible).Font(Font(FontSize::Tiny)).ColorAndOpacity(FSlateColor(TextDim)).Text(TitleWithVersion())
				]
			]
		];

	// a bit larger than in the window's title line: it stands alone below the ring
	TSharedRef<SWidget> BarButtons = SNew(SBorder).BorderImage(CardBox()).BorderBackgroundColor(FSlateColor(GroupBg)).Padding(FMargin(12.f, 6.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[MakeIrisButton()]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(TAttribute<FMargin>::CreateLambda([this]() { return FMargin(bHasSkins ? 8.f : 0.f, 0.f, 0.f, 0.f); }))[MakeSkinsButton()]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)[MakePlayersButton()]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)[MakeChristmasButton()]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)[MakeLanguageButton()]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)[MakeWindowCloseButton()]
		];
	if (PTTheme::Active())
	{
		// a line in the menu color on top and an outline
		BarButtons = SNew(SBorder).BorderImage(CardBox()).BorderBackgroundColor_Lambda([this]() { return FSlateColor(GetAccent()); }).Padding(FMargin(0.f, 3.f, 0.f, 0.f))
			[
				SNew(SBorder).BorderImage(CardBox()).BorderBackgroundColor(FSlateColor(ControlOutline)).Padding(1.f)[BarButtons]
			];
	}
	TSharedRef<SWidget> Bar = SNew(SScaleBox).Stretch(EStretch::UserSpecified).UserSpecifiedScale(1.3f)[BarButtons];
	// a theme has drawings around the ring
	const float BarTop = SPTMenuRing::Diameter + (PTTheme::Active() ? 46.f : 14.f);

	auto WhilePanel = [this](bool bOpen) { return [this, bOpen]() { return bPanelOpen == bOpen ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; }; };
	TSharedRef<SWidget> Middle = SNew(SVerticalBox)
		.Visibility(EVisibility::SelfHitTestInvisible)
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
		[
			SNew(SBox).Visibility_Lambda(WhilePanel(false))
			[
				// one on top of the other: the bar is drawn over the drawings around the ring
				SNew(SOverlay)
				.Visibility(EVisibility::SelfHitTestInvisible)
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top)[Ring]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0.f, BarTop, 0.f, 0.f)
				[
				SNew(SVerticalBox)
				.Visibility(EVisibility::SelfHitTestInvisible)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Bar]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 10.f, 0.f, 0.f)
				[
					SNew(SBox).WidthOverride(480.f)
					[
						SNew(SBorder).BorderImage(CardBox()).BorderBackgroundColor(FSlateColor(GroupBg)).Padding(0.f)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()[MakeHostOnlyBar()]
							+ SVerticalBox::Slot().AutoHeight()[MakeCompatBar()]
						]
					]
				]
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
		[
			SNew(SBox).Visibility_Lambda(WhilePanel(true))
			[
				SNew(SVerticalBox)
				.Visibility(EVisibility::SelfHitTestInvisible)
				+ SVerticalBox::Slot().AutoHeight()[MakeSidePanelLayer()]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 12.f, 0.f, 0.f)
				[
					SNew(SBox).HeightOverride(30.f).MinDesiredWidth(150.f)
					[
						MakeButton(LOCTEXT("RingBack", "Back to the ring"), [this]() { CloseSidePanels(); CloseInfoPopup(); })
					]
				]
			]
		];

	return SNew(SOverlay)
		.Visibility(EVisibility::SelfHitTestInvisible)
		// the game stays visible, a bit darker
		+ SOverlay::Slot()
		[
			SNew(SBorder).Visibility(EVisibility::HitTestInvisible).BorderImage(White()).BorderBackgroundColor(FSlateColor(FLinearColor(0.f, 0.f, 0.f, PTTheme::Active() ? 0.45f : 0.35f)))
		]
		+ SOverlay::Slot()[MakeBackLayer(0.9f)]
		+ SOverlay::Slot().Padding(0.f, 44.f)[Pages.ToSharedRef()]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[Middle]
		+ SOverlay::Slot()[MakeFrontLayer()];
}

#undef LOCTEXT_NAMESPACE
