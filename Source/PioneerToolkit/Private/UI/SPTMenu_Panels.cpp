// Side panels next to the window: filters, unresearch risk, unlimited length, time bar, language.
// Part of SPTMenu: the menu is split by page, the window itself and the shared building blocks are in SPTMenu.cpp.
#include "UI/SPTMenuInternal.h"
#include "UI/SPTIrisBuddy.h"

#define LOCTEXT_NAMESPACE "PioneerToolkit"

using namespace PTStyle;
using namespace PTMenuUtil;

namespace
{
	// small game icon of the first of these item descriptor classes that is loaded (nullptr while none is)
	UTexture2D* FindDescriptorIcon(const TArray<FString>& ClassNames)
	{
		for (const FString& Name : ClassNames)
		{
			UClass* Class = FindFirstObject<UClass>(*Name, EFindFirstObjectOptions::None);
			if (!Class || !Class->IsChildOf(UFGItemDescriptor::StaticClass())) continue;
			if (UTexture2D* Icon = UFGItemDescriptor::GetSmallIcon(TSubclassOf<UFGItemDescriptor>(Class))) return Icon;
		}
		return nullptr;
	}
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

TSharedRef<SWidget> SPTMenu::MakeCreatureOptionButton(int32 Kind, bool bNames, const FText& Label)
{
	auto IsOn = [this, Kind, bNames]() { const APTSubsystem* S = Sub(); return S && (bNames ? S->GetSettings().bCreatureNames[Kind] : S->GetSettings().bCreatureNumbers[Kind]); };
	return SNew(SBox).HeightOverride(28.f)
	[
		SNew(SBorder)
		.BorderImage(White())
		.Padding(1.f)
		.BorderBackgroundColor_Lambda([this, IsOn]() { return FSlateColor(IsOn() ? GetAccent() : ControlOutline); })
		[
			SNew(SButton)
			.ButtonStyle(&DarkButton())
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			.ContentPadding(0.f)
			.OnClicked_Lambda([this, Kind, bNames]()
			{
				if (APTSubsystem* S = Sub())
				{
					bool& Value = bNames ? S->GetSettings().bCreatureNames[Kind] : S->GetSettings().bCreatureNumbers[Kind];
					Value = !Value;
					S->SaveSettings();
				}
				return FReply::Handled();
			})
			[
				SNew(STextBlock).Text(Label).Font(Font(FontSize::Small, true))
				.ColorAndOpacity_Lambda([this, IsOn]() { return FSlateColor(IsOn() ? GetAccent() : TextDim); })
			]
		]
	];
}

void SPTMenu::RebuildCreatureFilter(bool bPassive)
{
	const int32 Index = bPassive ? 1 : 0;
	APTSubsystem* S = Sub();
	if (!S || !CreatureFilterList[Index].IsValid()) return;
	CreatureFilterList[Index]->ClearChildren();
	CreatureBrushes[Index].Reset();

	const TArray<FPTCreatureType> Types = S->GetCreatureTypes(bPassive);
	if (Types.Num() == 0)
	{
		CreatureFilterList[Index]->AddSlot().AutoHeight()[MakeNote(LOCTEXT("CreatureNone", "No creatures found."))];
		return;
	}
	for (const FPTCreatureType& Type : Types)
	{
		TSharedPtr<FSlateBrush> Brush = MakeShared<FSlateBrush>();
		Brush->SetResourceObject(Type.Icon);
		Brush->ImageSize = FVector2D(26.f, 26.f);
		CreatureBrushes[Index].Add(Brush);
		const FString ClassName = Type.ClassName;
		auto IsShown = [this, ClassName]() { const APTSubsystem* Sx = Sub(); return Sx && Sx->IsCreatureTypeShown(ClassName); };

		CreatureFilterList[Index]->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Row)
		[
			SNew(SButton)
			.ButtonStyle(&FlatButton())
			.ContentPadding(0.f)
			.OnClicked_Lambda([this, ClassName, IsShown]() { if (APTSubsystem* Sx = Sub()) Sx->SetCreatureTypeShown(ClassName, !IsShown()); return FReply::Handled(); })
			[
				SNew(SBorder)
				.BorderImage(White())
				.BorderBackgroundColor(FSlateColor(ControlBg))
				.Padding(FMargin(8.f, 3.f))
				[
					SNew(SHorizontalBox)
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
						SNew(SBox).WidthOverride(26.f).HeightOverride(26.f)
						[
							SNew(SImage).Image(Brush.Get())
							.Visibility(Type.Icon ? EVisibility::Visible : EVisibility::Hidden)
							.ColorAndOpacity_Lambda([IsShown]() { return FSlateColor(FLinearColor(1.f, 1.f, 1.f, IsShown() ? 1.f : 0.35f)); })
						]
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(STextBlock).Text(Type.Name).Font(Font(FontSize::Body))
						.ColorAndOpacity_Lambda([IsShown]() { return FSlateColor(IsShown() ? TextTitle : TextDim); })
					]
				]
			]
		];
	}
}

