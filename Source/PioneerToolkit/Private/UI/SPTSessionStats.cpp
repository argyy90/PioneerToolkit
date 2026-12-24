#include "UI/SPTSessionStats.h"
#include "UI/PTTheme.h"

#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/SCanvas.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "UObject/UObjectIterator.h"
#include "UObject/UnrealType.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"

#include "Resources/FGItemDescriptor.h"
#include "Resources/FGBuildingDescriptor.h"
#include "Resources/FGVehicleDescriptor.h"
#include "Buildables/FGBuildable.h"
#include "FGVehicle.h"

#include "PTLog.h"
#include "PTSessionStats.h"
#include "PTSubsystem.h"
#include "UI/PTStyle.h"

#define LOCTEXT_NAMESPACE "PioneerToolkit"

using namespace PTStyle;

namespace
{
	constexpr double StatsRefreshSeconds = 2.0;
	constexpr double StatsRequestSeconds = 3.0;
	constexpr float StatsRowHeight = 26.f;
	constexpr float StatsIconSize = 22.f;

	FText StatsNumber(int64 Value)
	{
		return FText::AsNumber(Value);
	}

	/** 2h 14m / 14m / 0m */
	FText StatsDuration(int32 Seconds)
	{
		Seconds = FMath::Max(0, Seconds);
		const int32 Hours = Seconds / 3600;
		const int32 Minutes = (Seconds / 60) % 60;
		return Hours > 0
			? FText::Format(LOCTEXT("StatsHoursMinutes", "{0}h {1}m"), FText::AsNumber(Hours), FText::AsNumber(Minutes))
			: FText::Format(LOCTEXT("StatsMinutes", "{0}m"), FText::AsNumber(Minutes));
	}

	/** 850 m / 12.4 km */
	FText StatsDistance(double Meters)
	{
		if (Meters < 1000.0) return FText::Format(LOCTEXT("StatsMeters", "{0} m"), FText::AsNumber(FMath::FloorToInt(Meters)));
		FNumberFormattingOptions Options;
		Options.MinimumFractionalDigits = 1;
		Options.MaximumFractionalDigits = 1;
		return FText::Format(LOCTEXT("StatsKilometers", "{0} km"), FText::AsNumber(Meters / 1000.0, &Options));
	}

	/** more than one player in this world (the game runs as a listen server also when playing alone) */
	bool StatsMultiplayer(const APTSubsystem* S)
	{
		const UWorld* World = S ? S->GetWorld() : nullptr;
		const AGameStateBase* GS = World ? World->GetGameState() : nullptr;
		return GS && GS->PlayerArray.Num() > 1;
	}

	/** Build_ConveyorBeltMk1_C -> ConveyorBeltMk1 (classes without a build descriptor) */
	FText StatsClassName(const UClass* Class)
	{
		if (!Class) return FText::GetEmpty();
		if (const FTextProperty* Prop = FindFProperty<FTextProperty>(Class, TEXT("mDisplayName")))
		{
			const FText Name = Prop->GetPropertyValue_InContainer(Class->GetDefaultObject());
			if (!Name.IsEmpty()) return Name;
		}
		FString Name = Class->GetName();
		Name.RemoveFromEnd(TEXT("_C"));
		for (const TCHAR* Prefix : { TEXT("Build_"), TEXT("BP_"), TEXT("Desc_") }) Name.RemoveFromStart(Prefix);
		return FText::FromString(Name.Replace(TEXT("_"), TEXT(" ")));
	}
}

SPTSessionStats::~SPTSessionStats()
{
}

