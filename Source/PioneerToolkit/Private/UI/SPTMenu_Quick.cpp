// Quick page (2.0.1): favorite switches, the most used switches and the quick bar settings.
// Part of SPTMenu: the menu is split by page, the window itself and the shared building blocks are in SPTMenu.cpp.
// The switches are the ones the other pages registered (SPTMenu::MakeToggle -> APTSubsystem::RegisterToggle): a row here
// uses the same Get / Set, so the page, the Quick page and the quick bar always show the same state.
#include "UI/SPTMenuInternal.h"

#define LOCTEXT_NAMESPACE "PioneerToolkit"

using namespace PTStyle;
using namespace PTMenuUtil;

namespace
{
	constexpr int32 QuickMostUsedRows = 8;
}

FText SPTMenu::PageName(int32 Page)
{
	switch (Page)
	{
	case 0: return LOCTEXT("TabMovement", "Movement & Player");
	case 1: return LOCTEXT("TabFactory", "Factory");
	case 2: return LOCTEXT("TabResearch", "Research");
	case 3: return LOCTEXT("TabItems", "Items");
	case 4: return LOCTEXT("TabWorld", "World");
	case 5: return LOCTEXT("TabChat", "Chat");
	case 6: return LOCTEXT("TabSettings", "Settings");
	case 7: return LOCTEXT("TabTeleport", "Teleport");
	case 8: return LOCTEXT("TabDisplay", "Display & Map");
	case 9: return LOCTEXT("QuickPageIris", "Iris");
	case SkinsPage: return LOCTEXT("TabSkins", "Skins");
	default: return FText::GetEmpty();
	}
}

TSharedRef<SWidget> SPTMenu::MakeQuickPage()
{
	SAssignNew(QuickFavList, SVerticalBox);
	SAssignNew(QuickUsedList, SVerticalBox);

	TSharedRef<SWidget> Favorites = MakeGroup(LOCTEXT("GrpQuickFav", "Favorite switches"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[QuickFavList.ToSharedRef()]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("QuickFavInfo", "Add: point at a switch on any page and click the star next to it.\nMove: drag the dots (same order as the quick bar).\nStar: remove from the favorites.\nPage name: opens the page of the switch."))]);

	TSharedRef<SWidget> MostUsed = MakeGroup(LOCTEXT("GrpQuickUsed", "Most used"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[QuickUsedList.ToSharedRef()]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("QuickUsedInfo", "Most used: the switches you clicked most lately (favorites are left out here). Older clicks count less and less.\nStar: make it a favorite."))]);

	// quick bar settings
	auto BarToggle = [this](const FText& Label, bool FPTSettings::* Member)
	{
		return MakeToggle(Label,
			[this, Member]() { APTSubsystem* S = Sub(); return S ? S->GetSettings().*Member : false; },
			[this, Member](bool b) { if (APTSubsystem* S = Sub()) { S->GetSettings().*Member = b; S->SaveSettings(); S->BumpToggleRevision(); } });
	};
	// what the bar shows: favorites / most used / both
	TSharedRef<SHorizontalBox> SourceRow = SNew(SHorizontalBox);
	const TPair<int32, FText> Sources[] = {
		{ 0, LOCTEXT("QuickBarSrcFav", "Favorites") },
		{ 1, LOCTEXT("QuickBarSrcUsed", "Most used") },
		{ 2, LOCTEXT("QuickBarSrcBoth", "Both") } };
	for (const TPair<int32, FText>& Source : Sources)
	{
		const int32 Value = Source.Key;
		TSharedPtr<SBorder> Outer;
		TSharedPtr<SBorder> Inner;
		SourceRow->AddSlot().FillWidth(1.f).Padding(3.f, 0.f)
		[
			SNew(SButton)
			.ButtonStyle(&FlatButton())
			.OnClicked_Lambda([this, Value]()
			{
				if (APTSubsystem* S = Sub()) { S->GetSettings().ToggleBarSource = Value; S->SaveSettings(); S->BumpToggleRevision(); }
				RefreshStateVisuals();
				return FReply::Handled();
			})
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
						FitText(SNew(STextBlock).Text(Source.Value).Font(Font(FontSize::Body, true)).ColorAndOpacity(FSlateColor(TextTitle)))
					]
				]
			]
		];
		TWeakPtr<SBorder> WeakOuter = Outer;
		TWeakPtr<SBorder> WeakInner = Inner;
		AddStateVisual([this, Value]() { const APTSubsystem* S = Sub(); return S && S->GetSettings().ToggleBarSource == Value; },
			[WeakOuter, WeakInner](bool bOn, const FLinearColor& Accent)
			{
				if (TSharedPtr<SBorder> B = WeakOuter.Pin()) B->SetBorderBackgroundColor(FSlateColor(bOn ? Accent : ControlOutline));
				if (TSharedPtr<SBorder> B = WeakInner.Pin()) B->SetBorderBackgroundColor(FSlateColor(bOn ? Accent * 0.35f + ControlBg * 0.65f : ControlBg));
			});
	}

	TSharedRef<SWidget> Bar = MakeGroup(LOCTEXT("GrpQuickBar", "Quick bar"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f)[BarToggle(LOCTEXT("QuickBarShow", "Show"), &FPTSettings::bToggleBarVisible)]
			+ SHorizontalBox::Slot().FillWidth(1.f)[BarToggle(LOCTEXT("QuickBarLock", "Lock"), &FPTSettings::bToggleBarLocked)]
			+ SHorizontalBox::Slot().FillWidth(1.f)[BarToggle(LOCTEXT("QuickBarVertical", "Vertical"), &FPTSettings::bToggleBarVertical)]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 2.f)[SourceRow]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeSlider(LOCTEXT("QuickBarCount", "Switches on the bar"), 1.f, 10.f,
				[this]() { const APTSubsystem* S = Sub(); return S ? (float)S->GetSettings().ToggleBarMax : 6.f; },
				[this](float V)
				{
					APTSubsystem* S = Sub();
					const int32 Count = FMath::Clamp(FMath::RoundToInt(V), 1, 10);
					if (!S || S->GetSettings().ToggleBarMax == Count) return;
					S->GetSettings().ToggleBarMax = Count;
					S->SaveSettings();
					S->BumpToggleRevision();
				},
				[](float V) { return FText::AsNumber(FMath::Clamp(FMath::RoundToInt(V), 1, 10)); })
		]
		+ SVerticalBox::Slot().AutoHeight()[MakeBarSizeSliders(&FPTSettings::ToggleBarWidth, &FPTSettings::ToggleBarHeight)]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("QuickBarInfo", "Quick bar: your switches on screen, lit while on. Click: on / off.\nFavorites: in the order of the list. Most used: the ones you click most. Both: favorites first, the rest filled with the most used.\nMove: drag it by the colored strip."))]);

	return SAssignNew(QuickScroll, SScrollBox).ScrollBarThickness(FVector2D(4.f, 4.f))
		+ SScrollBox::Slot()
		[
			MakeTwoColumns(Favorites,
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Card)[MostUsed]
				+ SVerticalBox::Slot().AutoHeight()[Bar])
		];
}