TSharedRef<SWidget> SPTMenu::MakeCreatureFilterPanel(bool bPassive)
{
	const int32 Index = bPassive ? 1 : 0;
	SAssignNew(CreatureFilterList[Index], SVerticalBox);

	return MakeSidePanel(bPassive ? LOCTEXT("CreatureFilterPassive", "Passive creature health") : LOCTEXT("CreatureFilterEnemy", "Enemy health"), FText::GetEmpty(), [this, Index]() { bCreatureFilterOpen[Index] = false; },
		SNew(SVerticalBox)
		// shown over the bar
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Section)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 4.f, 0.f)[MakeCreatureOptionButton(Index, true, LOCTEXT("CreatureNames", "Name"))]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(4.f, 0.f, 0.f, 0.f)[MakeCreatureOptionButton(Index, false, LOCTEXT("CreatureNumbers", "Health numbers"))]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Section)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 4.f, 0.f)
			[
				SNew(SBox).HeightOverride(28.f)[MakeButton(LOCTEXT("CreatureAll", "All"), [this, bPassive]() { if (APTSubsystem* S = Sub()) S->SetAllCreatureTypesShown(bPassive, true); })]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(4.f, 0.f, 0.f, 0.f)
			[
				SNew(SBox).HeightOverride(28.f)[MakeButton(LOCTEXT("CreatureNoneBtn", "None"), [this, bPassive]() { if (APTSubsystem* S = Sub()) S->SetAllCreatureTypesShown(bPassive, false); })]
			]
		]
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SNew(SScrollBox)
			.ScrollBarThickness(FVector2D(4.f, 4.f))
			+ SScrollBox::Slot()
			[
				CreatureFilterList[Index].ToSharedRef()
			]
		]);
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