void SPTSessionStats::Construct(const FArguments& InArgs)
{
	Subsystem = InArgs._Subsystem;
	SetVisibility(EVisibility::Collapsed);
	for (TArray<FRow>& List : Lists) List.Reserve(PTSessionStats::MaxListEntries);

	const auto GameNumber = [this](TFunction<int64(const FPTStatsData&)> Get)
	{
		return [this, Get]() { return bHaveGameStats ? StatsNumber(Get(Shown())) : FText::FromString(TEXT("-")); };
	};

	// six tiles: playtime, built, produced, sink points, deaths, distance
	TSharedRef<SHorizontalBox> TileRow = SNew(SHorizontalBox);
	auto AddTile = [&TileRow](TSharedRef<SWidget> Tile, bool bLast)
	{
		TileRow->AddSlot().FillWidth(1.f).Padding(0.f, 0.f, bLast ? 0.f : Spacing::Section, 0.f)[Tile];
	};
	AddTile(MakeTile(LOCTEXT("StatsTilePlaytime", "Playtime"),
		[this]()
		{
			const APTSubsystem* S = Subsystem.Get();
			return StatsDuration(S ? (bWholeSave ? S->GetSavePlaySeconds() : S->GetSessionPlaySeconds()) : 0);
		},
		[this]() { return bWholeSave ? LOCTEXT("StatsTilePlaytimeSave", "whole save") : LOCTEXT("StatsTilePlaytimeSession", "since loading"); }), false);
	AddTile(MakeTile(LOCTEXT("StatsTileBuilt", "Built"), GameNumber([](const FPTStatsData& D) { return D.Built; }),
		[this]()
		{
			if (!bHaveGameStats) return FText::GetEmpty();
			const APTSubsystem* S = Subsystem.Get();
			// multiplayer: what you built yourself
			if (StatsMultiplayer(S)) return FText::Format(LOCTEXT("StatsTileBuiltYou", "you: {0}"), StatsNumber(Shown().MyBuilt));
			return FText::Format(LOCTEXT("StatsTileDismantled", "dismantled: {0}"), StatsNumber(Shown().Dismantled));
		}), false);
	AddTile(MakeTile(LOCTEXT("StatsTileProduced", "Items produced"), GameNumber([](const FPTStatsData& D) { return D.Produced; }),
		[this]() { return bWholeSave ? LOCTEXT("StatsTileDeathsSaveSub", "counted since 2.0.1") : LOCTEXT("StatsTileProducedSub", "by machines"); }), false);
	AddTile(MakeTile(LOCTEXT("StatsTileSink", "Sink points"), GameNumber([](const FPTStatsData& D) { return D.SinkPoints; }),
		[]() { return LOCTEXT("StatsTileSinkSub", "AWESOME Sink"); }), false);
	AddTile(MakeTile(LOCTEXT("StatsTileDeaths", "Deaths"),
		[this]() { return StatsNumber(bWholeSave ? PTSessionStats::GetSaveDeaths() : PTSessionStats::GetSessionDeaths()); },
		[this]()
		{
			return bWholeSave ? LOCTEXT("StatsTileDeathsSaveSub", "counted since 2.0.1")
				: FText::Format(LOCTEXT("StatsTileDeathsSub", "in this save: {0}"), StatsNumber(PTSessionStats::GetSaveDeaths()));
		}), false);
	AddTile(MakeTile(LOCTEXT("StatsTileDistance", "Distance"),
		[this]()
		{
			double Meters = 0.0;
			for (int32 Kind = 0; Kind < PTSessionStats::NumMoveKinds; ++Kind)
			{
				Meters += bWholeSave ? PTSessionStats::GetSaveMeters(Kind) : PTSessionStats::GetSessionMeters(Kind);
			}
			return StatsDistance(Meters);
		},
		[this]() { return bWholeSave ? LOCTEXT("StatsTileDeathsSaveSub", "counted since 2.0.1") : LOCTEXT("StatsTileDistanceSub", "foot, air and vehicles"); }), true);

	// tabs
	TSharedRef<SWidget> ProductionTab =
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, Spacing::Card * 0.5f, 0.f)
		[
			MakeListCard(LOCTEXT("StatsListProduced", "Produced"), ListProduced, LOCTEXT("StatsListProducedEmpty", "Nothing produced yet"))
		]
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(Spacing::Card * 0.5f, 0.f, 0.f, 0.f)
		[
			MakeListCard(LOCTEXT("StatsListPerMinute", "Per minute right now"), ListPerMinute, LOCTEXT("StatsListPerMinuteEmpty", "No production in the last minute"))
		];
	TSharedRef<SWidget> BuildingTab = MakeListCard(LOCTEXT("StatsListBuilt", "Built with the build gun"), ListBuilt, LOCTEXT("StatsListBuiltEmpty", "Nothing built yet"));

	SAssignNew(Tabs, SWidgetSwitcher)
	+ SWidgetSwitcher::Slot()[ProductionTab]
	+ SWidgetSwitcher::Slot()[BuildingTab]
	+ SWidgetSwitcher::Slot()[MakePioneerTab()];

	TSharedRef<SWidget> Window =
		SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(WindowOutline)).Padding(1.f)
		.OnMouseButtonDown_Lambda([](const FGeometry&, const FPointerEvent&) { return FReply::Handled(); })
		[
			SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(ContentBg)).Padding(0.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[MakeTopLine()]
				// title line (drag to move): name, this session | whole save, close
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(FLinearColor::Transparent)).Padding(FMargin(16.f, 10.f, 12.f, 6.f))
					.Cursor(EMouseCursor::GrabHand)
					.OnMouseButtonDown_Lambda([this](const FGeometry&, const FPointerEvent& MouseEvent) { return StartDrag(MouseEvent); })
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 14.f, 0.f)
						[
							SNew(STextBlock).Font(Font(14, true)).ColorAndOpacity(FSlateColor(TextTitle)).Text(LOCTEXT("StatsTitle", "Session statistics"))
						]
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
						[
							SNew(STextBlock).Font(Font(FontSize::Small)).ColorAndOpacity(FSlateColor(Warning)).AutoWrapText(true)
							.Text_Lambda([this]()
							{
								if (bNoServerMod) return LOCTEXT("StatsNoServerMod", "The server does not have Pioneer Toolkit: only playtime, deaths and distance");
								if (!bHaveGameStats) return LOCTEXT("StatsWaiting", "Waiting for the numbers...");
								return FText::GetEmpty();
							})
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							MakeScopeButton(false, LOCTEXT("StatsScopeSession", "This session"), LOCTEXT("StatsScopeSessionTip", "Since this save was loaded (multiplayer: since you joined)"))
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 12.f, 0.f)
						[
							MakeScopeButton(true, LOCTEXT("StatsScopeSave", "Whole save"), LOCTEXT("StatsScopeSaveTip", "Everything counted in this save.\nThe toolkit counts items produced, deaths and distance per session name: after loading an older save, what you play again counts twice."))
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							MakeCloseButton([this]() { if (APTSubsystem* S = Subsystem.Get()) S->CloseSessionStats(); else Close(); }, LOCTEXT("AltClose", "Close"), FontSize::Title)
						]
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(16.f, 4.f, 16.f, Spacing::Card)[TileRow]
				// tab buttons
				+ SVerticalBox::Slot().AutoHeight().Padding(16.f, 0.f, 16.f, Spacing::Section)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)[MakeTabButton(0, LOCTEXT("StatsTabProduction", "Production"))]
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)[MakeTabButton(1, LOCTEXT("StatsTabBuilding", "Building"))]
					+ SHorizontalBox::Slot().AutoWidth()[MakeTabButton(2, LOCTEXT("StatsTabPioneer", "Pioneer"))]
				]
				+ SVerticalBox::Slot().FillHeight(1.f).Padding(16.f, 0.f, 16.f, 16.f)[Tabs.ToSharedRef()]
			]
		];

	ChildSlot
	[
		SNew(SCanvas)
		.Visibility(EVisibility::SelfHitTestInvisible)
		+ SCanvas::Slot()
		.Position(TAttribute<FVector2D>::CreateLambda([this]() { return AreaPos; }))
		.Size(TAttribute<FVector2D>::CreateLambda([this]() { return AreaSize; }))
		[
			Window
		]
	];
}