TSharedRef<SWidget> SPTMenu::MakeQuickRow(const FString& Key, bool bFavorite)
{
	APTSubsystem* S = Sub();
	const FPTToggleEntry* Entry = S ? S->FindToggle(Key) : nullptr;
	if (!Entry) return SNullWidget::NullWidget;
	const int32 Page = Entry->Page;
	const FText Where = PageName(Page);

	TSharedPtr<SBorder> RowBorder;
	TSharedRef<SHorizontalBox> Line = SNew(SHorizontalBox)
		// star: remove (favorites) / add (most used)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
		[
			SNew(SButton)
			.ButtonStyle(&FlatButton())
			.ContentPadding(FMargin(2.f))
			.ToolTipText(bFavorite ? LOCTEXT("QuickUnfavorite", "Remove from the favorites") : LOCTEXT("QuickFavorite", "Make it a favorite"))
			.OnClicked_Lambda([this, Key]()
			{
				if (APTSubsystem* Sx = Sub()) Sx->ToggleFavoriteToggle(Key); // lists follow at the start of the next frame
				RefreshStateVisuals();
				return FReply::Handled();
			})
			[
				SNew(SImage)
				.Image(Icon(bFavorite ? TEXT("star") : TEXT("star_outline")))
				.DesiredSizeOverride(FVector2D(16.f, 16.f))
				.ColorAndOpacity(FSlateColor(bFavorite ? FavoriteGold : TextDim))
			]
		]
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
		[
			MakeToggleButton(Entry->Label, Entry->Get, Entry->Set, Entry->Tooltip, nullptr)
		];
	if (!Where.IsEmpty())
	{
		// page of the switch: a click opens it
		Line->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f, 0.f, 0.f)
		[
			SNew(SButton)
			.ButtonStyle(&FlatButton())
			.ContentPadding(FMargin(2.f, 0.f))
			.ToolTipText(LOCTEXT("QuickOpenPage", "Open its page"))
			.OnClicked_Lambda([this, Page]() { SetActiveTab(Page); RefreshStateVisuals(); return FReply::Handled(); })
			[
				SNew(SBox).MaxDesiredWidth(110.f)
				[
					FitText(SNew(STextBlock).Text(Where).Font(Font(FontSize::Small)).ColorAndOpacity(FSlateColor(TextDim)), HAlign_Right)
				]
			]
		];
	}
	if (bFavorite)
	{
		Line->AddSlot().AutoWidth().VAlign(VAlign_Center)
		[
			MakeDragGrip(LOCTEXT("QuickDragTip", "Drag to change the order (also on the quick bar)"),
				[this, Key]() { StartQuickDrag(Key); })
		];
	}
	TSharedRef<SWidget> Row =
		SAssignNew(RowBorder, SBorder)
		.BorderImage(White())
		.BorderBackgroundColor(FSlateColor(ControlBg))
		.Padding(FMargin(4.f, 0.f))
		[
			Line
		];
	if (bFavorite) QuickFavRowBorders.Add(Key, RowBorder);
	return Row;
}

