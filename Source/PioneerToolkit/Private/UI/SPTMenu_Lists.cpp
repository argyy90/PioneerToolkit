// Drag lists: teleport page and list, item favorites panel (rows are kept and only re-slotted).
// Part of SPTMenu: the menu is split by page, the window itself and the shared building blocks are in SPTMenu.cpp.
#include "UI/SPTMenuInternal.h"

#include "GameFramework/PlayerState.h"

#define LOCTEXT_NAMESPACE "PioneerToolkit"

using namespace PTStyle;
using namespace PTMenuUtil;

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

	// the dragged row is lit in the menu color (Accent), nullptr = back to normal
	template <typename KeyType>
	void SetDragRowLit(const TMap<KeyType, TWeakPtr<SBorder>>& Borders, const KeyType& Key, const FLinearColor* Accent)
	{
		if (const TWeakPtr<SBorder>* Border = Borders.Find(Key))
		{
			if (TSharedPtr<SBorder> B = Border->Pin()) B->SetBorderBackgroundColor(FSlateColor(Accent ? FMath::Lerp(ControlBg, *Accent, 0.35f) : ControlBg));
		}
	}

	// cursor height while the left button is held; false = released (also when the button-up went to another widget)
	bool GetDragCursorY(float& OutY)
	{
		FSlateApplication& App = FSlateApplication::Get();
		if (!App.GetPressedMouseButtons().Contains(EKeys::LeftMouseButton)) return false;
		OutY = App.GetCursorPos().Y;
		return true;
	}

	// Keys with the dragged row moved to where the cursor is (among the rows of Keys)
	template <typename KeyType>
	TArray<KeyType> PlaceDraggedRow(TArray<KeyType> Keys, const KeyType& Dragged, const TMap<KeyType, TSharedPtr<SWidget>>& Rows, float CursorY)
	{
		Keys.Remove(Dragged);
		TArray<TSharedPtr<SWidget>> Widgets;
		for (const KeyType& Key : Keys) Widgets.Add(Rows.FindRef(Key));
		Keys.Insert(Dragged, FMath::Clamp(CountRowsAbove(Widgets, CursorY), 0, Keys.Num()));
		return Keys;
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

TSharedRef<SWidget> SPTMenu::MakeFavoritesPanel()
{
	SAssignNew(FavoriteList, SVerticalBox);

	return MakeSidePanel(LOCTEXT("FavPanelTitle", "Favorites"), LOCTEXT("FavPanelInfo", "Order: same as the favorites bar and the top of the item list.\nMove: drag the dots.\nStar: remove from the favorites."), [this]() { bFavoritesPanelOpen = false; },
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SAssignNew(FavoriteScroll, SScrollBox)
			+ SScrollBox::Slot()
			[
				FavoriteList.ToSharedRef()
			]
		]);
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
					.ColorAndOpacity(FSlateColor(FavoriteGold))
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
				FitText(SNew(STextBlock).Text(Name).Font(Font(FontSize::Body, true)).ColorAndOpacity(FSlateColor(TextTitle)), HAlign_Left)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				MakeDragGrip(LOCTEXT("FavDragTip", "Drag to change the order of the favorites bar"),
					[this, ClassName]() { StartFavoriteDrag(ClassName); })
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
		if (Row && Row->IsValid()) FavoriteList->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::ListRow)[Row->ToSharedRef()];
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

void SPTMenu::StartFavoriteDrag(const FString& ClassName)
{
	if (!FavoriteDragKey.IsEmpty() || !FavoriteRows.Contains(ClassName)) return;
	FavoriteDragKey = ClassName;
	FavoriteDragOrder = FavoriteShownOrder;
	const FLinearColor Accent = GetAccent();
	SetDragRowLit(FavoriteRowBorders, ClassName, &Accent);
}