FLinearColor SPTSessionStats::Accent() const
{
	const APTSubsystem* S = Subsystem.Get();
	return PTTheme::Readable(S ? S->GetSettings().Accent : DefaultAccent);
}

TSharedRef<SWidget> SPTSessionStats::MakeTile(const FText& Label, TFunction<FText()> Value, TFunction<FText()> Sub)
{
	return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(GroupOutline)).Padding(1.f)
		[
			SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(GroupBg)).Padding(FMargin(12.f, 8.f, 12.f, 9.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock).Font(Font(FontSize::Small, true)).ColorAndOpacity(FSlateColor(TextMuted)).Text(Label).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 1.f)
				[
					SNew(STextBlock).Font(Font(18, true)).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
					.ColorAndOpacity_Lambda([this]() { return FSlateColor(Accent()); })
					.Text_Lambda([Value]() { return Value(); })
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock).Font(Font(FontSize::Tiny)).ColorAndOpacity(FSlateColor(TextDim)).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
					.Text_Lambda([Sub]() { return Sub(); })
				]
			]
		];
}

TSharedRef<SWidget> SPTSessionStats::MakeListCard(const FText& Title, EList List, const FText& EmptyText)
{
	// rows made once: row i shows line i of the list or is collapsed
	TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
	for (int32 i = 0; i < PTSessionStats::MaxListEntries; ++i)
	{
		Rows->AddSlot().AutoHeight()
		[
			SNew(SBox).HeightOverride(StatsRowHeight)
			.Visibility_Lambda([this, List, i]() { return Lists[List].IsValidIndex(i) ? EVisibility::Visible : EVisibility::Collapsed; })
			[
				SNew(SBorder).BorderImage(RowBox()).Padding(FMargin(6.f, 0.f))
				.BorderBackgroundColor(FSlateColor(i % 2 == 0 ? ControlBg : FLinearColor::Transparent))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
					[
						SNew(STextBlock).Font(Font(FontSize::Small)).ColorAndOpacity(FSlateColor(TextDim)).MinDesiredWidth(18.f)
						.Text(FText::AsNumber(i + 1))
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
					[
						SNew(SBox).WidthOverride(StatsIconSize).HeightOverride(StatsIconSize)
						[
							SNew(SImage).DesiredSizeOverride(FVector2D(StatsIconSize, StatsIconSize))
							.Image_Lambda([this, List, i]() { return Lists[List].IsValidIndex(i) && Lists[List][i].Brush ? Lists[List][i].Brush : White(); })
							.ColorAndOpacity_Lambda([this, List, i]() { return FSlateColor(Lists[List].IsValidIndex(i) && Lists[List][i].Brush ? FLinearColor::White : FLinearColor::Transparent); })
						]
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
					[
						SNew(STextBlock).Font(Font(FontSize::Body)).ColorAndOpacity(FSlateColor(TextNormal)).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
						.Text_Lambda([this, List, i]() { return Lists[List].IsValidIndex(i) ? Lists[List][i].Name : FText::GetEmpty(); })
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(STextBlock).Font(Font(FontSize::Body, true)).ColorAndOpacity(FSlateColor(TextTitle))
						.Text_Lambda([this, List, i]() { return Lists[List].IsValidIndex(i) ? Lists[List][i].Value : FText::GetEmpty(); })
					]
				]
			]
		];
	}
	return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(GroupOutline)).Padding(1.f)
		[
			SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(GroupBg)).Padding(FMargin(10.f, 8.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Section)
				[
					SNew(STextBlock).Font(Font(FontSize::Body, true)).ColorAndOpacity(FSlateColor(TextTitle)).Text(Title)
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock).Font(Font(FontSize::Small)).ColorAndOpacity(FSlateColor(TextMuted)).AutoWrapText(true)
					.Visibility_Lambda([this, List]() { return Lists[List].Num() == 0 ? EVisibility::Visible : EVisibility::Collapsed; })
					.Text_Lambda([this, EmptyText]()
					{
						if (bNoServerMod) return LOCTEXT("StatsListNoServer", "Needs Pioneer Toolkit on the server");
						return bHaveGameStats ? EmptyText : LOCTEXT("StatsWaiting", "Waiting for the numbers...");
					})
				]
				+ SVerticalBox::Slot().FillHeight(1.f)
				[
					SNew(SScrollBox).ScrollBarThickness(FVector2D(4.f, 4.f))
					+ SScrollBox::Slot().Padding(0.f, 0.f, 6.f, 0.f)[Rows]
				]
			]
		];
}

