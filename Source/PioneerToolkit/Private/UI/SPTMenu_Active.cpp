// Active page (2.0.1): everything that is switched on, as cards "Page / Card" like on the page the switch lives on. A click
// on a card title opens that page. The "N active" button at the top right of the window opens it and counts the switches.
// Part of SPTMenu: the menu is split by page, the window itself and the shared building blocks are in SPTMenu.cpp.
// No list of its own: SPTMenu::MakeToggle notes every switch (NoteSwitch), the next MakeGroup around it gives it its card
// (ClaimSwitches), so new switches show up here by themselves. A row uses the same Get / Set as the original switch.
#include "UI/SPTMenuInternal.h"
#include "PTCompat.h"
#include "Internationalization/Text.h"
#include "Layout/Children.h"

#define LOCTEXT_NAMESPACE "PioneerToolkit"

using namespace PTStyle;
using namespace PTMenuUtil;

namespace
{
	/** pages in the order of the sidebar, Iris (no sidebar button) last */
	const int32 ActivePageOrder[] = { 10, 0, 7, 1, 2, 3, 4, 8, 5, 6, 9 };

	/** false for switches that only set up something else: they are no feature that is "active" */
	bool IsFeatureSwitch(const FString& Key)
	{
		// where a bar or window sits and how it is turned
		if (Key.EndsWith(TEXT("Lock")) || Key.EndsWith(TEXT("Vertical"))) return false;
		// easter egg: must never be hinted at here
		if (Key.StartsWith(TEXT("Rose"))) return false;
		static const TSet<FString> Details = {
			// what Iris reacts to (the feature is "Iris shows up while you play")
			TEXT("IrisJoy"), TEXT("IrisLateNight"), TEXT("IrisFallTrip"), TEXT("IrisDeaths"), TEXT("IrisBigMoments"),
			// "Show equipment": on = the normal look of the game
			TEXT("IrisPioneerMask"), TEXT("IrisGasMask"), TEXT("IrisBackEquip"), TEXT("IrisLegEquip"),
			// how the toolkit chat looks (the feature is "Toolkit chat window")
			TEXT("ChatTime"), TEXT("ChatHideSys"), TEXT("ChatSaveLog") };
		return !Details.Contains(Key);
	}
}

TSharedRef<SWidget> SPTMenu::NoteSwitch(TSharedRef<SWidget> Row, const FText& Label, TFunction<bool()> Getter, TFunction<void(bool)> Setter, const FText& Tooltip)
{
	const TOptional<FString> Key = FTextInspector::GetKey(Label);
	if (BuildingPage < 0 || !Getter || !Setter || !Key.IsSet() || !IsFeatureSwitch(Key.GetValue())) return Row;
	FActiveSwitch Switch;
	Switch.Key = Key.GetValue();
	Switch.Label = Label;
	Switch.Tooltip = Tooltip;
	Switch.Get = MoveTemp(Getter);
	Switch.Set = MoveTemp(Setter);
	Switch.Page = BuildingPage;
	uint8 Feature = 0;
	if (FindCompat(Label, Feature)) Switch.Compat = Feature;
	PendingSwitches.Add(&Row.Get(), MoveTemp(Switch));
	return Row;
}

void SPTMenu::ClaimSwitches(SWidget& Content, const FText& CardTitle, int32 Card)
{
	// walks the card from top to bottom: the rows here get the same order (the order they were made in is up to the compiler)
	if (PendingSwitches.Num() == 0) return;
	FActiveSwitch Switch;
	if (PendingSwitches.RemoveAndCopyValue(&Content, Switch))
	{
		if (ActiveSwitches.ContainsByPredicate([&Switch](const FActiveSwitch& Other) { return Other.Key == Switch.Key; })) return;
		Switch.Card = Card;
		Switch.CardTitle = CardTitle;
		ActiveSwitches.Add(MoveTemp(Switch));
		return;
	}
	FChildren* Children = Content.GetChildren();
	const int32 Num = Children ? Children->Num() : 0;
	for (int32 i = 0; i < Num; ++i) ClaimSwitches(*Children->GetChildAt(i), CardTitle, Card);
}

bool SPTMenu::IsSwitchActive(const FActiveSwitch& Switch) const
{
	// turned off by the game update protection: does nothing, whatever the setting says
	if (Switch.Compat != INDEX_NONE && PTCompat::IsOff((EPTCompat)Switch.Compat)) return false;
	return Switch.Get();
}

