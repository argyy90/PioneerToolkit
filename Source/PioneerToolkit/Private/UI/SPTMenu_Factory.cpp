// Factory page and its side panels: fill / trash list, unlimited length, vehicle speed, node purity, depot upload.
// Part of SPTMenu: the menu is split by page, the window itself and the shared building blocks are in SPTMenu.cpp.
#include "UI/SPTMenuInternal.h"

#define LOCTEXT_NAMESPACE "PioneerToolkit"

using namespace PTStyle;
using namespace PTMenuUtil;

TSharedRef<SWidget> SPTMenu::MakeInfListPanel()
{
	SAssignNew(InfList, SVerticalBox);
	SAssignNew(InfFilterBox, SVerticalBox)
	+ SVerticalBox::Slot().AutoHeight()
	[
		SNew(SBorder).BorderImage(OutlineBox()).Padding(1.f).BorderBackgroundColor(FSlateColor(ControlOutline))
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
					SNew(STextBlock).Text(Option.IsValid() ? Option->Label : FText::GetEmpty()).Font(Font(FontSize::Body)).ColorAndOpacity(FSlateColor(Fixed::TextNormal)) // the open list is always dark
				];
			})
			.OnSelectionChanged_Lambda([this](TSharedPtr<FPTInfTypeOption> Option, ESelectInfo::Type Info)
			{
				if (Info == ESelectInfo::Direct || !Option.IsValid()) return; // set by RebuildInfList itself
				InfListFilter = Option->Type;
				InfListRevision = -1; // rebuilt before the next frame, not inside the click
			})
			[
				SAssignNew(InfTypeComboText, STextBlock).Font(Font(FontSize::Body, true)).ColorAndOpacity(FSlateColor(TextNormal))
			]
		]
	]
	+ SVerticalBox::Slot().AutoHeight().Padding(0.f, Spacing::Block, 0.f, 0.f)
	[
		SAssignNew(InfStopTypeBox, SBox)
	];

	return MakeSidePanel(LOCTEXT("GrpFillTrash", "Fill / trash"), LOCTEXT("InfListInfo3", "Shows every machine, container and vehicle that is kept full or emptied.\nDropdown: show only one kind of machine.\nX: stops this one. Stop all of a type: below the dropdown."), [this]() { bInfListPanelOpen = false; },
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Section)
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
		]);
}

TSharedRef<SWidget> SPTMenu::MakePanelButton(const FText& Label, const FText& Tooltip, bool* OpenFlag, TFunction<void()> OnOpen)
{
	if (IsPanelInPage(OpenFlag)) return SNullWidget::NullWidget; // ring: the panel is a card of the page
	TSharedPtr<SBorder> Box;
	TSharedPtr<STextBlock> Text;
	TSharedRef<SWidget> Result = SNew(SBox).WidthOverride(80.f).HeightOverride(28.f)
		[
			SAssignNew(Box, SBorder)
			.BorderImage(ControlFrame())
			.Padding(1.f)
			[
				SNew(SButton)
				.ButtonStyle(&DarkButton())
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				.ContentPadding(0.f)
				.ToolTipText(Tooltip)
				.OnClicked_Lambda([this, OpenFlag, OnOpen]()
				{
					const bool bOpen = !*OpenFlag; CloseSidePanels(); *OpenFlag = bOpen; CloseInfoPopup();
					if (bOpen && OnOpen) OnOpen();
					RefreshStateVisuals();
					return FReply::Handled();
				})
				[
					FitText(SAssignNew(Text, STextBlock).Text(Label).Font(Font(FontSize::Body, true)))
				]
			]
		];
	AddAccentOnOff(Box, Text, [OpenFlag]() { return *OpenFlag; });
	return Result;
}