TSharedRef<SWidget> SPTSessionStats::MakeInfoRow(const FText& Label, TFunction<FText()> Value)
{
	return SNew(SBox).HeightOverride(StatsRowHeight)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
			[
				SNew(STextBlock).Font(Font(FontSize::Body)).ColorAndOpacity(FSlateColor(TextNormal)).Text(Label).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(STextBlock).Font(Font(FontSize::Body, true)).ColorAndOpacity(FSlateColor(TextTitle))
				.Text_Lambda([Value]() { return Value(); })
			]
		];
}

TSharedRef<SWidget> SPTSessionStats::MakePioneerTab()
{
	auto Meters = [this](int32 Kind)
	{
		return [this, Kind]() { return StatsDistance(bWholeSave ? PTSessionStats::GetSaveMeters(Kind) : PTSessionStats::GetSessionMeters(Kind)); };
	};
	auto Game = [this](TFunction<int64(const FPTStatsData&)> Get)
	{
		return [this, Get]() { return bHaveGameStats ? StatsNumber(Get(Shown())) : FText::FromString(TEXT("-")); };
	};
	auto Card = [](const FText& Title, TSharedRef<SWidget> Content) -> TSharedRef<SWidget>
	{
		return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(GroupOutline)).Padding(1.f)
			[
				SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(GroupBg)).Padding(FMargin(12.f, 8.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Section)
					[
						SNew(STextBlock).Font(Font(FontSize::Body, true)).ColorAndOpacity(FSlateColor(TextTitle)).Text(Title)
					]
					+ SVerticalBox::Slot().AutoHeight()[Content]
				]
			];
	};
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Top).Padding(0.f, 0.f, Spacing::Card * 0.5f, 0.f)
		[
			Card(LOCTEXT("StatsCardTravel", "On the way"),
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[MakeInfoRow(LOCTEXT("StatsFoot", "On foot"), Meters(0))]
				+ SVerticalBox::Slot().AutoHeight()[MakeInfoRow(LOCTEXT("StatsAir", "In the air (jetpack, hover pack, flying)"), Meters(1))]
				+ SVerticalBox::Slot().AutoHeight()[MakeInfoRow(LOCTEXT("StatsVehicle", "Vehicles, trains, hypertubes, ziplines"), Meters(2))]
				+ SVerticalBox::Slot().AutoHeight()[MakeInfoRow(LOCTEXT("StatsDeathsRow", "Deaths"),
					[this]() { return StatsNumber(bWholeSave ? PTSessionStats::GetSaveDeaths() : PTSessionStats::GetSessionDeaths()); })]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, Spacing::Block, 0.f, 0.f)
				[
					SNew(STextBlock).Font(Font(FontSize::Small)).ColorAndOpacity(FSlateColor(TextMuted)).AutoWrapText(true)
					.Text(LOCTEXT("StatsTravelInfo", "Counted by Pioneer Toolkit on this computer, per save (since 2.0.1). Teleports do not count."))
				])
		]
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Top).Padding(Spacing::Card * 0.5f, 0.f, 0.f, 0.f)
		[
			Card(LOCTEXT("StatsCardHands", "By hand"),
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[MakeInfoRow(LOCTEXT("StatsCrafted", "Crafted by hand"), Game([](const FPTStatsData& D) { return D.Crafted; }))]
				+ SVerticalBox::Slot().AutoHeight()[MakeInfoRow(LOCTEXT("StatsPickedUp", "Picked up"), Game([](const FPTStatsData& D) { return D.PickedUp; }))]
				+ SVerticalBox::Slot().AutoHeight()[MakeInfoRow(LOCTEXT("StatsMyBuilt", "Built by you"), Game([](const FPTStatsData& D) { return D.MyBuilt; }))]
				+ SVerticalBox::Slot().AutoHeight()[MakeInfoRow(LOCTEXT("StatsMyDismantled", "Dismantled by you"), Game([](const FPTStatsData& D) { return D.MyDismantled; }))]
				+ SVerticalBox::Slot().AutoHeight()[MakeInfoRow(LOCTEXT("StatsKilled", "Creatures killed (everyone)"), Game([](const FPTStatsData& D) { return D.CreaturesKilled; }))])
		];
}