void SPTMenu::StopFavoriteDrag(bool bSave)
{
	if (FavoriteDragKey.IsEmpty()) return;
	const FString Key = FavoriteDragKey;
	FavoriteDragKey.Reset();
	const TArray<FString> Order = MoveTemp(FavoriteDragOrder);
	FavoriteDragOrder.Reset();
	SetDragRowLit(FavoriteRowBorders, Key, nullptr);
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
	float CursorY = 0.f;
	if (!GetDragCursorY(CursorY))
	{
		StopFavoriteDrag(true); // released
		return;
	}
	DragAutoScroll(FavoriteScroll, CursorY, DeltaTime);

	const TArray<FString> NewOrder = PlaceDraggedRow(FavoriteDragOrder, FavoriteDragKey, FavoriteRows, CursorY);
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
		if (Row && Row->IsValid()) TeleportList->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::ListRow)[Row->ToSharedRef()];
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
					.ColorAndOpacity(FSlateColor(bFavorite ? FavoriteGold : FLinearColor(1.f, 1.f, 1.f, 0.6f)))
				]
			]
			// name (click to rename, Enter or click elsewhere saves)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
			[
				SAssignNew(NameBox, SEditableTextBox)
				.Text(FText::FromString(T.Name))
				.Font(Font(FontSize::Body, true))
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
					SNew(STextBlock).Text(Coords).Font(Font(FontSize::Small)).ColorAndOpacity(FSlateColor(TextDim))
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
						.Font(Font(FontSize::Body, true))
						.Text_Lambda([this, Id]() { return PendingDeleteTeleport == Id ? LOCTEXT("TpSure", "Sure?") : LOCTEXT("TpDelete", "Delete"); })
						.ColorAndOpacity_Lambda([this, Id]() { return FSlateColor(PendingDeleteTeleport == Id ? Danger : TextNormal); })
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
	const FLinearColor Accent = GetAccent();
	SetDragRowLit(TeleportRowBorders, Id, &Accent);
}

void SPTMenu::StopTeleportDrag(bool bSave)
{
	const int32 Id = TeleportDragId;
	if (Id == INDEX_NONE) return;
	TeleportDragId = INDEX_NONE;
	const TArray<int32> Order = MoveTemp(TeleportDragOrder);
	TeleportDragOrder.Reset();
	SetDragRowLit(TeleportRowBorders, Id, nullptr);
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
	float CursorY = 0.f;
	if (!GetDragCursorY(CursorY))
	{
		StopTeleportDrag(true); // released
		return;
	}
	DragAutoScroll(TeleportScroll, CursorY, DeltaTime);

	// starred locations stay above the others: the row moves among the rows of its own kind
	const bool bFavorite = S->IsFavoriteTeleport(TeleportDragId);
	TArray<int32> Group;
	TArray<int32> Others;
	for (const int32 Id : TeleportDragOrder)
	{
		(S->IsFavoriteTeleport(Id) == bFavorite ? Group : Others).Add(Id);
	}
	Group = PlaceDraggedRow(Group, TeleportDragId, TeleportRows, CursorY);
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
				Image->SetColorAndOpacity(FSlateColor(bFavorite ? FavoriteGold : FLinearColor(1.f, 1.f, 1.f, 0.6f)));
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

TSharedRef<SWidget> SPTMenu::MakePlayersPanel()
{
	SAssignNew(PlayerList, SVerticalBox);
	PlayerListShown.Reset();
	PlayerListNames.Reset();
	NextPlayerListCheck = 0.0;

	return MakeSidePanel(LOCTEXT("TpPlayersTitle", "Players"),
		LOCTEXT("TpPlayersInfo", "Go to: teleports you next to that player.\nBring: asks that player to come to you. They see a message and accept or decline it with a key (30 s).\nBlock teleport requests: on = nobody can bring you, not even the host or an admin. Requests are declined without asking.\nAccept / Decline key: answer a request (click, then press a key; Backspace clears it).\nNobody is moved out of a vehicle or a hypertube."),
		[this]() { bPlayersPanelOpen = false; },
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeToggle(LOCTEXT("TpBlockRequests", "Block teleport requests"),
				[this]() { const APTSubsystem* S = Sub(); return !S || S->GetBlockTeleportRequests(); },
				[this](bool b) { if (APTSubsystem* S = Sub()) S->SetBlockTeleportRequests(b); },
				LOCTEXT("TpBlockRequestsTip", "On: other players can not bring you to them (you are not even asked). Off: you are asked and accept or decline with a key."))
		]
		+ SVerticalBox::Slot().AutoHeight()[MakeKeyRow(9, LOCTEXT("TpAcceptKey", "Accept key"))]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Section)[MakeKeyRow(10, LOCTEXT("TpDeclineKey", "Decline key"))]
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SNew(SScrollBox)
			+ SScrollBox::Slot()
			[
				PlayerList.ToSharedRef()
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(4.f, 6.f, 0.f, 0.f)
		[
			TrackAccent(SNew(STextBlock).Font(Font(FontSize::Small, true)).AutoWrapText(true)
			.Text_Lambda([this]() { const APTSubsystem* S = Sub(); return S ? S->GetPlayerTpStatus() : FText::GetEmpty(); }))
		]);
}