void SPTMenu::UpdateActiveCount()
{
	int32 Count = 0;
	for (const FActiveSwitch& Switch : ActiveSwitches)
	{
		if (!IsSwitchActive(Switch)) continue;
		++Count;
		if (!Switch.bShown) bActiveGrown = true; // switched on by a key or a bar: the open page gets a row for it
	}
	if (Count == ActiveCount) return;
	ActiveCount = Count;
	if (ActiveCountText.IsValid()) ActiveCountText->SetText(FText::Format(LOCTEXT("ActiveCount", "{0} active"), FText::AsNumber(Count)));
}

TSharedRef<SWidget> SPTMenu::MakeActiveButton()
{
	TSharedPtr<SImage> Dot;
	TSharedRef<SWidget> Button = SNew(SBox).HeightOverride(20.f)
		[
			SNew(SButton)
			.ButtonStyle(&TightButton())
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			.ContentPadding(FMargin(8.f, 0.f))
			.ToolTipText(LOCTEXT("ActiveBtnTip", "Everything that is switched on, on one page. Click again: back"))
			.OnClicked_Lambda([this]()
			{
				SetActiveTab(ActiveTab == ActivePage ? ActiveReturnTab : ActivePage);
				RefreshStateVisuals();
				return FReply::Handled();
			})
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 5.f, 0.f)
				[
					SAssignNew(Dot, SImage).Image(Icon(TEXT("dot"))).DesiredSizeOverride(FVector2D(8.f, 8.f))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					TrackAccent(SAssignNew(ActiveCountText, STextBlock).Font(Font(FontSize::Body)))
				]
			]
		];
	TWeakPtr<SImage> WeakDot = Dot;
	AddStateVisual([]() { return false; }, [WeakDot](bool, const FLinearColor& Accent)
	{
		if (TSharedPtr<SImage> D = WeakDot.Pin()) D->SetColorAndOpacity(FSlateColor(Accent));
	});
	return Button;
}

TSharedRef<SWidget> SPTMenu::MakeActivePage()
{
	SAssignNew(ActiveColumns[0], SVerticalBox);
	SAssignNew(ActiveColumns[1], SVerticalBox);
	TSharedRef<SWidget> EmptyNote = SAssignNew(ActiveEmptyNote, SBox).Visibility(EVisibility::Collapsed)
		[
			MakeNote(LOCTEXT("ActiveEmpty", "Nothing is switched on right now."))
		];
	if (Layout == EPTMenuLayout::Ring)
	{
		return MakeRingColumns(
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[EmptyNote]
			+ SVerticalBox::Slot().AutoHeight()[ActiveColumns[0].ToSharedRef()], ActiveColumns[1].ToSharedRef());
	}
	// edge bar: SyncActivePage only fills the first column
	return MakePageScroll(
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[EmptyNote]
		+ SVerticalBox::Slot().AutoHeight()
		[
			Layout == EPTMenuLayout::Edge ? StaticCastSharedRef<SWidget>(ActiveColumns[0].ToSharedRef()) : MakeTwoColumns(ActiveColumns[0].ToSharedRef(), ActiveColumns[1].ToSharedRef())
		], &ActiveScroll);
}