TSharedRef<SWidget> SPTSessionStats::MakeTabButton(int32 Tab, const FText& Label)
{
	return SNew(SBox).HeightOverride(30.f).MinDesiredWidth(130.f)
		[
			SNew(SButton)
			.ButtonStyle(&FlatButton())
			.IsFocusable(false)
			.ContentPadding(0.f)
			.OnClicked_Lambda([this, Tab]()
			{
				ActiveTab = Tab;
				if (Tabs.IsValid()) Tabs->SetActiveWidgetIndex(Tab);
				return FReply::Handled();
			})
			[
				SNew(SBorder).BorderImage(RowBox()).Padding(FMargin(14.f, 0.f)).HAlign(HAlign_Center).VAlign(VAlign_Center)
				.BorderBackgroundColor_Lambda([this, Tab]() { return FSlateColor(ActiveTab == Tab ? SidebarSelected : ControlBg); })
				[
					SNew(STextBlock).Font(Font(FontSize::Body, true)).Text(Label)
					.ColorAndOpacity_Lambda([this, Tab]() { return FSlateColor(ActiveTab == Tab ? Accent() : TextNormal); })
				]
			]
		];
}

TSharedRef<SWidget> SPTSessionStats::MakeScopeButton(bool bSave, const FText& Label, const FText& Tooltip)
{
	auto Chosen = [this, bSave]() { return bWholeSave == bSave; };
	return SNew(SBox).HeightOverride(26.f).MinDesiredWidth(110.f)
		[
			SNew(SButton)
			.ButtonStyle(&FlatButton())
			.IsFocusable(false)
			.ContentPadding(0.f)
			.ToolTipText(Tooltip)
			.OnClicked_Lambda([this, bSave]()
			{
				if (bWholeSave != bSave)
				{
					bWholeSave = bSave;
					Refresh(); // the lists of the other scope
				}
				return FReply::Handled();
			})
			[
				SNew(SBorder).BorderImage(RowBox()).Padding(FMargin(12.f, 0.f)).HAlign(HAlign_Center).VAlign(VAlign_Center)
				.BorderBackgroundColor_Lambda([this, Chosen]() { return FSlateColor(Chosen() ? Accent() : ControlBg); })
				[
					SNew(STextBlock).Font(Font(FontSize::Small, true)).Text(Label)
					.ColorAndOpacity_Lambda([this, Chosen]() { return FSlateColor(Chosen() ? PTTheme::OnAccent(Accent()) : TextMuted); })
				]
			]
		];
}