void SPTMenu::SyncPlayerList()
{
	APTSubsystem* S = Sub();
	if (!S || !PlayerList.IsValid()) return;
	const double Now = FPlatformTime::Seconds();
	if (Now < NextPlayerListCheck) return;
	NextPlayerListCheck = Now + 0.5;

	TArray<APlayerState*> Players;
	S->GetOtherPlayers(Players);
	TArray<FString> Names;
	bool bSame = Players.Num() == PlayerListShown.Num();
	for (int32 i = 0; i < Players.Num(); ++i)
	{
		Names.Add(Players[i]->GetPlayerName());
		if (bSame && (PlayerListShown[i].Get() != Players[i] || PlayerListNames[i] != Names[i])) bSame = false;
	}
	if (bSame) return;

	// players joined / left / were renamed: rows rebuilt (before the frame is drawn, a handful of rows)
	PlayerListShown.Reset();
	for (APlayerState* PS : Players) PlayerListShown.Add(PS);
	PlayerListNames = Names;
	PlayerList->ClearChildren();
	if (Players.Num() == 0)
	{
		PlayerList->AddSlot().AutoHeight()[MakeNote(LOCTEXT("TpNoPlayers", "No other players in this game."))];
		return;
	}
	for (int32 i = 0; i < Players.Num(); ++i)
	{
		const TWeakObjectPtr<APlayerState> Weak = Players[i];
		PlayerList->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::ListRow)
		[
			SNew(SBorder)
			.BorderImage(White())
			.BorderBackgroundColor(FSlateColor(ControlBg))
			.Padding(FMargin(6.f, 4.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
				[
					FitText(SNew(STextBlock).Text(FText::FromString(Names[i])).Font(Font(FontSize::Body, true)).ColorAndOpacity(FSlateColor(TextTitle)), HAlign_Left)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)
				[
					SNew(SBox).WidthOverride(62.f).HeightOverride(26.f)
					.ToolTipText(LOCTEXT("TpPlayerGoTip", "Teleport next to this player"))
					[
						MakeButton(LOCTEXT("TpPlayerGo", "Go to"), [this, Weak]()
						{
							APTSubsystem* Sx = Sub();
							if (Sx && Weak.IsValid()) Sx->TeleportToPlayer(Weak.Get()); // result: status line + toast
						})
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SBox).WidthOverride(62.f).HeightOverride(26.f)
					.ToolTipText(LOCTEXT("TpPlayerBringTip", "Ask this player to come to you (they accept or decline with a key)"))
					[
						MakeButton(LOCTEXT("TpPlayerBring", "Bring"), [this, Weak]()
						{
							APTSubsystem* Sx = Sub();
							if (Sx && Weak.IsValid()) Sx->BringPlayer(Weak.Get());
						})
					]
				]
			]
		];
	}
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

	// multiplayer: "Players" in the title line opens the players panel (go to / bring a player)
	TSharedRef<SWidget> PlayersButton = SNew(SBox)
		.Visibility_Lambda([this]() { return IsMultiplayer() ? EVisibility::Visible : EVisibility::Collapsed; })
		[
			MakeHeaderButton(LOCTEXT("TpPlayersBtn", "Players"), GetAccent(),
				[this]() { return bPlayersPanelOpen; },
				[this]() { const bool bOpen = !bPlayersPanelOpen; CloseSidePanels(); bPlayersPanelOpen = bOpen; NextPlayerListCheck = 0.0; CloseInfoPopup(); },
				LOCTEXT("TpPlayersTip", "Other players: teleport to them or bring them here"))
		];
	TSharedRef<SWidget> Locations = MakeGroup(LOCTEXT("GrpTeleports", "Saved locations"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Section)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
			[
				SAssignNew(NewTeleportBox, SEditableTextBox)
				.HintText(LOCTEXT("TpNameHint", "Name for the current location (optional)"))
				.Font(Font(FontSize::Body))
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
			TrackAccent(SNew(STextBlock).Font(Font(FontSize::Body, true))
			.Text_Lambda([this]() { return TeleportStatus.IsEmpty() ? LOCTEXT("TpHelpDrag", "Star = show on the teleport bar. Click a name to rename it. Drag the dots to change the order.") : TeleportStatus; }))
		]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("TeleportsInfo", "Save: stores where you stand, with an optional name (Enter works too).\nStar: shows the location on the teleport bar. Starred ones stay at the top, in bar order.\nName: click it to rename.\nDots: drag them to change the order.\nGo: teleports you there."))], PlayersButton);

	TSharedRef<SWidget> Position = MakeGroup(LOCTEXT("GrpPosition", "Position"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(4.f, 0.f, 0.f, 8.f)
		[
			SNew(STextBlock).Font(Font(FontSize::Body)).ColorAndOpacity(FSlateColor(TextNormal))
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
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Card)[Locations]
		+ SVerticalBox::Slot().AutoHeight()[MakeTwoColumns(Position, Bar)];
}

#undef LOCTEXT_NAMESPACE