TSharedRef<SWidget> SPTMenu::MakeLockedCheckRow(const FText& Name, const FText& Desc, TFunction<bool()> IsOn, TFunction<bool()> IsLast, TFunction<void()> Toggle,
	const TArray<FString>& IconClasses)
{
	// game icon (like the resource and collectible filters). The menu is built while loading, before the game may have
	// loaded the building: the icon is looked up when the row is drawn, once a second until it is found, then kept.
	TSharedPtr<SImage> IconImage;
	TSharedRef<SWidget> IconSlot = SNullWidget::NullWidget;
	if (IconClasses.Num() > 0)
	{
		TSharedRef<FSlateBrush> Brush = MakeShared<FSlateBrush>();
		Brush->ImageSize = FVector2D(26.f, 26.f);
		TSharedRef<double> NextTry = MakeShared<double>(0.0);
		IconSlot = SNew(SBox).WidthOverride(26.f).HeightOverride(26.f)
			[
				SAssignNew(IconImage, SImage)
				.Image_Lambda([Brush, NextTry, IconClasses]() -> const FSlateBrush*
				{
					if (!Brush->GetResourceObject() && FPlatformTime::Seconds() >= *NextTry)
					{
						*NextTry = FPlatformTime::Seconds() + 1.0;
						if (UTexture2D* Icon = FindDescriptorIcon(IconClasses)) Brush->SetResourceObject(Icon);
					}
					return Brush->GetResourceObject() ? &Brush.Get() : nullptr;
				})
			];
	}

	// check box row like the collectible filter; colors only change through RefreshStateVisuals.
	// IsLast: the only one still checked, it can not be unchecked (Toggle refuses it) and shows "last one"
	TSharedPtr<SBorder> Box;
	TSharedPtr<STextBlock> NameText, LockedText;
	TSharedRef<SWidget> Row = SNew(SButton)
		.ButtonStyle(&FlatButton())
		.ContentPadding(0.f)
		.ToolTipText(Desc.IsEmpty() ? TAttribute<FText>() : TAttribute<FText>(Desc))
		.OnClicked_Lambda([this, Toggle]()
		{
			Toggle();
			RefreshStateVisuals();
			return FReply::Handled();
		})
		[
			SNew(SBorder)
			.BorderImage(White())
			.BorderBackgroundColor(FSlateColor(ControlBg))
			.Padding(FMargin(8.f, 5.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
				[
					SNew(SBorder).BorderImage(White()).Padding(1.f).BorderBackgroundColor(FSlateColor(ControlOutline))
					[
						SAssignNew(Box, SBorder)
						.BorderImage(White())
						[
							SNew(SBox).WidthOverride(10.f).HeightOverride(10.f)
						]
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, IconImage.IsValid() ? 8.f : 0.f, 0.f)
				[
					IconSlot
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					// the description is the tooltip (too small to read under the name); panels list it below with MakeLegend
					FitText(SAssignNew(NameText, STextBlock).Text(Name).Font(Font(FontSize::Body)), HAlign_Left)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f, 0.f, 0.f)
				[
					SAssignNew(LockedText, STextBlock)
					.Text(LOCTEXT("TimeBarLocked", "last one"))
					.ToolTipText(LOCTEXT("TipTimeBarLocked", "At least one value stays shown"))
					.Font(Font(FontSize::Tiny))
					.ColorAndOpacity(FSlateColor(TextDim))
				]
			]
		];

	TWeakPtr<SBorder> WeakBox = Box;
	TWeakPtr<STextBlock> WeakName = NameText;
	TWeakPtr<STextBlock> WeakLocked = LockedText;
	TWeakPtr<SImage> WeakIcon = IconImage;
	AddStateVisual(MoveTemp(IsOn),
		[WeakBox, WeakName, WeakIcon](bool bOn, const FLinearColor& Accent)
		{
			if (TSharedPtr<SBorder> B = WeakBox.Pin()) B->SetBorderBackgroundColor(FSlateColor(bOn ? Accent : ControlBg));
			if (TSharedPtr<STextBlock> T = WeakName.Pin()) T->SetColorAndOpacity(FSlateColor(bOn ? TextTitle : TextDim));
			// unchecked: icon faded like in the other filter lists
			if (TSharedPtr<SImage> I = WeakIcon.Pin()) I->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 1.f, 1.f, bOn ? 1.f : 0.35f)));
		});
	// "last one": this is the only value left, it can not be unchecked (Hidden keeps the row layout as it is)
	AddStateVisual(MoveTemp(IsLast),
		[WeakLocked](bool bOn, const FLinearColor&)
		{
			if (TSharedPtr<STextBlock> T = WeakLocked.Pin()) T->SetVisibility(bOn ? EVisibility::Visible : EVisibility::Hidden);
		});
	return Row;
}

TSharedRef<SWidget> SPTMenu::MakeTimeBarPartRow(int32 Part, const FText& Name, const FText& Desc)
{
	return MakeLockedCheckRow(Name, Desc,
		[this, Part]() { const APTSubsystem* Sx = Sub(); return !Sx || Sx->IsTimeBarPartShown(Part); },
		[this, Part]() { const APTSubsystem* Sx = Sub(); return Sx && Sx->IsTimeBarPartShown(Part) && Sx->GetTimeBarPartCount() <= 1; },
		// the last value still shown stays on: SetTimeBarPartShown refuses to hide it
		[this, Part]() { if (APTSubsystem* Sx = Sub()) Sx->SetTimeBarPartShown(Part, !Sx->IsTimeBarPartShown(Part)); });
}