UClass* SPTSessionStats::DescriptorOf(UClass* BuildingClass)
{
	if (!bDescriptorsMade)
	{
		// once per window: every loaded build / vehicle descriptor and the class it places
		bDescriptorsMade = true;
		for (TObjectIterator<UClass> It; It; ++It)
		{
			UClass* Class = *It;
			if (!Class || Class->HasAnyClassFlags(CLASS_Abstract | CLASS_NewerVersionExists) || Class->GetName().StartsWith(TEXT("SKEL_")) || Class->GetName().StartsWith(TEXT("REINST_"))) continue;
			UClass* Placed = nullptr;
			if (Class->IsChildOf(UFGBuildingDescriptor::StaticClass())) Placed = UFGBuildingDescriptor::GetBuildableClass(Class).Get();
			else if (Class->IsChildOf(UFGVehicleDescriptor::StaticClass())) Placed = UFGVehicleDescriptor::GetVehicleClass(Class).Get();
			if (Placed && !Descriptors.Contains(Placed)) Descriptors.Add(Placed, TWeakObjectPtr<UClass>(Class));
		}
	}
	const TWeakObjectPtr<UClass>* Found = Descriptors.Find(BuildingClass);
	return Found ? Found->Get() : nullptr;
}

UClass* SPTSessionStats::IconFallbackFor(UClass* BuildingClass)
{
	// a parent class with a descriptor (variants), else the HUB for its built-in parts (biomass burner, terminal,
	// storage box, crafting bench: placed with the HUB, they have no build descriptor of their own)
	for (UClass* Super = BuildingClass ? BuildingClass->GetSuperClass() : nullptr; Super; Super = Super->GetSuperClass())
	{
		if (UClass* Desc = DescriptorOf(Super)) return Desc;
	}
	const FString Name = BuildingClass ? BuildingClass->GetName() : FString();
	if (!Name.Contains(TEXT("Integrated")) && !Name.Contains(TEXT("Hub"))) return nullptr;
	for (const TPair<const UClass*, TWeakObjectPtr<UClass>>& Pair : Descriptors)
	{
		const UClass* Placed = Pair.Key;
		if (Placed && Placed->GetName().StartsWith(TEXT("Build_TradingPost"))) return Pair.Value.Get();
	}
	return nullptr;
}