void SPTMenu::SlotQuickRows(const TSharedPtr<SVerticalBox>& List, const TMap<FString, TSharedPtr<SWidget>>& Rows, const TArray<FString>& Order, const FText& Empty)
{
	if (!List.IsValid()) return;
	List->ClearChildren();
	if (Order.Num() == 0)
	{
		List->AddSlot().AutoHeight()[MakeNote(Empty)];
		return;
	}
	for (const FString& Key : Order)
	{
		const TSharedPtr<SWidget>* Row = Rows.Find(Key);
		if (Row && Row->IsValid()) List->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::ListRow)[Row->ToSharedRef()];
	}
}

void SPTMenu::SyncQuickPage()
{
	APTSubsystem* S = Sub();
	if (!S || !QuickFavList.IsValid() || !QuickUsedList.IsValid()) return;
	if (!QuickDragKey.IsEmpty()) StopQuickDrag(false); // changed elsewhere while dragging: follow the saved order
	const bool bFirst = QuickRevision == -1;
	QuickRevision = S->GetToggleRevision();

	// favorites: new ones get a row, removed ones lose theirs, the rest only change places
	TArray<FString> Fav;
	for (const FString& Key : S->GetFavoriteToggles())
	{
		if (!QuickFavRows.Contains(Key) && S->FindToggle(Key)) QuickFavRows.Add(Key, MakeQuickRow(Key, true));
		if (QuickFavRows.Contains(Key)) Fav.Add(Key);
	}
	for (auto It = QuickFavRows.CreateIterator(); It; ++It)
	{
		if (Fav.Contains(It.Key())) continue;
		QuickFavRowBorders.Remove(It.Key());
		It.RemoveCurrent();
	}
	if (bFirst || Fav != QuickFavShown)
	{
		QuickFavShown = Fav;
		SlotQuickRows(QuickFavList, QuickFavRows, Fav, LOCTEXT("QuickFavEmpty", "No favorites yet. Point at a switch on any page and click the star next to it."));
	}

	// most used (without favorites); rows are kept, a switch can come back
	const TArray<FString> Used = S->GetMostUsedToggles(QuickMostUsedRows, true);
	for (const FString& Key : Used)
	{
		if (!QuickUsedRows.Contains(Key)) QuickUsedRows.Add(Key, MakeQuickRow(Key, false));
	}
	if (bFirst || bQuickUsedDirty || Used != QuickUsedShown)
	{
		QuickUsedShown = Used;
		SlotQuickRows(QuickUsedList, QuickUsedRows, Used, LOCTEXT("QuickUsedEmpty", "Switches you click often show up here."));
	}
	bQuickUsedDirty = false;
}

void SPTMenu::StartQuickDrag(const FString& Key)
{
	if (!QuickDragKey.IsEmpty() || !QuickFavRows.Contains(Key)) return;
	QuickDragKey = Key;
	QuickDragOrder = QuickFavShown;
	const FLinearColor Accent = GetAccent();
	SetDragRowLit(QuickFavRowBorders, Key, &Accent);
}

void SPTMenu::StopQuickDrag(bool bSave)
{
	if (QuickDragKey.IsEmpty()) return;
	const FString Key = QuickDragKey;
	QuickDragKey.Reset();
	const TArray<FString> Order = MoveTemp(QuickDragOrder);
	QuickDragOrder.Reset();
	SetDragRowLit(QuickFavRowBorders, Key, nullptr);
	if (bSave)
	{
		// the rows already stand in the new order; the quick bar follows before this frame is drawn
		QuickFavShown = Order;
		if (APTSubsystem* S = Sub()) S->SetFavoriteToggleOrder(Order);
	}
	else if (QuickFavList.IsValid())
	{
		SlotQuickRows(QuickFavList, QuickFavRows, QuickFavShown, FText::GetEmpty());
	}
}

void SPTMenu::TickQuickDrag(float DeltaTime)
{
	if (!Sub() || !FSlateApplication::IsInitialized() || !QuickFavRows.Contains(QuickDragKey) || ActiveTab != QuickTab)
	{
		StopQuickDrag(ActiveTab == QuickTab);
		return;
	}
	float CursorY = 0.f;
	if (!GetDragCursorY(CursorY))
	{
		StopQuickDrag(true); // released
		return;
	}
	DragAutoScroll(QuickScroll, CursorY, DeltaTime);

	const TArray<FString> NewOrder = PlaceDraggedRow(QuickDragOrder, QuickDragKey, QuickFavRows, CursorY);
	if (NewOrder != QuickDragOrder)
	{
		QuickDragOrder = NewOrder;
		SlotQuickRows(QuickFavList, QuickFavRows, NewOrder, FText::GetEmpty()); // same row widgets, new places
	}
}

#undef LOCTEXT_NAMESPACE