TSharedRef<SWidget> SPTMenu::MakeLengthTypeRow(int32 Type, const FText& Name, const FText& Desc, const TArray<FString>& IconClasses)
{
	return MakeLockedCheckRow(Name, Desc,
		[this, Type]() { const APTSubsystem* Sx = Sub(); return !Sx || Sx->IsLengthTypeShown(Type); },
		[this, Type]() { const APTSubsystem* Sx = Sub(); return Sx && Sx->IsLengthTypeShown(Type) && Sx->GetLengthTypeCount() <= 1; },
		[this, Type]() { if (APTSubsystem* Sx = Sub()) Sx->SetLengthTypeShown(Type, !Sx->IsLengthTypeShown(Type)); },
		IconClasses);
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

TSharedRef<SWidget> SPTMenu::MakeLanguageButton()
{
	// flag of the language shown now; click opens / closes the language panel
	return SNew(SButton)
		.ButtonStyle(&FlatButton())
		.ContentPadding(FMargin(2.f))
		.ToolTipText(LOCTEXT("LanguageTip", "Language"))
		.OnClicked_Lambda([this]()
		{
			const bool bOpen = !bLanguagePanelOpen;
			CloseSidePanels();
			bLanguagePanelOpen = bOpen;
			CloseInfoPopup();
			return FReply::Handled();
		})
		[
			SNew(SBorder)
			.BorderImage(White())
			.Padding(1.f)
			.BorderBackgroundColor_Lambda([this]() { return FSlateColor(bLanguagePanelOpen ? GetAccent() : FLinearColor::Transparent); })
			[
				SNew(SImage)
				.Image_Lambda([]() { const PTLoc::FLanguage* L = PTLoc::FindLanguage(PTLoc::GetActiveCode()); return Icon(L ? L->FlagIcon : FString(TEXT("flag_en"))); })
				.DesiredSizeOverride(FVector2D(24.f, 16.f))
			]
		];
}

TSharedRef<SWidget> SPTMenu::MakeLanguageRow(const FString& Setting, const FString& FlagIcon, TAttribute<FText> Name)
{
	auto IsChosen = [this, Setting]() { const APTSubsystem* S = Sub(); return S && S->GetLanguageSetting() == Setting; };
	// Auto row: the flag of the game's language
	TSharedRef<SImage> Flag = SNew(SImage).DesiredSizeOverride(FVector2D(30.f, 20.f));
	if (FlagIcon.IsEmpty())
	{
		Flag->SetImage(TAttribute<const FSlateBrush*>::CreateLambda([]() { const PTLoc::FLanguage* L = PTLoc::FindLanguage(PTLoc::GetGameLanguageCode()); return Icon(L ? L->FlagIcon : FString(TEXT("flag_en"))); }));
	}
	else
	{
		Flag->SetImage(Icon(FlagIcon));
	}
	return SNew(SBox).HeightOverride(34.f)
	[
		SNew(SBorder)
		.BorderImage(White())
		.Padding(1.f)
		.BorderBackgroundColor_Lambda([this, IsChosen]() { return FSlateColor(IsChosen() ? GetAccent() : ControlOutline); })
		[
			SNew(SButton)
			.ButtonStyle(&DarkButton())
			.ContentPadding(FMargin(8.f, 0.f))
			.VAlign(VAlign_Center)
			.OnClicked_Lambda([this, Setting]() { if (APTSubsystem* S = Sub()) S->SetLanguage(Setting); return FReply::Handled(); })
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
				[
					SNew(SBox).WidthOverride(30.f).HeightOverride(20.f)
					[
						Flag
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text(Name).Font(Font(FontSize::Body, true))
					.ColorAndOpacity_Lambda([this, IsChosen]() { return FSlateColor(IsChosen() ? GetAccent() : TextNormal); })
				]
			]
		]
	];
}

TSharedRef<SWidget> SPTMenu::MakeLanguagePanel()
{
	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	// Auto: follows the game's language (English when the toolkit does not have it)
	List->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Section)
	[
		// the flag in front shows which language the game runs in
		MakeLanguageRow(TEXT("auto"), FString(), LOCTEXT("LanguageAuto", "Auto"))
	];
	for (const PTLoc::FLanguage& L : PTLoc::GetLanguages())
	{
		List->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Block)[MakeLanguageRow(L.Code, L.FlagIcon, L.NativeName)];
	}

	return MakeSidePanel(LOCTEXT("LanguageTitle", "Language"), LOCTEXT("LanguageInfo", "Auto: the toolkit uses the language the game runs in (English if the toolkit does not have it).\nFlag: the toolkit always uses this language, whatever the game uses."), [this]() { bLanguagePanelOpen = false; },
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SNew(SScrollBox)
			+ SScrollBox::Slot()
			[
				List
			]
		]);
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

// dev tools register themselves from UI/SPTMenu_Dev.cpp; without that file there are none
TSharedRef<SWidget> (*SPTMenu::DevTools)(SPTMenu& Menu) = nullptr;

TSharedRef<SWidget> SPTMenu::MakeIrisChoiceButton(const FText& Label, const FText& Tip, TFunction<bool()> IsOn, TFunction<void()> OnClick)
{
	// one button of a choice row (player model, wings): readable text that wraps to a second line instead of shrinking
	TSharedPtr<SBorder> Box;
	TSharedPtr<STextBlock> Text;
	TSharedRef<SWidget> Result = SNew(SBox).HeightOverride(34.f)
	[
		SAssignNew(Box, SBorder)
		.BorderImage(White())
		.Padding(1.f)
		[
			SNew(SButton)
			.ButtonStyle(&DarkButton())
			.HAlign(HAlign_Fill)
			.VAlign(VAlign_Center)
			.ContentPadding(FMargin(3.f, 0.f))
			.ToolTipText(Tip)
			.OnClicked_Lambda([this, OnClick]() { OnClick(); RefreshStateVisuals(); return FReply::Handled(); })
			[
				SAssignNew(Text, STextBlock).Text(Label).Font(Font(FontSize::Body, true))
				.Justification(ETextJustify::Center).AutoWrapText(true)
			]
		]
	];
	AddAccentOnOff(Box, Text, IsOn);
	return Result;
}