const FSlateBrush* SPTSessionStats::BrushFor(UClass* Class, bool bBuilding)
{
	if (!Class) return nullptr;
	if (const TSharedPtr<FSlateBrush>* Found = Brushes.Find(TWeakObjectPtr<UClass>(Class))) return Found->Get();
	UClass* Item = bBuilding ? DescriptorOf(Class) : Class;
	if (bBuilding && !Item) Item = IconFallbackFor(Class);
	UTexture2D* Texture = Item && Item->IsChildOf(UFGItemDescriptor::StaticClass()) ? UFGItemDescriptor::GetSmallIcon(Item) : nullptr;
	TSharedPtr<FSlateBrush> Brush;
	if (Texture)
	{
		Brush = MakeShared<FSlateBrush>();
		Brush->SetResourceObject(Texture);
		Brush->ImageSize = FVector2D(StatsIconSize, StatsIconSize);
	}
	Brushes.Add(TWeakObjectPtr<UClass>(Class), Brush); // also "no icon", so it is not looked up again
	return Brush.Get();
}

FText SPTSessionStats::NameFor(UClass* Class, bool bBuilding)
{
	if (!Class) return FText::GetEmpty();
	UClass* Item = bBuilding ? DescriptorOf(Class) : Class;
	if (Item && Item->IsChildOf(UFGItemDescriptor::StaticClass()))
	{
		const FText Name = UFGItemDescriptor::GetItemName(Item);
		if (!Name.IsEmpty()) return Name;
	}
	return StatsClassName(Class);
}

void SPTSessionStats::FillList(EList List, const TArray<FPTStatCount>& Lines, bool bBuildings, bool bPerMinute)
{
	TArray<FRow>& Rows = Lists[List];
	Rows.Reset();
	for (const FPTStatCount& Line : Lines)
	{
		UClass* Class = Line.Class.Get();
		if (!Class || Rows.Num() >= PTSessionStats::MaxListEntries) continue;
		FRow& Row = Rows.AddDefaulted_GetRef();
		Row.Brush = BrushFor(Class, bBuildings);
		Row.Name = NameFor(Class, bBuildings);
		// fluids are counted in liters by the game: shown as m³ like in the game's windows
		const bool bFluid = !bBuildings && Class->IsChildOf(UFGItemDescriptor::StaticClass()) && (UFGItemDescriptor::GetForm(Class) == EResourceForm::RF_LIQUID || UFGItemDescriptor::GetForm(Class) == EResourceForm::RF_GAS);
		const double Amount = bFluid ? Line.Count / 1000.0 : (double)Line.Count;
		FNumberFormattingOptions Options;
		Options.MaximumFractionalDigits = bFluid ? 1 : 0;
		const FText Number = FText::AsNumber(Amount, &Options);
		if (bPerMinute) Row.Value = bFluid ? FText::Format(LOCTEXT("StatsPerMinFluid", "{0} m³/min"), Number) : FText::Format(LOCTEXT("StatsPerMin", "{0}/min"), Number);
		else Row.Value = bFluid ? FText::Format(LOCTEXT("StatsFluid", "{0} m³"), Number) : Number;
	}
}

void SPTSessionStats::Refresh()
{
	APTSubsystem* S = Subsystem.Get();
	if (!S) return;
	bHaveGameStats = S->GetSessionStats(Session, Save, bNoServerMod);
	const FPTStatsData& D = Shown();
	FillList(ListProduced, bHaveGameStats ? D.ProducedItems : TArray<FPTStatCount>(), false, false);
	FillList(ListPerMinute, bHaveGameStats ? D.PerMinute : TArray<FPTStatCount>(), false, true);
	FillList(ListBuilt, bHaveGameStats ? D.BuiltClasses : TArray<FPTStatCount>(), true, false);
}

