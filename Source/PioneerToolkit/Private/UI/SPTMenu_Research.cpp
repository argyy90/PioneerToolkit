// Research page: the two research lists and the unresearch risk panel.
// Part of SPTMenu: the menu is split by page, the window itself and the shared building blocks are in SPTMenu.cpp.
#include "UI/SPTMenuInternal.h"

#define LOCTEXT_NAMESPACE "PioneerToolkit"

using namespace PTStyle;
using namespace PTMenuUtil;

TSharedRef<SWidget> SPTMenu::MakeResearchPage()
{
	TSharedRef<SWidget> Times = MakeGroup(LOCTEXT("GrpResearchTime", "Research time"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("NoResearchTime", "No research time (MAM + HUB)"), PT_SUB_CALL(S->GetNoResearchTime(), false), PT_SUB_SET(SetNoResearchTime), LOCTEXT("TipSetNoResearchTime", "MAM research and HUB milestones finish at once"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("UnlockButtonsToggle", "Unlock buttons in MAM and HUB"), PT_SUB_CALL(S->GetUnlockButtons(), true), PT_SUB_SET(SetUnlockButtons), LOCTEXT("TipUnlockButtons", "Shows Unlock research, Unlock milestone and Unlock research tree in the game's MAM and HUB windows"))]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, Spacing::Block, 0.f, 0.f)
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
					.Font(Font(FontSize::Body, true))
					.Text_Lambda([bArmed, Label]() { return *bArmed ? NSLOCTEXT("PioneerToolkit", "T_Sure_Click_again", "Sure? Click again") : Label; })
					.ColorAndOpacity_Lambda([bArmed]() { return FSlateColor(*bArmed ? Warning : TextNormal); }))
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
			TrackAccent(SNew(STextBlock).Font(Font(FontSize::Body, true))
			.Text_Lambda([this]() { return ResearchStatus.IsEmpty() ? LOCTEXT("UnlockInfo", "Click twice to confirm.") : ResearchStatus; }))
		]);

	// top: settings and unlock buttons, below: both lists side by side at the same height
	AddCard(TEXT("ResearchTime"), EPTCardPlace::Left, Times);
	AddCard(TEXT("Unlock"), EPTCardPlace::Right, Unlock);
	AddCard(TEXT("Browser"), EPTCardPlace::Left, MakeResearchBrowser(false), 1);
	AddCard(TEXT("Researched"), EPTCardPlace::Right, MakeResearchBrowser(true), 1);
	return ArrangePage(BuildingPage);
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
		// alternate recipes (locked and learned) live in their own window ("Alternate recipes" button in the title line)
		if (All[i].Type == (uint8)ESchematicType::EST_Alternate) continue;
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
		return SNew(STableRow<TSharedPtr<int32>>, Owner).Style(&PlainRowStyle()).ShowSelection(false)[SNullWidget::NullWidget];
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
	const FLinearColor OutlineColor = bUnlockedList ? DangerDark : ControlOutline;

	return SNew(STableRow<TSharedPtr<int32>>, Owner)
		.Style(&PlainRowStyle())
		.ShowSelection(false)
		.Padding(FMargin(0.f, 0.f, 0.f, 4.f))
		[
			SNew(SBorder)
			.BorderImage(RowBox())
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
						.BorderImage(OutlineBox())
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
						SNew(STextBlock).Text(Entry.Name).Font(Font(FontSize::Body, true)).ColorAndOpacity(FSlateColor(TextTitle))
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).Text(Entry.Info).Font(Font(FontSize::Tiny)).ColorAndOpacity(FSlateColor(TextDim)).AutoWrapText(true)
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

	// title line: "Risk" on the researched list, "Alternate recipes" (own window) on the browser
	TSharedPtr<SWidget> RiskButton;
	if (bUnlockedList)
	{
		RiskButton = MakeHeaderButton(LOCTEXT("RiskBtn", "Risk"), Danger, [this]() { return bUnresearchRiskOpen; },
			[this]() { const bool bOpen = !bUnresearchRiskOpen; CloseSidePanels(); bUnresearchRiskOpen = bOpen; }, LOCTEXT("RiskTip", "What can go wrong when unresearching"));
	}
	else
	{
		RiskButton = MakeHeaderButton(NSLOCTEXT("PioneerToolkit", "T_Alternate_recipes", "Alternate recipes"), GetAccent(),
			[this]() { const APTSubsystem* S = Sub(); return S && S->IsAltRecipesOpen(); },
			[this]() { if (APTSubsystem* S = Sub()) { if (S->IsAltRecipesOpen()) S->CloseAltRecipes(); else { CloseSidePanels(); S->OpenAltRecipes(); } } },
			LOCTEXT("AltRecipesTip", "Alternate recipes in their own window, sorted by category: unlock or unresearch"));
	}

	return MakeGroup(bUnlockedList ? LOCTEXT("GrpResearched", "Researched (click = unresearch)") : LOCTEXT("GrpBrowser", "Research browser"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Block)
		[
			MakeSearchBox(LOCTEXT("SearchResearch", "Search, e.g. Miner Mk.3"),
				[Filter](const FText& T) { *Filter = T.ToString().TrimStartAndEnd().ToLower(); }) // lists follow in Tick
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SBox).HeightOverride(322.f)
			[
				List // scrolls by itself
			]
		]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(bUnlockedList
			? LOCTEXT("UnresearchInfo2", "Unresearch: click the icon (removes its recipes too).\nSearch: type to filter the list, the X on the left clears it.")
			: LOCTEXT("BrowserInfo2", "Unlock: click the icon, instantly and free.\nSearch: type to filter the list, the X on the left clears it.\nMAM: a locked research tree shows an \"Unlock research tree\" button at the top left. It unlocks the tree as if you had found its item, after that its research can be unlocked there as usual."))],
		RiskButton);
}

TSharedRef<SWidget> SPTMenu::MakeRiskPanel()
{
	return MakeSidePanel(LOCTEXT("RiskTitle", "Unresearch: risk"), FText::GetEmpty(), [this]() { bUnresearchRiskOpen = false; },
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(STextBlock).Font(Font(FontSize::Body)).ColorAndOpacity(FSlateColor(TextNormal)).AutoWrapText(true)
			.Text(LOCTEXT("RiskText", "The game itself can not take back a research or milestone. Unresearching removes the unlock and its recipes, but things that depend on it can break: buildings you already placed, recipes set in machines, later milestones or scripted events.\n\nSome of it can stay broken in your save.\n\nMake a backup save before you unresearch anything. Use it at your own risk."))
		], Danger);
}

#undef LOCTEXT_NAMESPACE