TSharedPtr<SWidget> SPTMenu::MakeActiveExtra(const FString& Key)
{
	// the button some switches have next to them on their page; it opens the same side panel
	if (Key == TEXT("ShowResources")) return MakePanelButton(LOCTEXT("ResFilter", "Filter"), FText::GetEmpty(), &bResourceFilterOpen, [this]() { RebuildResourceFilter(); });
	if (Key == TEXT("ShowCollectibles")) return MakePanelButton(LOCTEXT("ColFilter", "Filter"), FText::GetEmpty(), &bCollectibleFilterOpen, [this]() { RebuildCollectibleFilter(); });
	if (Key == TEXT("ShowEnemyHealth")) return MakePanelButton(LOCTEXT("CreatureFilter", "Filter"), FText::GetEmpty(), &bCreatureFilterOpen[0], [this]() { RebuildCreatureFilter(false); });
	if (Key == TEXT("ShowFriendlyHealth")) return MakePanelButton(LOCTEXT("CreatureFilter", "Filter"), FText::GetEmpty(), &bCreatureFilterOpen[1], [this]() { RebuildCreatureFilter(true); });
	if (Key == TEXT("Fly")) return MakePanelButton(LOCTEXT("FlySpeedKeys", "Keys"), LOCTEXT("FlyKeysTip", "Set keys for fly on / off and the fly speeds"), &bFlyKeysPanelOpen);
	if (Key == TEXT("Hoverpack")) return MakePanelButton(LOCTEXT("FlySpeedEdit", "Edit"), LOCTEXT("HoverpackEditTip", "Change speed, sprint speed, acceleration, friction and search radius"), &bHoverpackPanelOpen);
	if (Key == TEXT("ShowTimeBar")) return MakePanelButton(LOCTEXT("TimeBarValues", "Values"), LOCTEXT("TipTimeBarValues", "Choose which times the bar shows"), &bTimeBarPanelOpen);
	if (Key == TEXT("Inspect")) return MakePanelButton(LOCTEXT("FlySpeedEdit", "Edit"), LOCTEXT("TipInspectEdit", "Choose what the window shows and where it is"), &bInspectPanelOpen);
	if (Key == TEXT("BeltUnlimited")) return MakePanelButton(LOCTEXT("LengthTypes", "Types"), LOCTEXT("TipLengthTypes", "Choose which ones get unlimited length"), &bLengthPanelOpen);
	if (Key == TEXT("DepotUploadPrefix")) return MakePanelButton(LOCTEXT("DepotUploadBtn", "Speed"), LOCTEXT("TipDepotUploadBtn", "Choose the speed: Mk.1 to Mk.6 belt"), &bDepotUploadPanelOpen);
	if (Key == TEXT("AllNodesPrefix")) return MakePanelButton(LOCTEXT("NodePurityBtn", "Purity"), LOCTEXT("TipNodePurityBtn", "Choose impure, normal or pure"), &bNodePurityPanelOpen);
	if (Key == TEXT("VehCurves")) return MakePanelButton(LOCTEXT("LengthTypes", "Types"), LOCTEXT("TipVehSpeedTypes", "Choose vehicles and / or trains"), &bVehSpeedPanelOpen[0]);
	if (Key == TEXT("VehSlopes")) return MakePanelButton(LOCTEXT("LengthTypes", "Types"), LOCTEXT("TipVehSpeedTypes", "Choose vehicles and / or trains"), &bVehSpeedPanelOpen[1]);
	if (Key == TEXT("InfButtons")) return MakePanelButton(LOCTEXT("InfList", "List"), LOCTEXT("TipInfList", "Show what is filled or trashed"), &bInfListPanelOpen);
	return nullptr;
}

TSharedRef<SWidget> SPTMenu::MakeActiveRow(const FActiveSwitch& Switch)
{
	const FString Key = Switch.Key;
	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
		[
			MakeToggleButton(Switch.Label, Switch.Get, Switch.Set, Switch.Tooltip, nullptr)
		];
	if (const TSharedPtr<SWidget> Extra = MakeActiveExtra(Key))
	{
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f, 0.f, 0.f)[Extra.ToSharedRef()];
	}
	if (!CanFavoriteToggle(Key)) return Row; // "Show" of a bar: no star on its page either

	TSharedPtr<SImage> Star;
	Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f, 0.f, 0.f)
	[
		SNew(SButton)
		.ButtonStyle(&FlatButton())
		.IsFocusable(false)
		.ContentPadding(FMargin(3.f, 2.f))
		.ToolTipText(LOCTEXT("ToggleStarTip", "Favorite: on the Quick page and the quick bar"))
		.OnClicked_Lambda([this, Key]()
		{
			if (APTSubsystem* S = Sub()) S->ToggleFavoriteToggle(Key);
			RefreshStateVisuals();
			return FReply::Handled();
		})
		[
			SAssignNew(Star, SImage).DesiredSizeOverride(FVector2D(14.f, 14.f))
		]
	];
	TWeakPtr<SImage> WeakStar = Star;
	AddStateVisual([this, Key]() { const APTSubsystem* S = Sub(); return S && S->IsFavoriteToggle(Key); }, [WeakStar](bool bFavorite, const FLinearColor&)
	{
		if (TSharedPtr<SImage> I = WeakStar.Pin())
		{
			I->SetImage(Icon(bFavorite ? TEXT("star") : TEXT("star_outline")));
			I->SetColorAndOpacity(FSlateColor(bFavorite ? FavoriteGold : TextDim));
		}
	});
	return Row;
}