TSharedRef<SWidget> SPTMenu::MakeIrisPlaceRow()
{
	// where Iris stands in the game: "Place" shows a frame to drag (lit while on), "Default" puts her back
	auto Buddy = [this]() -> SPTIrisBuddy* { APTSubsystem* S = Sub(); return S ? S->GetIrisBuddy() : nullptr; };
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 3.f, 0.f)
		[
			MakeIrisChoiceButton(LOCTEXT("IrisPlace", "Place on screen"),
				LOCTEXT("IrisPlaceTip", "Shows a frame for the room she needs: drag it where she should stand. Click again to finish."),
				[Buddy]() { const SPTIrisBuddy* B = Buddy(); return B && B->IsPlacing(); },
				[Buddy]() { if (SPTIrisBuddy* B = Buddy()) B->SetPlacing(!B->IsPlacing()); })
		]
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(3.f, 0.f, 0.f, 0.f)
		[
			MakeIrisChoiceButton(LOCTEXT("IrisPlaceReset", "Default place"),
				LOCTEXT("IrisPlaceResetTip", "Back to where she stands at first"),
				[]() { return false; },
				[this]() { if (APTSubsystem* S = Sub()) S->ResetIrisSpot(); })
		];
}

TSharedRef<SWidget> SPTMenu::MakeIrisTestPanel()
{
	// Iris settings (for everyone), grouped: in the game, player model, equipment, wings
	// (animation test buttons: dev tools, SPTMenu_Dev.cpp)
	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	auto Section = [&List](const FText& Title)
	{
		// thin line + title between the groups
		List->AddSlot().AutoHeight().Padding(0.f, Spacing::Section, 0.f, Spacing::Section)
		[
			SNew(SBox).HeightOverride(1.f)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(ControlOutline))]
		];
		List->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Block)
		[
			SNew(STextBlock).Font(Font(FontSize::Body, true)).ColorAndOpacity(FSlateColor(TextMuted)).Text(Title)
		];
	};
	// rose parts (once found), "In game" and where she stands
	List->AddSlot().AutoHeight()
	[
		MakeRoseSettings()
	];

	// Iris as the player model (PTPlayerModel.cpp): only the look on this PC, saved. -1 = the normal pioneer.
	// Short one-word labels (the title says what it is) so they stay readable in all languages
	Section(LOCTEXT("IrisModelTitle", "Player model"));
	auto Model = [this](const FText& Label, const FText& Tip, int32 Value) -> TSharedRef<SWidget>
	{
		return MakeIrisChoiceButton(Label, Tip,
			[this, Value]() { const APTSubsystem* S = Sub(); return S && S->GetIrisPlayerModel() == Value; },
			[this, Value]() { if (APTSubsystem* S = Sub()) S->SetIrisPlayerModel(Value); });
	};
	List->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Block)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 3.f, 0.f)
		[
			Model(LOCTEXT("IrisModelPioneer", "Pioneer"), LOCTEXT("IrisModelPioneerTip", "The normal pioneer of the game"), -1)
		]
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(3.f, 0.f, 3.f, 0.f)
		[
			Model(LOCTEXT("IrisModelSmallBtn", "Small"), LOCTEXT("IrisModelSmallTip", "You play as little Iris (third person and your arms). Only on your PC, other players see the pioneer."), 0)
		]
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(3.f, 0.f, 0.f, 0.f)
		[
			Model(LOCTEXT("IrisModelAdultBtn", "Grown-up"), LOCTEXT("IrisModelAdultTip", "You play as grown-up Iris (third person and your arms). Only on your PC, other players see the pioneer."), 1)
		]
	];
	List->AddSlot().AutoHeight()
	[
		MakeToggle(LOCTEXT("IrisPioneerMask", "Pioneer mask"), [this]() { const APTSubsystem* S = Sub(); return S && S->GetIrisPioneerMask(); },
			[this](bool b) { if (APTSubsystem* S = Sub()) S->SetIrisPioneerMask(b); },
			LOCTEXT("IrisPioneerMaskTip", "Only with Iris: the pioneer's helmet over her head. Off: you see her face."))
	];

	// equipment on the character (with or without Iris): off = not shown, it still works
	Section(LOCTEXT("IrisEquipTitle", "Show equipment"));
	auto AddEquipment = [this, &List](const FText& Label, const FText& Tip, int32 Slot)
	{
		List->AddSlot().AutoHeight()
		[
			MakeToggle(Label, [this, Slot]() { const APTSubsystem* S = Sub(); return !S || !S->GetHideEquipment(Slot); },
				[this, Slot](bool b) { if (APTSubsystem* S = Sub()) S->SetHideEquipment(Slot, !b); }, Tip)
		];
	};
	AddEquipment(LOCTEXT("IrisGasMask", "Gas mask"),
		LOCTEXT("IrisGasMaskTip", "Off: the gas mask (or other head equipment) is not shown on your character. Only the look, it still protects you."), 0);
	AddEquipment(LOCTEXT("IrisBackEquip", "Jetpack / hoverpack"),
		LOCTEXT("IrisBackEquipTip", "Off: the jetpack, hoverpack (or other back equipment) is not shown on your character. Only the look, it still works."), 1);
	AddEquipment(LOCTEXT("IrisLegEquip", "Blade Runners"),
		LOCTEXT("IrisLegEquipTip", "Off: the Blade Runners (or other leg equipment) are not shown on your character. Only the look, they still work."), 2);

	// wings instead of the jetpack / hoverpack on the back (PTIrisWings.h), with or without Iris, seen by the others.
	// Two rows of three so the names stay readable.
	Section(LOCTEXT("IrisWingsTitle", "Wings"));
	const FText WingsTip = LOCTEXT("IrisWingsTip", "Wings on your back while a jetpack or hoverpack is equipped, instead of its look. Flying works as before. The other players see them too. \"Jetpack / hoverpack\" off hides them as well.");
	auto Wing = [this, &WingsTip](const FText& Label, int32 Style) -> TSharedRef<SWidget>
	{
		return MakeIrisChoiceButton(Label, WingsTip,
			[this, Style]() { const APTSubsystem* S = Sub(); return S && S->GetIrisWings() == Style; },
			[this, Style]() { if (APTSubsystem* S = Sub()) S->SetIrisWings(Style); });
	};
	List->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 3.f, 0.f)[Wing(LOCTEXT("IrisWingsOff", "Off"), 0)]
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(3.f, 0.f, 3.f, 0.f)[Wing(LOCTEXT("IrisWingsAngel", "Angel"), 1)]
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(3.f, 0.f, 0.f, 0.f)[Wing(LOCTEXT("IrisWingsDevil", "Devil"), 2)]
	];
	List->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Section)
	[
		SNew(SHorizontalBox)
		// names of Astra's designs, the same in every language
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 3.f, 0.f)[Wing(LOCTEXT("IrisWingsVector", "Vector"), 3)]
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(3.f, 0.f, 3.f, 0.f)[Wing(LOCTEXT("IrisWingsPrism", "Prism"), 4)]
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(3.f, 0.f, 0.f, 0.f)[SNew(SSpacer)]
	];

	// public text, short: the rose and its tricks are only explained in the rose part of the panel, once found
	const FText Info = LOCTEXT("IrisInfo", "In game, Iris shows up now and then:\n• a tip about every half hour\n• cheers for milestones, research and the Space Elevator\n• a walk, tired late at night, a trip on fall damage\nNot while a menu is open.\n\nPlace on screen: drag the frame where she should stand.");
	// a nudge for those who have not found the easter egg yet (alex, 18.12.2026: Shift may be named here)
	const FText EggHint = LOCTEXT("IrisEggHint", "Surprise: hold Shift and click the logo (top left) 5 times quickly.");
	return MakeSidePanel(LOCTEXT("IrisTestTitle", "Iris"), FText::Join(FText::FromString(TEXT("\n\n")), Info, EggHint),
		[this]() { bIrisTestPanelOpen = false; if (APTSubsystem* S = Sub()) if (SPTIrisBuddy* B = S->GetIrisBuddy()) B->SetPlacing(false); },
		SNew(SScrollBox).ScrollBarThickness(FVector2D(4.f, 4.f)) + SScrollBox::Slot()[List]);
}

#undef LOCTEXT_NAMESPACE