TSharedRef<SWidget> SPTMenu::MakeVehSpeedPanel(int32 Kind)
{
	// one check box per group; unchecking the last one turns the row off (no "last one" lock here)
	auto Row = [this](int32 Index, const FText& Name, const FText& Desc, const TArray<FString>& Icons)
	{
		return MakeLockedCheckRow(Name, Desc,
			[this, Index]() { const APTSubsystem* Sx = Sub(); return Sx && Sx->GetVehicleSpeedOption(Index); },
			[]() { return false; },
			[this, Index]() { if (APTSubsystem* Sx = Sub()) Sx->SetVehicleSpeedOption(Index, !Sx->GetVehicleSpeedOption(Index)); },
			Icons);
	};
	const bool bCurves = Kind == 0;
	return MakeSidePanel(bCurves ? LOCTEXT("VehCurves", "Full speed in curves") : LOCTEXT("VehSlopes", "Full speed uphill"),
		LOCTEXT("VehSpeedPanelInfo", "Checked: these get it while the switch is on.\nUnchecking both turns the switch off. Turning it on again checks both."),
		[this, Kind]() { bVehSpeedPanelOpen[Kind] = false; },
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Row)
		[
			Row(bCurves ? 0 : 1, LOCTEXT("VehSpeedVehicles", "Tractor, truck, explorer"),
				bCurves ? LOCTEXT("TipVehCurves", "Self-driving vehicles do not slow down in curves") : LOCTEXT("TipVehSlopes", "Self-driving vehicles barely slow down uphill"),
				{ TEXT("Desc_Truck_C"), TEXT("Desc_Tractor_C") })
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Row)
		[
			Row(bCurves ? 2 : 3, LOCTEXT("VehTrains", "Trains"),
				bCurves ? LOCTEXT("TipTrainCurves", "No extra friction on curved track") : LOCTEXT("TipTrainSlopes", "Trains barely slow down uphill"),
				{ TEXT("Desc_Locomotive_C") })
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, Spacing::Block, 0.f, 0.f)
		[
			MakeLegend({
				{ LOCTEXT("VehSpeedVehicles", "Tractor, truck, explorer"), bCurves ? LOCTEXT("TipVehCurves", "Self-driving vehicles do not slow down in curves") : LOCTEXT("TipVehSlopes", "Self-driving vehicles barely slow down uphill") },
				{ LOCTEXT("VehTrains", "Trains"), bCurves ? LOCTEXT("TipTrainCurves", "No extra friction on curved track") : LOCTEXT("TipTrainSlopes", "Trains barely slow down uphill") } })
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, Spacing::Block, 0.f, 0.f)
		[
			MakeNote(LOCTEXT("VehSpeedPanelNote", "Both unchecked: the switch turns off. Turning it on again checks both."))
		]);
}

TSharedRef<SWidget> SPTMenu::MakeNodePurityPanel()
{
	// only one purity at a time: clicking a row picks it (the picked one stays checked)
	auto Row = [this](int32 Purity, const FText& Name, const FText& Desc)
	{
		return MakeLockedCheckRow(Name, Desc,
			[this, Purity]() { const APTSubsystem* Sx = Sub(); return Sx ? Sx->GetNodePurityChoice() == Purity : Purity == 2; },
			[]() { return false; },
			[this, Purity]() { if (APTSubsystem* Sx = Sub()) Sx->SetNodePurityChoice(Purity); });
	};
	return MakeSidePanel(LOCTEXT("NodePurityPanelTitle", "All nodes"),
		LOCTEXT("NodePurityPanelInfo", "Pick the purity every resource node gets while \"All nodes\" is on. Only one at a time.\nWhile it is on, the nodes switch right away. While it is off, the pick is used the next time it is turned on."),
		[this]() { bNodePurityPanelOpen = false; },
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Row)[Row(0, LOCTEXT("PurityImpure", "Impure"), LOCTEXT("TipPurityImpure", "Every resource node becomes impure"))]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Row)[Row(1, LOCTEXT("PurityNormal", "Normal"), LOCTEXT("TipPurityNormal", "Every resource node becomes normal"))]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Row)[Row(2, LOCTEXT("PurityPure", "Pure"), LOCTEXT("TipPurityPure", "Every resource node becomes pure"))]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, Spacing::Block, 0.f, 0.f)
		[
			MakeNote(LOCTEXT("NodePurityPanelNote", "Only one at a time. Turning \"All nodes\" off restores the original purity."))
		]);
}

