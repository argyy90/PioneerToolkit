// Info box above the game's window of a freight platform, truck station or train station (1.1.7).
// Only reads values (they reach joined clients too). Which building: the top widget of the game's window stack
// (UFGGameUI::GetInteractWidgetStack, one array read every 0.25 s); texts are refreshed every 0.5 s while the box is shown.

#include "UI/SPTStationInfo.h"

#include "Buildables/FGBuildableDockingStation.h"
#include "Buildables/FGBuildableRailroadStation.h"
#include "Buildables/FGBuildableTrainPlatformCargo.h"
#include "FGInventoryComponent.h"
#include "FGPlayerController.h"
#include "FGRailroadSubsystem.h"
#include "FGRailroadTimeTable.h"
#include "FGRailroadVehicle.h"
#include "FGTrain.h"
#include "FGTrainStationIdentifier.h"
#include "Resources/FGItemDescriptor.h"
#include "UI/FGGameUI.h"
#include "UI/FGInteractWidget.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCanvas.h"
#include "Widgets/Text/STextBlock.h"

#include "PTSubsystem.h"
#include "PTPerf.h"
#include "UI/PTStyle.h"
#include "UI/PTWidgetUtil.h"

#define LOCTEXT_NAMESPACE "PioneerToolkit"

using namespace PTStyle;

namespace
{
	constexpr float BoxWidth = 300.f;
	constexpr double SampleEvery = 0.5;
	constexpr double SampleSpan = 120.0; // the change per minute is measured over the last two minutes at most
	constexpr double MinMeasure = 30.0;  // vehicles and trains move whole stacks at once: shorter spans jump wildly
	constexpr int32 MaxTrainLines = 10;

	FText Number(double Value, int32 MaxDecimals = 0)
	{
		FNumberFormattingOptions Options;
		Options.MinimumFractionalDigits = 0;
		Options.MaximumFractionalDigits = MaxDecimals;
		return FText::AsNumber(Value, &Options);
	}

	/** "45 s", "12 min", "3 h 5 min" */
	FText Duration(double Seconds)
	{
		Seconds = FMath::Max(0.0, Seconds);
		if (Seconds < 60.0) return FText::Format(LOCTEXT("SI_Seconds", "{0} s"), Number(FMath::RoundToDouble(Seconds)));
		const int64 Minutes = FMath::RoundToInt64(Seconds / 60.0);
		if (Minutes < 60) return FText::Format(LOCTEXT("SI_Minutes", "{0} min"), Number((double)Minutes));
		return FText::Format(LOCTEXT("SI_HoursMinutes", "{0} h {1} min"), Number((double)(Minutes / 60)), Number((double)(Minutes % 60)));
	}

	bool IsFluid(TSubclassOf<UFGItemDescriptor> Item)
	{
		const EResourceForm Form = Item ? UFGItemDescriptor::GetForm(Item) : EResourceForm::RF_INVALID;
		return Form == EResourceForm::RF_LIQUID || Form == EResourceForm::RF_GAS;
	}

