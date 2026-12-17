// Research page: the two research lists.
// Part of SPTMenu: the menu is split by page, the window itself and the shared building blocks are in SPTMenu.cpp.
#include "UI/SPTMenuInternal.h"
#include "FGSchematic.h"

#define LOCTEXT_NAMESPACE "PioneerToolkit"

using namespace PTStyle;
using namespace PTMenuUtil;

TSharedRef<SWidget> SPTMenu::MakeResearchPage()
{
	TSharedRef<SWidget> Times = MakeGroup(LOCTEXT("GrpResearchTime", "Research time"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("NoResearchTime", "No research time (MAM + HUB)"), PT_SUB_CALL(S->GetNoResearchTime(), false), PT_SUB_SET(SetNoResearchTime), LOCTEXT("TipSetNoResearchTime", "MAM research and HUB milestones finish at once"))]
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
	if (!bSchematicRowsDirty && Revision == SchematicRowsRevision && SchematicRowsFilter[0] == SchematicFilter && SchematicRowsFilter[1] == UnresearchFilter && HddRowsFilter == HddFilter) return;
	bSchematicRowsDirty = false;
	SchematicRowsRevision = Revision;
	SchematicRowsFilter[0] = SchematicFilter;
	SchematicRowsFilter[1] = UnresearchFilter;
	HddRowsFilter = HddFilter;
	SchematicRows[0].Reset();
	SchematicRows[1].Reset();
	HddRows.Reset();
	for (int32 i = 0; i < All.Num(); ++i)
	{
		const bool bUnlocked = S->IsSchematicUnlocked(All[i].Class);
		// hard drive shop: alternate recipes not unlocked yet
		if (!bUnlocked && All[i].Type == (uint8)ESchematicType::EST_Alternate && (HddFilter.IsEmpty() || All[i].SearchText.Contains(HddFilter)))
		{
			HddRows.Add(SchematicIndexPool[i]);
		}
		const FString& Filter = bUnlocked ? UnresearchFilter : SchematicFilter;
		if (!Filter.IsEmpty() && !All[i].SearchText.Contains(Filter)) continue;
		SchematicRows[bUnlocked ? 1 : 0].Add(SchematicIndexPool[i]);
	}
	for (const TSharedPtr<SListView<TSharedPtr<int32>>>& View : SchematicView)
	{
		if (View.IsValid()) View->RequestListRefresh();
	}
	if (HddView.IsValid()) HddView->RequestListRefresh();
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

	// "Risk" button in the title line of the researched list, "Hard drives" (shop) in the one of the browser
	TSharedPtr<SWidget> RiskButton;
	if (bUnlockedList)
	{
		RiskButton = MakeHeaderButton(LOCTEXT("RiskBtn", "Risk"), Danger, [this]() { return bUnresearchRiskOpen; },
			[this]() { const bool bOpen = !bUnresearchRiskOpen; CloseSidePanels(); bUnresearchRiskOpen = bOpen; }, LOCTEXT("RiskTip", "What can go wrong when unresearching"));
	}
	else
	{
		RiskButton = MakeHeaderButton(LOCTEXT("HddShopBtn", "Hard drives"), Warning, [this]() { return bHddShopOpen; },
			[this]() { const bool bOpen = !bHddShopOpen; CloseSidePanels(); bHddShopOpen = bOpen; HddStatus = FText::GetEmpty(); },
			LOCTEXT("HddShopTip", "Hard drive shop: spend a hard drive on the alternate recipe you want"));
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

TSharedRef<ITableRow> SPTMenu::MakeHddRow(int32 Index, const TSharedRef<STableViewBase>& Owner)
{
	APTSubsystem* S = Sub();
	if (!S || !S->GetSchematicList().IsValidIndex(Index) || !SchematicBrushes.IsValidIndex(Index))
	{
		return SNew(STableRow<TSharedPtr<int32>>, Owner).Style(&PlainRowStyle()).ShowSelection(false)[SNullWidget::NullWidget];
	}
	const FPTSchematicEntry& Entry = S->GetSchematicList()[Index];
	const TSharedPtr<FSlateBrush> Brush = SchematicBrushes[Index];
	const TSubclassOf<UFGSchematic> Schematic = Entry.Class;
	// alex: recipes whose requirements are missing can be bought too, the row only says so
	const bool bMissing = !UFGSchematic::AreSchematicDependenciesMet(Schematic, S);
	const FText Name = Entry.Name;
	TSharedRef<SWidget> MissingLine = bMissing
		? StaticCastSharedRef<SWidget>(SNew(STextBlock).Text(LOCTEXT("HddMissing", "Requirements not met yet")).Font(Font(FontSize::Tiny)).ColorAndOpacity(FSlateColor(TextDim)))
		: SNullWidget::NullWidget;
	auto OnClick = [this, Index, Schematic]()
	{
		if (HddArmed != Index) { HddArmed = Index; return FReply::Handled(); }
		HddArmed = INDEX_NONE;
		if (APTSubsystem* Sx = Sub()) HddStatus = Sx->BuyWithHardDrive(Schematic);
		return FReply::Handled();
	};

	return SNew(STableRow<TSharedPtr<int32>>, Owner)
		.Style(&PlainRowStyle())
		.ShowSelection(false)
		.Padding(FMargin(0.f, 0.f, 0.f, 4.f))
		[
			SNew(SButton)
			.ButtonStyle(&FlatButton())
			.ContentPadding(0.f)
			.ToolTipText(FText::Format(LOCTEXT("HddRowTip", "{0}\nClick twice: spend 1 hard drive"), Entry.Info))
			.OnClicked_Lambda(OnClick)
			[
				SNew(SBorder)
				.BorderImage(White())
				.BorderBackgroundColor(FSlateColor(ControlBg))
				.Padding(FMargin(4.f, 3.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
					[
						SNew(SBorder)
						.BorderImage(White())
						.Padding(1.f)
						.BorderBackgroundColor(FSlateColor(ControlOutline))
						[
							SNew(SImage).Image(Brush.Get()).DesiredSizeOverride(FVector2D(28.f, 28.f))
						]
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							// "Sure?" lambda like the unlock tiles: the row is reused, so it asks for its own index
							SNew(STextBlock).Font(Font(FontSize::Body, true)).AutoWrapText(true)
							.Text_Lambda([this, Index, Name]() { return HddArmed == Index ? NSLOCTEXT("PioneerToolkit", "T_Sure_Click_again", "Sure? Click again") : Name; })
							.ColorAndOpacity_Lambda([this, Index]() { return FSlateColor(HddArmed == Index ? Warning : TextTitle); })
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
			MissingLine
						]
					]
				]
			]
		];
}

TSharedRef<SWidget> SPTMenu::MakeHddShopPanel()
{
	SAssignNew(HddView, SListView<TSharedPtr<int32>>)
	.ListItemsSource(&HddRows)
	.SelectionMode(ESelectionMode::None)
	.OnGenerateRow_Lambda([this](TSharedPtr<int32> Row, const TSharedRef<STableViewBase>& Owner)
	{
		return MakeHddRow(Row.IsValid() ? *Row : INDEX_NONE, Owner);
	});

	return MakeSidePanel(LOCTEXT("HddShopTitle", "Hard drive shop"),
		LOCTEXT("HddShopInfo", "Pick any alternate recipe you do not have yet and spend one hard drive on it, instead of the random choice.\nHard drives analyzed in the MAM are used first, the game claims them as usual.\nRecipes whose requirements are missing can be bought too.\nUnlocks stay if you remove the mod."),
		[this]() { bHddShopOpen = false; HddArmed = INDEX_NONE; },
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Block)
		[
			TrackAccent(SNew(STextBlock).Font(Font(FontSize::Body, true))
			.Text_Lambda([this]() { const APTSubsystem* S = Sub(); return FText::Format(LOCTEXT("HddCount", "Hard drives: {0}"), FText::AsNumber(S ? S->GetHardDriveCount() : 0)); }))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Block)
		[
			MakeToggle(LOCTEXT("HddItems", "Also from inventory and depot"), PT_SUB_CALL(S->GetHardDriveShopItems(), false), PT_SUB_SET(SetHardDriveShopItems),
				LOCTEXT("TipHddItems", "Hard drives in your inventory or the Dimensional Depot can be spent too, without researching them in the MAM"))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Block)
		[
			MakeSearchBox(LOCTEXT("SearchHdd", "Search, e.g. Steel Screw"),
				[this](const FText& T) { HddFilter = T.ToString().TrimStartAndEnd().ToLower(); HddArmed = INDEX_NONE; }) // list follows in Tick
		]
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			HddView.ToSharedRef()
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, Spacing::Block, 0.f, 0.f)
		[
			SNew(STextBlock).Font(Font(FontSize::Body)).AutoWrapText(true).ColorAndOpacity(FSlateColor(TextNormal))
			.Text_Lambda([this]() { return HddStatus; })
		]);
}

#undef LOCTEXT_NAMESPACE