TSharedRef<SWidget> SPTMenu::MakeDepotUploadPanel()
{
	// only one tier at a time: clicking a row picks it (the picked one stays checked); belt icon, tier and its rate
	TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
	for (int32 Tier = 1; Tier <= 6; ++Tier)
	{
		const int32 Rate = APTSubsystem::GetBeltRate(Tier);
		Rows->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Row)
		[
			MakeLockedCheckRow(FText::Format(LOCTEXT("DepotTierRow", "Mk.{0}:  {1} / min"), FText::AsNumber(Tier), FText::AsNumber(Rate, &FNumberFormattingOptions::DefaultNoGrouping())),
				FText::Format(LOCTEXT("TipDepotTierRow", "The depot uploads {0} items per minute, like a Mk.{1} belt"), FText::AsNumber(Rate, &FNumberFormattingOptions::DefaultNoGrouping()), FText::AsNumber(Tier)),
				[this, Tier]() { const APTSubsystem* Sx = Sub(); return (Sx ? Sx->GetDepotUploadTier() : 6) == Tier; },
				[]() { return false; },
				[this, Tier]() { if (APTSubsystem* Sx = Sub()) Sx->SetDepotUploadTier(Tier); },
				{ FString::Printf(TEXT("Desc_ConveyorBeltMk%d_C"), Tier) })
		];
	}
	Rows->AddSlot().AutoHeight().Padding(0.f, Spacing::Block, 0.f, 0.f)
	[
		MakeNote(LOCTEXT("DepotUploadPanelNote", "Only one at a time. Turning \"Depot upload\" off gives the game's own speed back."))
	];
	return MakeSidePanel(LOCTEXT("DepotUploadPanelTitle", "Depot upload"),
		LOCTEXT("DepotUploadPanelInfo", "Pick how fast the dimensional depot uploads while \"Depot upload\" is on: the uploaders in the world and the upload from your inventory.\nAn uploader can not upload faster than its belt brings the items."),
		[this]() { bDepotUploadPanelOpen = false; },
		Rows);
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
				Sx->StopInfJobs(Stop); // saves once, not once per job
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

			InfList->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::ListRow)
			[
				SNew(SBorder)
				.BorderImage(RowBox())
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
							FitText(SNew(STextBlock).Text(Building).Font(Font(FontSize::Body, true)).ColorAndOpacity(FSlateColor(TextTitle)), HAlign_Left)
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							FitText(SNew(STextBlock).Text(ItemName).Font(Font(FontSize::Small)).ColorAndOpacity(FSlateColor(TextDim)), HAlign_Left)
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(bFill ? LOCTEXT("InfListFilling", "Filling") : LOCTEXT("InfListTrashing", "Trashing"))
						.Font(Font(FontSize::Small, true))
						.ColorAndOpacity(FSlateColor(bFill ? Good : Danger))
					]
					// stop this job (the row goes away before the next frame, the list follows the subsystem's revision)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f, 0.f, 0.f)
					[
						MakeCloseButton([this, JobInventory, JobSlot]()
						{
							if (APTSubsystem* Sx = Sub()) { if (UFGInventoryComponent* Inventory = JobInventory.Get()) Sx->SetInfMode(Inventory, JobSlot, EPTInfMode::None); }
						}, LOCTEXT("InfListStopTip", "Stop this one"), FontSize::Body)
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
		InfList->AddSlot().AutoHeight().Padding(0.f, Spacing::Block, 0.f, 0.f)[MakeNote(FText::Format(LOCTEXT("InfListPending2", "{0} saved jobs not found yet. If their building is gone, they are removed 2 minutes after loading."), FText::AsNumber(Pending)))];
	}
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
				SNew(SBox).WidthOverride(80.f).HeightOverride(28.f).Visibility(IsPanelInPage(TEXT("Length")) ? EVisibility::Collapsed : EVisibility::Visible)
				[
					SAssignNew(LengthTypesBox, SBorder)
					.BorderImage(ControlFrame())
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
							SAssignNew(LengthTypesText, STextBlock).Text(LOCTEXT("LengthTypes", "Types")).Font(Font(FontSize::Body, true))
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
			FitText(SNew(STextBlock).Text(LOCTEXT("BpFromWorld2", "Blueprints from another world")).Font(Font(FontSize::Body)).ColorAndOpacity(FSlateColor(IsMultiplayer() ? HostOnly : TextNormal)), HAlign_Left)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(21.f, 0.f, 0.f, 3.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 6.f, 0.f)
			[
				SNew(SBox).HeightOverride(30.f)
				[
					SNew(SBorder).BorderImage(OutlineBox()).Padding(1.f).BorderBackgroundColor(FSlateColor(ControlOutline))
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
								SNew(STextBlock).Text(SortingLabel(Option)).Font(Font(FontSize::Body)).ColorAndOpacity(FSlateColor(Fixed::TextNormal))
							];
						})
						.OnSelectionChanged_Lambda([this](TSharedPtr<FPTSavedSorting> Option, ESelectInfo::Type) { SortingChoice = Option; })
						[
							SNew(STextBlock).Font(Font(FontSize::Body, true)).ColorAndOpacity(FSlateColor(TextNormal))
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
			TrackAccent(SNew(STextBlock).Font(Font(FontSize::Body, true)).AutoWrapText(true)
			.Visibility_Lambda([this]() { return BlueprintStatus.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
			.Text_Lambda([this]() { return BlueprintStatus; }))
		]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("BlueprintsInfo6",
			"Host / single player only.\n"
			"Load: picks up blueprint files copied into the world's folder while playing. Also in the build menu (Blueprints tab), can be hidden.\n"
			"From another world: copies the blueprints this world lacks and loads them, nothing is overwritten. Categories come along if that world was loaded once with the toolkit."))]);

	AddAccentOnOff(LengthTypesBox, LengthTypesText, [this]() { return bLengthPanelOpen; });

	// "Depot upload: 1200 / min": the rate follows the side panel's pick (text set by state visuals, no binding)
	TFunction<bool()> DepotOn = PT_SUB_CALL(S->GetDepotUploadFast(), false);
	TFunction<void(bool)> SetDepot = PT_SUB_SET(SetDepotUploadFast);
	const FText DepotTip = LOCTEXT("TipDepotUpload", "The dimensional depot uploads at the speed chosen under Speed");
	TSharedPtr<STextBlock> DepotRateWord;
	TSharedRef<SWidget> DepotRow = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			MakeToggle(LOCTEXT("DepotUploadPrefix", "Depot upload:"), DepotOn, SetDepot, DepotTip)
		]
		// the rate belongs to the switch: clicking it switches too
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
		[
			SNew(SButton)
			.ButtonStyle(&FlatButton())
			.ContentPadding(FMargin(4.f, 4.f, 0.f, 4.f))
			.ToolTipText(DepotTip)
			.OnClicked_Lambda([this, DepotOn, SetDepot]()
			{
				SetDepot(!DepotOn());
				RefreshStateVisuals();
				return FReply::Handled();
			})
			[
				TrackAccent(SAssignNew(DepotRateWord, STextBlock).Font(Font(FontSize::Body, true)))
			]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			MakePanelButton(LOCTEXT("DepotUploadBtn", "Speed"), LOCTEXT("TipDepotUploadBtn", "Choose the speed: Mk.1 to Mk.6 belt"), &bDepotUploadPanelOpen)
		];
	for (int32 Tier = 1; Tier <= 6; ++Tier)
	{
		TWeakPtr<STextBlock> WeakWord = DepotRateWord;
		const FText Word = FText::Format(LOCTEXT("DepotRateWord", "{0} / min"), FText::AsNumber(APTSubsystem::GetBeltRate(Tier), &FNumberFormattingOptions::DefaultNoGrouping()));
		AddStateVisual([this, Tier]() { const APTSubsystem* S = Sub(); return (S ? S->GetDepotUploadTier() : 6) == Tier; },
			[WeakWord, Word](bool bOn, const FLinearColor&)
			{
				if (!bOn) return;
				if (TSharedPtr<STextBlock> T = WeakWord.Pin()) T->SetText(Word);
			});
	}

	TSharedRef<SWidget> Production = MakeGroup(LOCTEXT("GrpProduction", "Production"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("NoPower", "No power"), PT_SUB_CALL(S->GetNoPower(), false), PT_SUB_SET(SetNoPower), LOCTEXT("TipSetNoPower", "Machines run without power"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("NoFuel", "No fuel"), PT_SUB_CALL(S->GetNoFuel(), false), PT_SUB_SET(SetNoFuel), LOCTEXT("TipSetNoFuel", "Generators and vehicles run without fuel"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("SinkEverything", "Sink everything (AWESOME Sink)"), PT_SUB_CALL(S->GetSinkEverything(), false), PT_SUB_SET(SetSinkEverything), LOCTEXT("TipSetSinkEverything", "The AWESOME Sink takes every item"))]
		+ SVerticalBox::Slot().AutoHeight()[DepotRow]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("ProductionInfo2", "Sink everything: the AWESOME Sink also takes power shards, somersloops, hard drives, power slugs, creature parts and so on.\nDepot upload: dimensional depot uploaders and the upload from your inventory run at the speed of a belt (Mk.1 60 / min up to Mk.6 1200 / min, chosen under Speed). Off: the game's own speed (with its MAM upgrades). An uploader can not be faster than its belt. Host / single player only."))]);

	// "All nodes: Pure" etc.: the purity word follows the side panel's pick, in the colors of the Node Upgrade window
	// (impure red, normal yellow, pure green); text and color are set by state visuals, no binding
	TFunction<bool()> AllNodesOn = PT_SUB_CALL(S->GetAllNodesPurity() >= 0, false);
	TFunction<void(bool)> SetAllNodes = [this](bool b) { if (APTSubsystem* S = Sub()) S->SetAllNodesPurity(b ? S->GetNodePurityChoice() : S->GetAllNodesPurity(), b); };
	const FText AllNodesTip = LOCTEXT("TipAllNodesPurity", "Every resource node gets the purity chosen under Purity");
	TSharedPtr<STextBlock> PurityWord;
	TSharedRef<SWidget> AllNodesRow = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			MakeToggle(LOCTEXT("AllNodesPrefix", "All nodes:"), AllNodesOn, SetAllNodes, AllNodesTip)
		]
		// the word belongs to the switch: clicking it switches too
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
		[
			SNew(SButton)
			.ButtonStyle(&FlatButton())
			.ContentPadding(FMargin(4.f, 4.f, 0.f, 4.f))
			.ToolTipText(AllNodesTip)
			.OnClicked_Lambda([this, AllNodesOn, SetAllNodes]()
			{
				SetAllNodes(!AllNodesOn());
				RefreshStateVisuals();
				return FReply::Handled();
			})
			[
				SAssignNew(PurityWord, STextBlock).Font(Font(FontSize::Body, true))
			]
		];
	const FText PurityNames[3] = { LOCTEXT("PurityImpure", "Impure"), LOCTEXT("PurityNormal", "Normal"), LOCTEXT("PurityPure", "Pure") };
	const FLinearColor PurityColors[3] = { Danger, PTTheme::Readable(Hex(245, 190, 65)), Good };
	for (int32 Purity = 0; Purity < 3; ++Purity)
	{
		TWeakPtr<STextBlock> WeakWord = PurityWord;
		const FText Name = PurityNames[Purity];
		const FLinearColor Color = PurityColors[Purity];
		AddStateVisual([this, Purity]() { const APTSubsystem* S = Sub(); return S ? S->GetNodePurityChoice() == Purity : Purity == 2; },
			[WeakWord, Name, Color](bool bOn, const FLinearColor&)
			{
				if (!bOn) return;
				if (TSharedPtr<STextBlock> T = WeakWord.Pin()) { T->SetText(Name); T->SetColorAndOpacity(FSlateColor(Color)); }
			});
	}

	TSharedRef<SWidget> Nodes = MakeGroup(LOCTEXT("GrpNodes", "Resource nodes"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[AllNodesRow]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[MakePanelButton(LOCTEXT("NodePurityBtn", "Purity"), LOCTEXT("TipNodePurityBtn", "Choose impure, normal or pure"), &bNodePurityPanelOpen)]
		]
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("NodeUpgradeToggle", "Node Upgrade"), PT_SUB_CALL(S->GetNodeUpgradeEnabled(), true), PT_SUB_SET(SetNodeUpgradeEnabled), LOCTEXT("TipSetNodeUpgradeEnabled", "Upgrade node purity with the Node Upgrade key"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("ExtractorWorldGrid", "Extractors on the world grid"), PT_SUB_CALL(S->GetExtractorWorldGrid(), false), PT_SUB_SET(SetExtractorWorldGrid), LOCTEXT("TipSetExtractorWorldGrid", "Miners and other extractors on nodes are placed on the 1 m world grid, in line with foundations on the world grid"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("NodesInfo4", "All nodes: every node incl. oil, wells and geysers gets the purity chosen under Purity (impure, normal or pure, one at a time). Turning it off restores the original purity, also after switching between them. Node Upgrade is paused while one is on.\nNode Upgrade: look at a node or a machine on it and press its key (default Y, see Settings).\nPrices: Saved/PioneerToolkit_NodeCosts.json, 50 % back on downgrade. No cost makes it free.\nExtractors on the world grid: new miners, oil and well extractors and geothermal generators go to the nearest full meter of the world grid (at most 0.5 m per direction) instead of the middle of the node. They line up with foundations placed on the world grid (hold Ctrl). The height stays the same. Water extractors and existing machines do not change."))]);

	TSharedRef<SWidget> FillTrash = MakeGroup(LOCTEXT("GrpFillTrash", "Fill / trash"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeToggle(LOCTEXT("InfButtons", "Buttons on machine and container windows"),
				[this]() { APTSubsystem* S = Sub(); return !S || S->GetSettings().bInfButtons; },
				[this](bool b) { if (APTSubsystem* S = Sub()) S->SetInfButtons(b); })
		]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("InfButtonsInfo2", "Infinity: keeps a slot or container full.\nTrash: deletes its content.\nSaved: per save game.\nList: shows every machine, container and vehicle that is kept full or emptied; X there stops a single one.\nStop all: stops every fill and trash job."))]
		+ SVerticalBox::Slot().AutoHeight().Padding(21.f, 4.f, 0.f, 6.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Font(Font(FontSize::Body)).ColorAndOpacity(FSlateColor(TextNormal))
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
					.BorderImage(ControlFrame())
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
							SAssignNew(InfListText, STextBlock).Text(LOCTEXT("InfList", "List")).Font(Font(FontSize::Body, true))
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
			SNew(STextBlock).Font(Font(FontSize::Small)).ColorAndOpacity(FSlateColor(TextDim))
			.Text_Lambda([this]() { return FPlatformTime::Seconds() - MassUpgradeResultTime < 3.0 ? MassUpgradeResult : FText::GetEmpty(); })
		]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("MassUpgradeInfo",
			"Start: turn it on, then take the tool with Give (it is also in the item list).\n"
			"Use: put it in your hands, aim at a belt, lift, pipe, pump or power pole and left click.\n"
			"Window: everything connected, grouped by type. Pick a new tier per group (also lower ones), see the cost and what you get back, then Upgrade.\n"
			"Items: taken from your inventory and the dimensional depot; refunds that do not fit end up in a crate. No cost makes it free.\n"
			"To-do list: puts the needed parts on the game's to-do list.\n"
			"Off: takes the tool away again."))]);

	// one row per kind, the side panel picks vehicles and / or trains
	auto SpeedRow = [this](int32 Kind, const FText& Label, const FText& Tip)
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				MakeToggle(Label,
					[this, Kind]() { const APTSubsystem* S = Sub(); return S && S->GetVehicleSpeedRow(Kind); },
					[this, Kind](bool b) { if (APTSubsystem* S = Sub()) S->SetVehicleSpeedRow(Kind, b); }, Tip)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				MakePanelButton(LOCTEXT("LengthTypes", "Types"), LOCTEXT("TipVehSpeedTypes", "Choose vehicles and / or trains"), &bVehSpeedPanelOpen[Kind])
			];
	};
	TSharedRef<SWidget> Vehicles = MakeGroup(LOCTEXT("GrpVehicles", "Vehicles"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SpeedRow(0, LOCTEXT("VehCurves", "Full speed in curves"), LOCTEXT("TipVehSpeedCurves", "Self-driving vehicles and trains do not slow down in curves"))]
		+ SVerticalBox::Slot().AutoHeight()[SpeedRow(1, LOCTEXT("VehSlopes", "Full speed uphill"), LOCTEXT("TipVehSpeedSlopes", "Self-driving vehicles and trains barely slow down uphill"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("TrainStationsRun", "Train stations keep running"), PT_SUB_CALL(S->GetTrainStationsRun(), false), PT_SUB_SET(SetTrainStationsRun), LOCTEXT("TipSetTrainStationsRun", "Freight platforms keep taking in and giving out items and fluids while a train is loaded or unloaded"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("VehiclesInfo3",
			"Types: choose vehicles (self-driving tractors, trucks, explorers) and / or trains. Switching it on checks both, unchecking both turns it off.\n"
			"Curves (vehicles): self-driving trucks, tractors and explorers keep their speed in curves (they follow the path, they do not tip over).\n"
			"Curves (trains): no extra friction on curved track.\n"
			"Uphill: engine and air / rolling resistance 5x stronger together: same top speed on flat ground, uphill only a fifth of the slowdown.\n"
			"Still slowing down: at intersections, behind other vehicles and when arriving at a station (needed to stop and dock).\n"
			"Driving yourself: vehicles drive like normal, trains get the same values.\n"
			"Train stations keep running: belts and pipes of freight platforms no longer stop while a train is loaded or unloaded. Stations for trucks and tractors never stop in the game, they need no switch."))]);

	AddCard(TEXT("Building"), EPTCardPlace::Left, Building);
	AddCard(TEXT("Vehicles"), EPTCardPlace::Left, Vehicles);
	AddCard(TEXT("Blueprints"), EPTCardPlace::Left, BlueprintsCard);
	AddCard(TEXT("FillTrash"), EPTCardPlace::Right, FillTrash);
	AddCard(TEXT("Nodes"), EPTCardPlace::Right, Nodes);
	AddCard(TEXT("Production"), EPTCardPlace::Right, Production);
	AddCard(TEXT("MassUpgrade"), EPTCardPlace::Right, MassUpgrade);
	return ArrangePage(BuildingPage);
}

TSharedRef<SWidget> SPTMenu::MakeLengthTypeRow(int32 Type, const FText& Name, const FText& Desc, const TArray<FString>& IconClasses)
{
	return MakeLockedCheckRow(Name, Desc,
		[this, Type]() { const APTSubsystem* Sx = Sub(); return !Sx || Sx->IsLengthTypeShown(Type); },
		[this, Type]() { const APTSubsystem* Sx = Sub(); return Sx && Sx->IsLengthTypeShown(Type) && Sx->GetLengthTypeCount() <= 1; },
		[this, Type]() { if (APTSubsystem* Sx = Sub()) Sx->SetLengthTypeShown(Type, !Sx->IsLengthTypeShown(Type)); },
		IconClasses, [this]() { const APTSubsystem* Sx = Sub(); return Sx && Sx->GetBeltLengthUnlimited(); });
}

TSharedRef<SWidget> SPTMenu::MakeLengthPanel()
{
	return MakeSidePanel(LOCTEXT("LengthPanelTitle", "Unlimited length"), LOCTEXT("LengthPanelInfo", "Checked: these get no length limit while \"Unlimited length\" is on. Unchecked ones keep the normal limit of the game.\nAt least one always stays checked."), [this]() { bLengthPanelOpen = false; },
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Row)[MakeLengthTypeRow(0, LOCTEXT("LengthBelts", "Belts"), LOCTEXT("LengthBeltsDesc", "All conveyor belts"), { TEXT("Desc_ConveyorBeltMk1_C") })]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Row)[MakeLengthTypeRow(1, LOCTEXT("LengthPipes", "Pipes"), LOCTEXT("LengthPipesDesc", "All pipelines"), { TEXT("Desc_Pipeline_C"), TEXT("Desc_PipelineMK2_C") })]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Row)[MakeLengthTypeRow(2, LOCTEXT("LengthLifts", "Conveyor lifts"), LOCTEXT("LengthLiftsDesc", "All conveyor lifts"), { TEXT("Desc_ConveyorLiftMk1_C") })]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Row)[MakeLengthTypeRow(3, LOCTEXT("LengthWires", "Power wires"), LOCTEXT("LengthWiresDesc", "Between poles and power towers"), { TEXT("Desc_PowerLine_C"), TEXT("Desc_Wire_C") })]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Row)[MakeLengthTypeRow(4, LOCTEXT("LengthPaths", "Vehicle paths"), LOCTEXT("LengthPathsDesc", "Paths for tractors, trucks and explorers"), { TEXT("Desc_VehiclePath_Universal_C"), TEXT("Desc_VehiclePath_Truck_C"), TEXT("Desc_Truck_C") })]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Row)[MakeLengthTypeRow(5, LOCTEXT("LengthRails", "Railways"), LOCTEXT("LengthRailsDesc", "Built as normal track pieces"), { TEXT("Desc_RailroadTrack_C") })]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, Spacing::Block, 0.f, 0.f)
		[
			MakeLegend({
				{ LOCTEXT("LengthWires", "Power wires"), LOCTEXT("LengthWiresDesc", "Between poles and power towers") },
				{ LOCTEXT("LengthPaths", "Vehicle paths"), LOCTEXT("LengthPathsDesc", "Paths for tractors, trucks and explorers") },
				{ LOCTEXT("LengthRails", "Railways"), LOCTEXT("LengthRailsDesc", "Built as normal track pieces") } })
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, Spacing::Block, 0.f, 0.f)
		[
			MakeNote(LOCTEXT("LengthNote", "At least one always stays checked, so \"Unlimited length\" always does something."))
		]);
}

#undef LOCTEXT_NAMESPACE