	FText TrainStatusText(const AFGTrain* Train, const AFGTrainStationIdentifier* Here)
	{
		if (Train->IsDerailed()) return LOCTEXT("SI_TrainDerailed", "derailed");
		const AFGRailroadTimeTable* Table = Train->GetTimeTable();
		const bool bNextHere = Table && Table->IsValidStop(Table->GetCurrentStop()) && Table->GetStop(Table->GetCurrentStop()).Station == Here;
		if (Train->IsSelfDrivingEnabled())
		{
			switch (Train->GetSelfDrivingError())
			{
			case ESelfDrivingLocomotiveError::SDLE_NoPower: return LOCTEXT("SI_ErrNoPower", "no power");
			case ESelfDrivingLocomotiveError::SDLE_NoTimeTable: return LOCTEXT("SI_ErrNoTimeTable", "no timetable");
			case ESelfDrivingLocomotiveError::SDLE_InvalidNextStop: return LOCTEXT("SI_ErrInvalidStop", "next stop is invalid");
			case ESelfDrivingLocomotiveError::SDLE_InvalidLocomotivePlacement: return LOCTEXT("SI_ErrPlacement", "locomotive faces the wrong way");
			case ESelfDrivingLocomotiveError::SDLE_NoPath: return LOCTEXT("SI_ErrNoPath", "no path");
			case ESelfDrivingLocomotiveError::SDLE_StationUnreachable: return LOCTEXT("SI_ErrUnreachable", "station unreachable");
			case ESelfDrivingLocomotiveError::SDLE_StationUnreachableWithSignals: return LOCTEXT("SI_ErrSignals", "blocked by signals");
			case ESelfDrivingLocomotiveError::SDLE_LongWaitAtSignal: return LOCTEXT("SI_ErrLongWait", "waiting long at a signal");
			default: break;
			}
			if (bNextHere) return Train->IsDocked() ? LOCTEXT("SI_TrainDockedHere", "docked here") : LOCTEXT("SI_TrainComing", "on the way here");
			if (Train->IsDocked()) return LOCTEXT("SI_TrainDockedElsewhere", "docked at another station");
			return LOCTEXT("SI_TrainDriving", "on its route");
		}
		if (Train->GetTrainStatus() == ETrainStatus::TS_ManualDriving) return LOCTEXT("SI_TrainManual", "driven by a player");
		return LOCTEXT("SI_TrainParked", "parked (autopilot off)");
	}
}

