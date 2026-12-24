// Items page: item grid.
// Part of SPTMenu: the menu is split by page, the window itself and the shared building blocks are in SPTMenu.cpp.
#include "UI/SPTMenuInternal.h"
#include "Widgets/Input/SEditableTextBox.h"

#define LOCTEXT_NAMESPACE "PioneerToolkit"

using namespace PTStyle;
using namespace PTMenuUtil;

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
			.BorderImage(RowBox())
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
			.ColorAndOpacity_Lambda([IsFavorite]() { return FSlateColor(IsFavorite() ? FavoriteGold : IconBright.CopyWithNewOpacity(0.85f)); })
		]
	];
	*TileRef = Tile;
	return Tile.ToSharedRef();
}

TSharedRef<SWidget> SPTMenu::MakeCustomGiveBox()
{
	// own amount next to 1 / 10 / 100 / 1000 (e.g. 13): Enter or clicking elsewhere takes it, lit like a chosen button
	auto IsPreset = [](int32 V) { return V == 1 || V == 10 || V == 100 || V == 1000; };
	auto Current = [this]() { const APTSubsystem* S = Sub(); return S ? const_cast<APTSubsystem*>(S)->GetSettings().GiveAmount : 100; };
	const int32 Start = Current();
	TSharedRef<SEditableTextBox> Box = SNew(SEditableTextBox).Style(&TextBoxStyle())
		.HintText(LOCTEXT("GiveCustomHint", "Custom"))
		.ToolTipText(LOCTEXT("GiveCustomTip", "Type any amount (1 to 100000) and press Enter"))
		.Text(IsPreset(Start) ? FText::GetEmpty() : FText::AsNumber(Start, &FNumberFormattingOptions::DefaultNoGrouping()))
		.Justification(ETextJustify::Center)
		.Font(Font(FontSize::Body, true))
		.ForegroundColor(FSlateColor(TextTitle))
		.BackgroundColor(FSlateColor(FLinearColor::Transparent)) // the frame around it shows the color, like the buttons
		.Padding(FMargin(6.f, 5.f))
		.OnTextCommitted_Lambda([this](const FText& Text, ETextCommit::Type)
		{
			FString Digits;
			for (const TCHAR C : Text.ToString()) if (FChar::IsDigit(C)) Digits.AppendChar(C);
			if (Digits.IsEmpty() || Digits.Len() > 9) return; // nothing usable: keep the current amount
			const int32 V = FMath::Clamp(FCString::Atoi(*Digits), 1, 100000);
			if (APTSubsystem* S = Sub()) { S->GetSettings().GiveAmount = V; S->SaveSettings(); }
			RefreshStateVisuals();
		});
	// same frame as the 1 / 10 / 100 / 1000 buttons: accent color while the typed amount is the one in use
	TSharedPtr<SBorder> Outer;
	TSharedPtr<SBorder> Inner;
	TSharedRef<SWidget> Framed = SAssignNew(Outer, SBorder)
		.BorderImage(ControlFrame())
		.Padding(1.f)
		[
			SAssignNew(Inner, SBorder)
			.BorderImage(White())
			.Padding(0.f)
			[
				Box
			]
		];
	// custom amount in use: lit; a fixed amount was clicked: unlit and the box emptied (not while typing in it)
	TWeakPtr<SEditableTextBox> WeakBox = Box;
	TWeakPtr<SBorder> WeakOuter = Outer;
	TWeakPtr<SBorder> WeakInner = Inner;
	AddStateVisual([IsPreset, Current]() { return !IsPreset(Current()); }, [WeakBox, WeakOuter, WeakInner](bool bOn, const FLinearColor& Accent)
	{
		if (TSharedPtr<SBorder> B = WeakOuter.Pin()) B->SetBorderBackgroundColor(FSlateColor(bOn ? Accent : ControlOutline));
		if (TSharedPtr<SBorder> B = WeakInner.Pin()) B->SetBorderBackgroundColor(FSlateColor(bOn ? Accent * 0.35f + ControlBg * 0.65f : ControlBg));
		const TSharedPtr<SEditableTextBox> B = WeakBox.Pin();
		if (B && !bOn && !B->HasKeyboardFocus() && !B->HasFocusedDescendants() && !B->GetText().IsEmpty()) B->SetText(FText::GetEmpty());
	});
	return Framed;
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
			.Style(&PlainRowStyle())
			.ShowSelection(false)
			.Padding(FMargin(0.f, 0.f, 5.f, 5.f))
			[
				bValid ? MakeItemTile(Index) : SNullWidget::NullWidget
			];
	});
	RebuildItemGrid();
	TSharedRef<SWidget> Grid = ItemGrid.ToSharedRef();

	TSharedRef<SWidget> FavoritesButton = MakeHeaderButton(LOCTEXT("FavPanelBtn", "Favorites"), FavoriteGold,
		[this]() { return bFavoritesPanelOpen; },
		[this]() { const bool bOpen = !bFavoritesPanelOpen; CloseSidePanels(); bFavoritesPanelOpen = bOpen; CloseInfoPopup(); },
		LOCTEXT("FavPanelTip", "List of the favorites: sort the favorites bar"));
	TSharedRef<SWidget> Items = MakeGroup(LOCTEXT("GrpItemList", "Items"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Section)
		[
			MakeSearchBox(LOCTEXT("Search", "Type to search"),
				[this](const FText& T) { ItemFilter = T.ToString().TrimStartAndEnd().ToLower(); bItemGridDirty = true; })
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SBox).HeightOverride(Layout == EPTMenuLayout::Window ? 300.f : 456.f) // 8 rows where there is room
			[
				Grid // scrolls by itself
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, Spacing::Section, 0.f, 0.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4.f, 0.f, 16.f, 0.f)
			[
				SNew(STextBlock).Text(LOCTEXT("GiveMe", "Give me")).Font(Font(FontSize::Body)).ColorAndOpacity(FSlateColor(TextNormal))
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				MakeChoiceRow({ 1, 10, 100, 1000 },
					[this]() { const APTSubsystem* S = Sub(); return S ? const_cast<APTSubsystem*>(S)->GetSettings().GiveAmount : 100; },
					[this](int32 V) { if (APTSubsystem* S = Sub()) { S->GetSettings().GiveAmount = V; S->SaveSettings(); } },
					FString())
			]
			+ SHorizontalBox::Slot().FillWidth(0.25f).Padding(3.f, 0.f) // as wide as one of the four buttons
			[
				MakeCustomGiveBox()
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(4.f, 8.f, 0.f, 0.f)
		[
			TrackAccent(SNew(STextBlock).Font(Font(FontSize::Body, true))
			.Text_Lambda([this]() { return ItemStatus.IsEmpty() ? LOCTEXT("ClickItem", "Click an item to get the selected amount.") : ItemStatus; }))
		]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("ItemsInfo", "Click: gives you the amount chosen under Give me.\nStar: shown when the mouse is over an item, puts it on the favorites bar (favorites stay at the top of the list).\nFavorites: list of the favorites, sort the favorites bar by drag & drop.\nSearch: type to filter the list, the X on the left clears it."))], IsPanelInPage(TEXT("ItemFavorites")) ? TSharedPtr<SWidget>() : TSharedPtr<SWidget>(FavoritesButton));

	TSharedRef<SWidget> Slots = MakeGroup(LOCTEXT("GrpSlots", "Inventory"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Block)[MakeToggle(LOCTEXT("TrashEverything", "Trash everything (trash can destroys any item)"), PT_SUB_CALL(S->GetTrashEverything(), false), PT_SUB_SET(SetTrashEverything), LOCTEXT("TipSetTrashEverything", "The inventory trash can destroys any item"))]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Block)[MakeToggle(LOCTEXT("ClearInvToggle", "Clear inventory button"), PT_SUB_CALL(S->GetClearInventoryButton(), false), PT_SUB_SET(SetClearInventoryButton), LOCTEXT("TipClearInvToggle", "Shows a Clear button next to the trash can in your inventory (asks before it removes everything)"))]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SBox).ToolTipText(LOCTEXT("TipAddSlots", "Adds inventory slots. Adding is permanent."))
			[
				MakeChoiceRow({ 10, 25, 50, 100 },
					[]() { return -1; },
					[this](int32 V) { if (APTSubsystem* S = Sub()) ItemStatus = S->AddInventorySlots(V); },
					TEXT("+"))
			]
		],
		// slot count in the title line (saves a row: the card got the Clear inventory toggle in 2.0.1)
		SNew(STextBlock).Font(Font(FontSize::Body)).ColorAndOpacity(FSlateColor(TextMuted))
		.Text_Lambda([this]()
		{
			const APTSubsystem* S = Sub();
			return FText::Format(LOCTEXT("SlotCountShort", "{0} slots"), FText::AsNumber(S ? S->GetInventorySlotCount() : 0));
		}));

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

	AddCard(TEXT("Items"), EPTCardPlace::Wide, Items);
	AddCard(TEXT("FavBar"), EPTCardPlace::Left, FavBar, 1);
	AddCard(TEXT("Inventory"), EPTCardPlace::Right, Slots, 1);
	return ArrangePage(BuildingPage);
}

#undef LOCTEXT_NAMESPACE