void SPTSessionStats::Open()
{
	bOpen = true;
	NextRefresh = 0.0;
	NextRequest = 0.0;
	SeenServerRevision = -1;
	if (APTSubsystem* S = Subsystem.Get()) S->RequestSessionStats(); // joined client: ask right away
	Refresh();
	SetVisibility(EVisibility::SelfHitTestInvisible); // only the window takes clicks
	UE_LOG(LogPioneerToolkit, Display, TEXT("Session statistics: opened"));
}

void SPTSessionStats::Close()
{
	if (!bOpen) return;
	bOpen = false;
	bDragging = false;
	SetVisibility(EVisibility::Collapsed);
	for (TArray<FRow>& List : Lists) List.Reset();
	Brushes.Reset(); // icons are loaded again next time (they belong to this world's classes)
	Descriptors.Reset();
	bDescriptorsMade = false;
}

bool SPTSessionStats::OwnsInput() const
{
	if (!bOpen || !FSlateApplication::IsInitialized()) return false;
	if (HasAnyUserFocusOrFocusedDescendants()) return true;
	const TSharedPtr<FSlateUser> User = FSlateApplication::Get().GetCursorUser();
	int32 Guard = 0;
	for (TSharedPtr<SWidget> W = User.IsValid() ? User->GetCursorCaptor() : nullptr; W.IsValid() && Guard++ < 64; W = W->GetParentWidget())
	{
		if (W.Get() == this) return true;
	}
	return false;
}

FReply SPTSessionStats::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	APTSubsystem* S = Subsystem.Get();
	const FKey Key = InKeyEvent.GetKey();
	if (S && !InKeyEvent.IsRepeat() && (Key == EKeys::Escape || S->IsBindingFor(PTBind::Menu, FPTKeyCombo(Key, InKeyEvent.GetModifierKeys())) || S->IsBindingFor(PTBind::Stats, FPTKeyCombo(Key, InKeyEvent.GetModifierKeys()))))
	{
		S->CloseSessionStats();
	}
	return FReply::Handled();
}

FReply SPTSessionStats::StartDrag(const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Handled();
	bDragging = true;
	DragStartCursor = FVector2D(MouseEvent.GetScreenSpacePosition());
	DragStartPos = AreaPos;
	return FReply::Handled();
}

void SPTSessionStats::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	if (!bOpen) return;
	APTSubsystem* S = Subsystem.Get();
	if (!S || !S->IsMenuOpen()) { Close(); return; } // closes with the toolkit menu

	// numbers: read again every 2 s; joined client: ask the server every 3 s, show its answer when it comes
	const double Now = FPlatformTime::Seconds();
	if (Now >= NextRequest)
	{
		NextRequest = Now + StatsRequestSeconds;
		S->RequestSessionStats();
	}
	if (Now >= NextRefresh || PTSessionStats::GetServerRevision() != SeenServerRevision)
	{
		NextRefresh = Now + StatsRefreshSeconds;
		SeenServerRevision = PTSessionStats::GetServerRevision();
		Refresh();
	}

	// centered until the player moves it by its title line
	const FVector2D Screen = AllottedGeometry.GetLocalSize();
	AreaSize = FVector2D(FMath::Min(1060.f, Screen.X * 0.95f), FMath::Min(700.f, Screen.Y * 0.9f));
	if (bDragging && FSlateApplication::IsInitialized())
	{
		FSlateApplication& App = FSlateApplication::Get();
		if (!App.GetPressedMouseButtons().Contains(EKeys::LeftMouseButton)) bDragging = false;
		else
		{
			const float Scale = FMath::Max(AllottedGeometry.Scale, 0.01f);
			AreaPos = DragStartPos + (FVector2D(App.GetCursorPos()) - DragStartCursor) / Scale;
			bPlaced = true;
		}
	}
	if (!bPlaced) AreaPos = FVector2D(FMath::RoundToFloat((Screen.X - AreaSize.X) * 0.5f), FMath::RoundToFloat((Screen.Y - AreaSize.Y) * 0.5f));
	AreaPos.X = FMath::Clamp(AreaPos.X, 80.f - AreaSize.X, FMath::Max(0.f, Screen.X - 80.f));
	AreaPos.Y = FMath::Clamp(AreaPos.Y, 0.f, FMath::Max(0.f, Screen.Y - 60.f));
}

#undef LOCTEXT_NAMESPACE