void SPTStationInfo::Construct(const FArguments& InArgs)
{
	Subsystem = InArgs._Subsystem;
	SetVisibility(EVisibility::SelfHitTestInvisible);

	Box = SNew(SBox)
		.WidthOverride(BoxWidth)
		.Visibility(EVisibility::HitTestInvisible)
		[
			SNew(SBorder)
			.BorderImage(White())
			.BorderBackgroundColor(FSlateColor(WindowOutline))
			.Padding(1.f)
			[
				SNew(SBorder)
				.BorderImage(White())
				.BorderBackgroundColor(FSlateColor(WindowBg))
				.Padding(FMargin(10.f, 7.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)
					[
						SAssignNew(TitleText, STextBlock).Font(Font(FontSize::Body, true))
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SAssignNew(BodyText, STextBlock).Font(Font(FontSize::Body)).ColorAndOpacity(FSlateColor(TextNormal)).AutoWrapText(true)
					]
				]
			]
		];

	ChildSlot
	[
		SNew(SCanvas)
		.Visibility(EVisibility::SelfHitTestInvisible)
		+ SCanvas::Slot()
		.Position(TAttribute<FVector2D>::CreateLambda([this]() { return Position; }))
		.Size(TAttribute<FVector2D>::CreateLambda([this]() { return FVector2D(BoxWidth, Box.IsValid() ? Box->GetDesiredSize().Y : 0.f); }))
		[
			SNew(SBox)
			.Visibility_Lambda([this]() { return bVisible ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
			[
				Box.ToSharedRef()
			]
		]
	];
}

void SPTStationInfo::FindTarget()
{
	APTSubsystem* S = Subsystem.Get();
	AActor* Found = nullptr;
	UWidget* FoundAnchor = nullptr;
	EKind FoundKind = EKind::None;

	const AFGPlayerController* PC = S && S->GetSettings().bStationInfo ? Cast<AFGPlayerController>(S->GetLocalPlayerController()) : nullptr;
	UFGGameUI* GameUI = PC ? PC->GetGameUI() : nullptr;
	if (GameUI && GameUI->HasActiveInteractWidget())
	{
		static const FObjectPropertyBase* InteractProp = FindFProperty<FObjectPropertyBase>(UFGInteractWidget::StaticClass(), TEXT("mInteractObject"));
		const TArray<UFGInteractWidget*> Stack = GameUI->GetInteractWidgetStack();
		UFGInteractWidget* Top = Stack.Num() > 0 ? Stack.Last() : nullptr;
		AActor* Actor = (Top && InteractProp) ? Cast<AActor>(InteractProp->GetObjectPropertyValue_InContainer(Top)) : nullptr;
		if (Actor && PTWidgetUtil::IsShown(Top))
		{
			if (Actor->IsA<AFGBuildableTrainPlatformCargo>()) FoundKind = EKind::Cargo;
			else if (Actor->IsA<AFGBuildableDockingStation>()) FoundKind = EKind::Truck;
			else if (Actor->IsA<AFGBuildableRailroadStation>()) FoundKind = EKind::Station;
			if (FoundKind != EKind::None)
			{
				Found = Actor;
				FoundAnchor = PTWidgetUtil::FindWindow(Top);
			}
		}
	}

	if (Found != Building.Get())
	{
		Samples.Reset();
		LastBody.Reset();
		LastTitle.Reset();
		RefreshTimer = 0.f; // new building: texts right away
	}
	Building = Found;
	Kind = FoundKind;
	Anchor = FoundAnchor;
}

void SPTStationInfo::AddStorageLines(TArray<FText>& Lines, UFGInventoryComponent* Inventory)
{
	if (!Inventory) return;
	double Amount = 0.0, Capacity = 0.0;
	TSubclassOf<UFGItemDescriptor> AnyItem;
	const int32 Size = Inventory->GetSizeLinear();
	for (int32 i = 0; i < Size; ++i)
	{
		FInventoryStack Stack;
		Inventory->GetStackFromIndex(i, Stack);
		const TSubclassOf<UFGItemDescriptor> Item = Stack.HasItems() ? Stack.Item.GetItemClass() : nullptr;
		if (Item && !AnyItem) AnyItem = Item;
		Amount += Stack.NumItems;
		Capacity += Inventory->GetSlotSize(i, Item);
	}
	const bool bFluid = IsFluid(AnyItem);
	const double Scale = bFluid ? 0.001 : 1.0; // fluids are stored in liters, shown in m³

	const double Now = FPlatformTime::Seconds();
	if (Samples.Num() == 0 || Now - Samples.Last().Time >= SampleEvery - 0.05) Samples.Add({ Now, Amount });
	while (Samples.Num() > 2 && Now - Samples[0].Time > SampleSpan) Samples.RemoveAt(0, 1, EAllowShrinking::No);

	// fill / trash on this inventory (toolkit buttons): the content is held by the toolkit, a change means nothing
	if (const APTSubsystem* S = Subsystem.Get())
	{
		EPTInfMode Mode = S->GetInfMode(Inventory, -1);
		for (int32 i = 0; Mode == EPTInfMode::None && i < Size; ++i) Mode = S->GetInfMode(Inventory, i);
		if (Mode != EPTInfMode::None)
		{
			Lines.Add(Mode == EPTInfMode::Fill ? LOCTEXT("SI_KeptFull", "Kept full by Fill (toolkit)") : LOCTEXT("SI_KeptEmpty", "Emptied by Trash (toolkit)"));
			Samples.Reset();
			return;
		}
	}

	if (Capacity > 0.0)
	{
		const FText Unit = bFluid ? LOCTEXT("SI_UnitM3", "m³") : FText::GetEmpty();
		Lines.Add(FText::Format(LOCTEXT("SI_Filled", "Filled: {0} % ({1} / {2} {3})"),
			Number(100.0 * Amount / Capacity), Number(Amount * Scale), Number(Capacity * Scale), Unit));
	}

	const double Span = Samples.Num() >= 2 ? Samples.Last().Time - Samples[0].Time : 0.0;
	if (Span < MinMeasure)
	{
		Lines.Add(FText::Format(LOCTEXT("SI_MeasuringLeft", "Change: measuring ({0})..."), Duration(MinMeasure - Span)));
		return;
	}
	const double PerMinute = (Samples.Last().Amount - Samples[0].Amount) / Span * 60.0;
	const double Shown = PerMinute * Scale;
	if (FMath::Abs(Shown) < 0.5)
	{
		Lines.Add(FText::Format(LOCTEXT("SI_Steady", "Change (last {0}): none"), Duration(Span)));
		return;
	}
	FText Line = FText::Format(LOCTEXT("SI_Change", "Change (last {0}): {1}{2} / min"), Duration(Span), FText::FromString(Shown > 0 ? TEXT("+") : TEXT("")), Number(Shown, 1));
	if (Capacity > 0.0 && PerMinute > 0.0)
	{
		Line = FText::Format(LOCTEXT("SI_FullIn", "{0}, full in {1}"), Line, Duration((Capacity - Amount) / PerMinute * 60.0));
	}
	else if (PerMinute < 0.0)
	{
		Line = FText::Format(LOCTEXT("SI_EmptyIn", "{0}, empty in {1}"), Line, Duration(Amount / -PerMinute * 60.0));
	}
	Lines.Add(Line);
}

void SPTStationInfo::AddCargoLines(TArray<FText>& Lines)
{
	AFGBuildableTrainPlatformCargo* Platform = Cast<AFGBuildableTrainPlatformCargo>(Building.Get());
	if (!Platform) return;
	AddStorageLines(Lines, Platform->GetInventory());
	const AFGRailroadVehicle* Wagon = Platform->GetDockedActor();
	const AFGTrain* Train = Wagon ? Wagon->GetTrain() : nullptr;
	if (Train) Lines.Add(FText::Format(LOCTEXT("SI_DockedTrain", "Docked: {0}"), Train->GetTrainName()));
	else Lines.Add(LOCTEXT("SI_NoTrainDocked", "No train docked"));
}

void SPTStationInfo::AddTruckLines(TArray<FText>& Lines)
{
	AFGBuildableDockingStation* Station = Cast<AFGBuildableDockingStation>(Building.Get());
	if (!Station) return;
	AddStorageLines(Lines, Station->GetInventory());

	// items per minute and fuel per minute: the game's window shows them itself
	if (UFGInventoryComponent* Fuel = Station->GetFuelInventory())
	{
		const APTSubsystem* S = Subsystem.Get();
		if (S && (S->GetInfMode(Fuel, 0) == EPTInfMode::Fill || S->GetInfMode(Fuel, -1) == EPTInfMode::Fill))
		{
			Lines.Add(LOCTEXT("SI_FuelUnlimited", "Fuel: unlimited (Fill)"));
			return;
		}
		int32 FuelItems = 0;
		TArray<FInventoryStack> Stacks;
		Fuel->GetInventoryStacks(Stacks);
		for (const FInventoryStack& Stack : Stacks) FuelItems += Stack.NumItems;
		const float FuelPerSecond = Station->GetVehicleFuelConsumptionRate();
		if (FuelItems <= 0)
		{
			Lines.Add(LOCTEXT("SI_NoFuelHere", "No fuel at this station (vehicles refuel at another one)"));
		}
		else if (FuelPerSecond > KINDA_SMALL_NUMBER)
		{
			Lines.Add(FText::Format(LOCTEXT("SI_FuelLastsShort", "Fuel lasts about {0}"), Duration(FuelItems / FuelPerSecond)));
		}
		else
		{
			Lines.Add(LOCTEXT("SI_FuelNoUseShort", "Fuel lasts: no fuel use known yet"));
		}
	}
}

void SPTStationInfo::AddStationLines(TArray<FText>& Lines)
{
	AFGBuildableRailroadStation* Station = Cast<AFGBuildableRailroadStation>(Building.Get());
	const AFGTrainStationIdentifier* Here = Station ? Station->GetStationIdentifier() : nullptr;
	AFGRailroadSubsystem* Railroad = Station ? AFGRailroadSubsystem::Get(Station->GetWorld()) : nullptr;
	if (!Here || !Railroad) return;

	TArray<AFGTrain*> Trains;
	Railroad->GetAllTrains(Trains);
	TArray<FText> TrainLines;
	int32 Count = 0;
	for (const AFGTrain* Train : Trains)
	{
		const AFGRailroadTimeTable* Table = Train ? Train->GetTimeTable() : nullptr;
		if (!Table) continue;
		TArray<FTimeTableStop> Stops;
		Table->GetStops(Stops);
		if (!Stops.ContainsByPredicate([Here](const FTimeTableStop& Stop) { return Stop.Station == Here; })) continue;
		++Count;
		if (TrainLines.Num() < MaxTrainLines)
		{
			TrainLines.Add(FText::Format(LOCTEXT("SI_TrainLine", "{0}: {1}"), Train->GetTrainName(), TrainStatusText(Train, Here)));
		}
	}
	if (Count == 0)
	{
		Lines.Add(LOCTEXT("SI_NoTrains", "No train has this station in its timetable"));
		return;
	}
	Lines.Add(FText::Format(LOCTEXT("SI_TrainCount", "Trains with this stop: {0}"), Number(Count)));
	Lines.Append(TrainLines);
	if (Count > TrainLines.Num()) Lines.Add(FText::Format(LOCTEXT("SI_MoreTrains", "... and {0} more"), Number(Count - TrainLines.Num())));
}

void SPTStationInfo::Refresh()
{
	TArray<FText> Lines;
	FText Title;
	switch (Kind)
	{
	case EKind::Cargo: Title = LOCTEXT("SI_TitleCargo", "Toolkit: freight platform"); AddCargoLines(Lines); break;
	case EKind::Truck: Title = LOCTEXT("SI_TitleTruck", "Toolkit: truck station"); AddTruckLines(Lines); break;
	case EKind::Station: Title = LOCTEXT("SI_TitleStation", "Toolkit: train station"); AddStationLines(Lines); break;
	default: break;
	}

	const FText Joined = FText::Join(FText::FromString(TEXT("\n")), Lines);
	const FString Body = Joined.ToString();
	if (Body != LastBody && BodyText.IsValid())
	{
		LastBody = Body;
		BodyText->SetText(Joined);
	}
	if (TitleText.IsValid())
	{
		if (Title.ToString() != LastTitle)
		{
			LastTitle = Title.ToString();
			TitleText->SetText(Title);
		}
		if (const APTSubsystem* S = Subsystem.Get()) TitleText->SetColorAndOpacity(FSlateColor(S->GetSettings().Accent));
	}
}

void SPTStationInfo::Place(const FGeometry& AllottedGeometry)
{
	bVisible = false;
	UWidget* Window = Anchor.Get();
	if (Kind == EKind::None || !Window || !Building.IsValid() || !Box.IsValid()) return;

	FVector2D Pos, Size;
	if (!PTWidgetUtil::GetLocalRect(Window, AllottedGeometry, Pos, Size)) return;
	const FVector2D Screen = AllottedGeometry.GetLocalSize();
	const float Height = Box->GetDesiredSize().Y;

	// right of the window, at its top; no room: left of it; else below it (the top of the screen holds the time bar)
	FVector2D Want(Pos.X + Size.X + 10.f, Pos.Y);
	if (Want.X + BoxWidth > Screen.X - 4.f)
	{
		Want.X = Pos.X - BoxWidth - 10.f;
		if (Want.X < 4.f) Want = FVector2D(Pos.X + Size.X - BoxWidth, Pos.Y + Size.Y + 8.f);
	}
	Want.X = FMath::Clamp(Want.X, 4.0, FMath::Max(4.0, Screen.X - BoxWidth - 4.0));
	Want.Y = FMath::Clamp(Want.Y, 4.0, FMath::Max(4.0, Screen.Y - Height - 4.0));
	Position = Want;
	bVisible = true;
}

void SPTStationInfo::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	PTPerf::FScope PerfScope(PTPerf::StationInfo);
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	FindTimer -= InDeltaTime;
	if (FindTimer <= 0.f)
	{
		FindTimer = 0.25f;
		FindTarget();
	}
	if (Kind == EKind::None)
	{
		bVisible = false;
		return;
	}
	RefreshTimer -= InDeltaTime;
	if (RefreshTimer <= 0.f)
	{
		RefreshTimer = (float)SampleEvery;
		Refresh();
	}
	Place(AllottedGeometry);
}

#undef LOCTEXT_NAMESPACE