SPTMenu::FActiveCard SPTMenu::MakeActiveCard(int32 Page, const FText& Title)
{
	// title line "Page / Card" with an arrow: the whole line opens the page
	const FText PageText = Page == QuickTab ? LOCTEXT("ActivePageQuick", "Quick") : PageName(Page);
	TSharedPtr<SButton> Header;
	SAssignNew(Header, SButton)
		.ButtonStyle(&FlatButton())
		.ContentPadding(FMargin(0.f, 2.f))
		.ToolTipText(LOCTEXT("QuickOpenPage", "Open its page"))
		.OnClicked_Lambda([this, Page]() { SetActiveTab(Page); RefreshStateVisuals(); return FReply::Handled(); });
	TWeakPtr<SButton> WeakHeader = Header;
	auto Color = [this, WeakHeader](const FLinearColor& Normal)
	{
		return [this, WeakHeader, Normal]()
		{
			const TSharedPtr<SButton> H = WeakHeader.Pin();
			return FSlateColor(H.IsValid() && H->IsHovered() ? GetAccent() : Normal);
		};
	};
	Header->SetContent(
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
		[
			FitText(SNew(STextBlock).Font(Font(FontSize::Body, true)).ColorAndOpacity_Lambda(Color(TextTitle))
				.Text(FText::Format(INVTEXT("{0}   /   {1}"), PageText, Title)), HAlign_Left)
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 4.f, 0.f)
		[
			SNew(SImage).Image(Icon(TEXT("open_arrow"))).DesiredSizeOverride(FVector2D(10.f, 10.f)).ColorAndOpacity_Lambda(Color(TextMuted))
		]);

	FActiveCard Card;
	SAssignNew(Card.Rows, SVerticalBox);
	Card.Widget = MakeCardFrame(
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Section)[Header.ToSharedRef()]
		+ SVerticalBox::Slot().AutoHeight()[Card.Rows.ToSharedRef()]);
	return Card;
}

void SPTMenu::SyncActivePage()
{
	// page opened: what is on now. While it is open a row that was switched off stays (nothing jumps away under the
	// cursor, a wrong click can be undone), one that was switched on elsewhere is added.
	const bool bFresh = bActiveDirty;
	bActiveDirty = false;
	bActiveGrown = false;
	if (!ActiveColumns[0].IsValid() || !ActiveColumns[1].IsValid()) return;
	bool bAny = false;
	for (FActiveSwitch& Switch : ActiveSwitches)
	{
		Switch.bShown = IsSwitchActive(Switch) || (!bFresh && Switch.bShown);
		bAny |= Switch.bShown;
	}

	// rows and cards are made once and kept, here they only get their places
	ActiveColumns[0]->ClearChildren();
	ActiveColumns[1]->ClearChildren();
	float Height[2] = { 0.f, 0.f };
	for (const int32 Page : ActivePageOrder)
	{
		for (int32 First = 0; First < ActiveSwitches.Num();)
		{
			// the switches of one card are neighbours
			int32 End = First;
			TArray<int32> Shown;
			for (; End < ActiveSwitches.Num() && ActiveSwitches[End].Card == ActiveSwitches[First].Card; ++End)
			{
				if (ActiveSwitches[End].bShown) Shown.Add(End);
			}
			if (ActiveSwitches[First].Page == Page && Shown.Num() > 0)
			{
				const int32 CardId = ActiveSwitches[First].Card;
				if (!ActiveCards.Contains(CardId)) ActiveCards.Add(CardId, MakeActiveCard(Page, ActiveSwitches[First].CardTitle));
				const FActiveCard Card = ActiveCards[CardId];
				Card.Rows->ClearChildren();
				for (const int32 Index : Shown)
				{
					FActiveSwitch& Switch = ActiveSwitches[Index];
					if (!Switch.Row.IsValid()) Switch.Row = MakeActiveRow(Switch);
					Card.Rows->AddSlot().AutoHeight()[Switch.Row.ToSharedRef()];
				}
				// the shorter column gets the next card (about: title line and frame 60 px, a row 28 px)
				const int32 Column = Height[1] < Height[0] && Layout != EPTMenuLayout::Edge ? 1 : 0;
				Height[Column] += 60.f + 28.f * Shown.Num();
				ActiveColumns[Column]->AddSlot().AutoHeight().Padding(0.f, 0.f, Layout == EPTMenuLayout::Edge ? 8.f : 0.f, Spacing::Card)
				[
					Layout == EPTMenuLayout::Ring ? MakeRingCard(Card.Widget.ToSharedRef(), Column == 0) : Card.Widget.ToSharedRef()
				];
			}
			First = End;
		}
	}
	if (ActiveEmptyNote.IsValid()) ActiveEmptyNote->SetVisibility(bAny ? EVisibility::Collapsed : EVisibility::Visible);
	if (bFresh && ActiveScroll.IsValid()) ActiveScroll->ScrollToStart();
}

#undef LOCTEXT_NAMESPACE
