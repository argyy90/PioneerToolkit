#include "UI/SPTInfButtons.h"

#include "Buildables/FGBuildableGeneratorFuel.h"
#include "Buildables/FGBuildableDockingStation.h"
#include "Buildables/FGBuildableStorage.h"
#include "FGBuildablePowerBooster.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Text/STextBlock.h"
#include "FGInventoryComponent.h"
#include "Resources/FGItemDescriptor.h"
#include "UI/FGInteractWidget.h"
#include "Components/HorizontalBox.h"
#include "UObject/UObjectHash.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCanvas.h"

#include "PTLog.h"
#include "PTSubsystem.h"
#include "PTPerf.h"
#include "UI/PTStyle.h"
#include "UI/PTWidgetUtil.h"

using namespace PTStyle;

namespace
{
	constexpr float BtnW = 75.f;
	constexpr float FillH = 26.f;
	constexpr float TrashH = 14.f;
	constexpr float Gap = 1.f;
	constexpr float PickW = 13.f;
	constexpr float PairW = BtnW + PickW;
	constexpr float PickerW = 240.f;
	const FLinearColor FillOn = FLinearColor(0.05f, 0.45f, 0.08f);
	const FLinearColor TrashOn = FLinearColor(0.38f, 0.04f, 0.04f);

	/** DarkButton without its inner padding (it would squeeze the small icons away) */
	const FButtonStyle& TightButton()
	{
		static FButtonStyle Style = FButtonStyle(DarkButton()).SetNormalPadding(FMargin(0.f)).SetPressedPadding(FMargin(0.f, 1.f, 0.f, 0.f));
		return Style;
	}

	bool ContainsAny(const FString& Name, std::initializer_list<const TCHAR*> Parts)
	{
		for (const TCHAR* Part : Parts) if (Name.Contains(Part)) return true;
		return false;
	}

	/** slot widget of a machine window: holds an inventory of the building and a slot index */
	bool ReadSlotWidget(UUserWidget* Widget, const TArray<UFGInventoryComponent*>& Inventories, UFGInventoryComponent*& OutInventory, int32& OutSlot, FString& OutProps)
	{
		OutInventory = nullptr;
		OutSlot = INDEX_NONE;
		for (TFieldIterator<FObjectPropertyBase> It(Widget->GetClass()); It; ++It)
		{
			if (!It->PropertyClass || !It->PropertyClass->IsChildOf(UFGInventoryComponent::StaticClass())) continue;
			UFGInventoryComponent* Inventory = Cast<UFGInventoryComponent>(It->GetObjectPropertyValue_InContainer(Widget));
			if (Inventory && Inventories.Contains(Inventory))
			{
				OutInventory = Inventory;
				OutProps = It->GetName();
				break;
			}
		}
		if (!OutInventory) return false;
		for (TFieldIterator<FIntProperty> It(Widget->GetClass()); It; ++It)
		{
			if (!ContainsAny(It->GetName(), { TEXT("Idx"), TEXT("Index"), TEXT("Slot"), TEXT("idx"), TEXT("index"), TEXT("slot") })) continue;
			const int32 Value = It->GetPropertyValue_InContainer(Widget);
			if (!OutInventory->IsValidIndex(Value)) continue;
			OutSlot = Value;
			OutProps += TEXT(" / ") + It->GetName();
			return true;
		}
		return false;
	}

	/** all widgets below Root (nested widget trees included) */
	void CollectAllWidgets(UWidget* Widget, TArray<UWidget*>& Out, int32 Depth = 0)
	{
		if (!Widget || Depth > 40 || Out.Num() > 2000) return;
		Out.Add(Widget);
		if (UUserWidget* User = Cast<UUserWidget>(Widget))
		{
			if (User->WidgetTree) CollectAllWidgets(User->WidgetTree->RootWidget, Out, Depth + 1);
			return;
		}
		if (UPanelWidget* Panel = Cast<UPanelWidget>(Widget))
		{
			for (int32 i = 0; i < Panel->GetChildrenCount(); ++i) CollectAllWidgets(Panel->GetChildAt(i), Out, Depth + 1);
		}
	}

	/** container window: its own "Sort" button (the left one, the right one belongs to the player inventory) */
	UWidget* FindStorageSort(UUserWidget* Interact)
	{
		TArray<UWidget*> All;
		CollectAllWidgets(Interact, All);
		UWidget* Best = nullptr;
		float BestX = TNumericLimits<float>::Max();
		for (UWidget* Widget : All)
		{
			if (Widget == Interact) continue;
			const FString Name = Widget->GetName() + TEXT(" ") + Widget->GetClass()->GetName();
			if (!Name.Contains(TEXT("Sort"))) continue;
			const TSharedPtr<SWidget> Slate = Widget->GetCachedWidget();
			if (!Slate.IsValid() || !PTWidgetUtil::IsShown(Widget)) continue;
			const FGeometry& Geo = Slate->GetCachedGeometry();
			const FVector2D Size = FVector2D(Geo.GetLocalSize());
			if (Size.X < 40.f || Size.Y < 20.f || Size.X > 600.f) continue;
			const float X = Geo.GetAbsolutePosition().X;
			// the button itself rather than the row it sits in
			const bool bRow = Widget->IsA<UHorizontalBox>() || Name.Contains(TEXT("Hbox")) || Name.Contains(TEXT("HBox"));
			if (X < BestX - 1.f || (FMath::IsNearlyEqual(X, BestX, 1.f) && Best && !bRow))
			{
				BestX = X;
				Best = Widget;
			}
		}
		// only the row found: its first child is the button
		if (UHorizontalBox* Row = Cast<UHorizontalBox>(Best))
		{
			if (Row->GetChildrenCount() > 0 && Row->GetChildAt(0)) Best = Row->GetChildAt(0);
		}
		return Best;
	}

	/** largest shown widget whose name or class contains one of the parts (e.g. the water panel of a generator) */
	UWidget* FindNamedWidget(UUserWidget* Interact, std::initializer_list<const TCHAR*> Parts, FString& OutLog)
	{
		TArray<UWidget*> All;
		CollectAllWidgets(Interact, All);
		UWidget* Best = nullptr;
		float BestArea = 0.f;
		for (UWidget* Widget : All)
		{
			if (Widget == Interact) continue;
			const FString Name = Widget->GetName() + TEXT(" ") + Widget->GetClass()->GetName();
			if (!ContainsAny(Name, Parts)) continue;
			const TSharedPtr<SWidget> Slate = Widget->GetCachedWidget();
			if (!Slate.IsValid() || !PTWidgetUtil::IsShown(Widget)) continue;
			const FVector2D Size = FVector2D(Slate->GetCachedGeometry().GetLocalSize());
			OutLog += FString::Printf(TEXT("%s(%.0fx%.0f) "), *Widget->GetName(), Size.X, Size.Y);
			if (Size.X < 60.f || Size.Y < 40.f || Size.X > 700.f || Size.Y > 900.f) continue;
			if (Size.X * Size.Y > BestArea) { BestArea = Size.X * Size.Y; Best = Widget; }
		}
		return Best;
	}

	/** the big window inside an interact widget (first shown user widget with "Window" in its class name) */
	UWidget* FindWindow(UUserWidget* Interact)
	{
		TArray<UUserWidget*> All;
		PTWidgetUtil::CollectUserWidgets(Interact, All);
		for (UUserWidget* Widget : All)
		{
			if (!Widget->GetClass()->GetName().Contains(TEXT("Window"))) continue;
			const TSharedPtr<SWidget> Slate = Widget->GetCachedWidget();
			if (!Slate.IsValid()) continue;
			const FVector2D Size = FVector2D(Slate->GetCachedGeometry().GetLocalSize());
			if (Size.X > 150.f && Size.Y > 150.f && PTWidgetUtil::IsShown(Widget)) return Widget;
		}
		return Interact;
	}
}

void SPTInfButtons::Construct(const FArguments& InArgs)
{
	Subsystem = InArgs._Subsystem;
	SetVisibility(EVisibility::SelfHitTestInvisible);

	TSharedRef<SCanvas> Canvas = SNew(SCanvas).Visibility(EVisibility::SelfHitTestInvisible);
	for (int32 i = 0; i < MaxTargets; ++i)
	{
		Canvas->AddSlot()
			.Position(TAttribute<FVector2D>::CreateLambda([this, i]() { return Targets[i].Position; }))
			.Size(FVector2D(PairW, FillH + Gap + TrashH))
			[
				MakePair(i)
			];
	}
	// item list, right of the pair it belongs to
	Canvas->AddSlot()
		.Position(TAttribute<FVector2D>::CreateLambda([this]()
		{
			return Targets[FMath::Clamp(PickerIndex, 0, MaxTargets - 1)].Position + FVector2D(PairW + 6.f, 0.f);
		}))
		.Size(TAttribute<FVector2D>::CreateLambda([this]()
		{
			const int32 Rows = PickerList.IsValid() ? PickerList->NumSlots() : 0;
			return FVector2D(PickerW, FMath::Min(34.f + Rows * 26.f, 420.f));
		}))
		[
			MakePicker()
		];
	ChildSlot[Canvas];
}

int32 SPTInfButtons::GetMode(int32 Index) const
{
	const APTSubsystem* S = Subsystem.Get();
	const FTarget& T = Targets[Index];
	return S && T.Inventory.IsValid() ? (int32)S->GetInfMode(T.Inventory.Get(), T.Slot) : 0;
}

void SPTInfButtons::Toggle(int32 Index, int32 Mode)
{
	APTSubsystem* S = Subsystem.Get();
	FTarget& T = Targets[Index];
	if (!S || !T.Inventory.IsValid()) return;
	S->SetInfMode(T.Inventory.Get(), T.Slot, GetMode(Index) == Mode ? EPTInfMode::None : (EPTInfMode)Mode);
}

TSharedRef<SWidget> SPTInfButtons::MakePair(int32 Index)
{
	auto ButtonFrame = [this, Index](int32 Mode)
	{
		return FSlateColor(GetMode(Index) == Mode ? (Mode == 1 ? FLinearColor(0.2f, 0.85f, 0.25f) : FLinearColor(0.9f, 0.2f, 0.2f)) : WindowOutline);
	};

	return SNew(SBox)
		.Visibility_Lambda([this, Index]() { return Index < NumTargets && Targets[Index].bVisible ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)
			[
				SNew(SHorizontalBox)
				// fill: infinity + the item
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SBox).WidthOverride(BtnW).HeightOverride(FillH)
					.Visibility_Lambda([this, Index]() { return GetMode(Index) == 2 ? EVisibility::Hidden : EVisibility::Visible; })
					.ToolTipText(NSLOCTEXT("PioneerToolkit", "T_Fill_keeps_this_full_all_the_time", "Fill: keeps this full all the time"))
					[
						SNew(SBorder).BorderImage(White()).Padding(1.f)
						.BorderBackgroundColor_Lambda([ButtonFrame]() { return ButtonFrame(1); })
						[
							SNew(SButton)
							.ButtonStyle(&TightButton())
							.ButtonColorAndOpacity_Lambda([this, Index]() { return GetMode(Index) == 1 ? FillOn : FLinearColor::White; })
							.HAlign(HAlign_Center)
							.VAlign(VAlign_Center)
							.ContentPadding(FMargin(2.f, 0.f))
							.OnClicked_Lambda([this, Index]() { Toggle(Index, 1); return FReply::Handled(); })
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
								[
									SNew(SBox).WidthOverride(19.f).HeightOverride(19.f)
									[
										SNew(SImage).Image(Icon(TEXT("inf")))
										.ColorAndOpacity_Lambda([this, Index]() { return FSlateColor(GetMode(Index) == 1 ? FLinearColor(0.55f, 1.f, 0.55f) : TextNormal); })
									]
								]
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
								[
									SNew(SBox).WidthOverride(23.f).HeightOverride(23.f)
									[
										SNew(SImage)
										.Image_Lambda([this, Index]() -> const FSlateBrush* { return Targets[Index].BrushItem.IsValid() ? &Targets[Index].ItemBrush : nullptr; })
										.Visibility_Lambda([this, Index]() { return Targets[Index].BrushItem.IsValid() ? EVisibility::Visible : EVisibility::Hidden; })
									]
								]
							]
						]
					]
				]
				// item list button (generators, vehicles)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top)
				[
					SNew(SBox).WidthOverride(PickW).HeightOverride(FillH)
					.Visibility_Lambda([this, Index]() { return Targets[Index].bPicker ? EVisibility::Visible : EVisibility::Collapsed; })
					.ToolTipText(NSLOCTEXT("PioneerToolkit", "T_Choose_the_item", "Choose the item"))
					[
						SNew(SBorder).BorderImage(White()).Padding(1.f)
						.BorderBackgroundColor_Lambda([this, Index]()
						{
							const APTSubsystem* S = Subsystem.Get();
							const bool bChosen = S && S->GetInfChosen(Targets[Index].Inventory.Get(), Targets[Index].Slot);
							return FSlateColor(PickerIndex == Index || bChosen ? FLinearColor(0.95f, 0.55f, 0.15f) : WindowOutline);
						})
						[
							SNew(SButton)
							.ButtonStyle(&TightButton())
							.HAlign(HAlign_Center)
							.VAlign(VAlign_Center)
							.ContentPadding(0.f)
							.OnClicked_Lambda([this, Index]() { OpenPicker(PickerIndex == Index ? INDEX_NONE : Index); return FReply::Handled(); })
							[
								SNew(SBox).WidthOverride(9.f).HeightOverride(9.f)
								[
									SNew(SImage).Image(Icon(TEXT("dropdown"))).ColorAndOpacity(FSlateColor(FLinearColor(0.95f, 0.55f, 0.15f)))
								]
							]
						]
					]
				]
			]
			// trash
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0.f, Gap, 0.f, 0.f)
			[
				SNew(SBox).HeightOverride(TrashH)
				.WidthOverride_Lambda([this, Index]() -> FOptionalSize { return Targets[Index].bPicker ? PairW : BtnW; })
				.Visibility_Lambda([this, Index]() { return GetMode(Index) == 1 ? EVisibility::Hidden : EVisibility::Visible; })
				.ToolTipText(NSLOCTEXT("PioneerToolkit", "T_Trash_deletes_everything_in_here_all_the_time", "Trash: deletes everything in here all the time"))
				[
					SNew(SBorder).BorderImage(White()).Padding(1.f)
					.BorderBackgroundColor_Lambda([ButtonFrame]() { return ButtonFrame(2); })
					[
						SNew(SButton)
						.ButtonStyle(&TightButton())
						.ButtonColorAndOpacity_Lambda([this, Index]() { return GetMode(Index) == 2 ? TrashOn : FLinearColor::White; })
						.HAlign(HAlign_Center)
						.VAlign(VAlign_Center)
						.ContentPadding(0.f)
						.OnClicked_Lambda([this, Index]() { Toggle(Index, 2); return FReply::Handled(); })
						[
							SNew(SBox).WidthOverride(11.f).HeightOverride(11.f)
							[
								SNew(SImage).Image(Icon(TEXT("trash")))
								.ColorAndOpacity_Lambda([this, Index]() { return FSlateColor(GetMode(Index) == 2 ? FLinearColor(1.f, 0.6f, 0.6f) : TextNormal); })
							]
						]
					]
				]
			]
		];
}

TSharedRef<SWidget> SPTInfButtons::MakePicker()
{
	return SNew(SBox)
		.Visibility_Lambda([this]() { return PickerIndex != INDEX_NONE && PickerIndex < NumTargets && Targets[PickerIndex].bVisible ? EVisibility::Visible : EVisibility::Collapsed; })
		[
			SNew(SBorder).BorderImage(White()).Padding(1.f).BorderBackgroundColor(FSlateColor(WindowOutline))
			[
				SNew(SBorder).BorderImage(White()).Padding(FMargin(6.f, 4.f)).BorderBackgroundColor(FSlateColor(WindowBg.CopyWithNewOpacity(0.97f)))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(2.f, 0.f, 0.f, 4.f)
					[
						SNew(STextBlock).Text(NSLOCTEXT("PioneerToolkit", "T_Fill_with", "Fill with")).Font(Font(10, true)).ColorAndOpacity(FSlateColor(TextTitle))
					]
					+ SVerticalBox::Slot().FillHeight(1.f)
					[
						SNew(SScrollBox)
						.ScrollBarThickness(FVector2D(4.f, 4.f))
						+ SScrollBox::Slot()
						[
							SAssignNew(PickerList, SVerticalBox)
						]
					]
				]
			]
		];
}

void SPTInfButtons::OpenPicker(int32 Index)
{
	PickerIndex = Index;
	PickerInventory.Reset();
	PickerSlot = -1;
	if (Index != INDEX_NONE && Index < NumTargets)
	{
		PickerInventory = Targets[Index].Inventory;
		PickerSlot = Targets[Index].Slot;
	}
	RebuildPicker();
}

void SPTInfButtons::RebuildPicker()
{
	if (!PickerList.IsValid()) return;
	PickerList->ClearChildren();
	PickerBrushes.Reset();
	APTSubsystem* S = Subsystem.Get();
	UFGInventoryComponent* Inventory = PickerInventory.Get();
	if (!S || !Inventory) return;

	auto AddRow = [this](TSubclassOf<UFGItemDescriptor> Item, const FText& Name, UTexture2D* Texture)
	{
		TSharedPtr<FSlateBrush> Brush;
		if (Texture)
		{
			Brush = MakeShared<FSlateBrush>();
			Brush->SetResourceObject(Texture);
			Brush->ImageSize = FVector2D(20.f, 20.f);
			PickerBrushes.Add(Brush);
		}
		const FSlateBrush* BrushPtr = Brush.Get();
		TWeakObjectPtr<UClass> WeakItem = Item.Get();
		PickerList->AddSlot().AutoHeight().Padding(0.f, 1.f)
		[
			SNew(SBox).HeightOverride(24.f)
			[
				SNew(SButton)
				.ButtonStyle(&FlatButton())
				.ContentPadding(FMargin(4.f, 0.f))
				.VAlign(VAlign_Center)
				.OnClicked_Lambda([this, WeakItem]()
				{
					APTSubsystem* Sx = Subsystem.Get();
					if (Sx && PickerInventory.IsValid()) Sx->SetInfChosen(PickerInventory.Get(), PickerSlot, WeakItem.Get());
					OpenPicker(INDEX_NONE);
					return FReply::Handled();
				})
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
					[
						SNew(SBox).WidthOverride(20.f).HeightOverride(20.f)
						[
							SNew(SImage).Image(BrushPtr).Visibility(BrushPtr ? EVisibility::Visible : EVisibility::Hidden)
						]
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(STextBlock).Text(Name).Font(Font(10))
						.ColorAndOpacity_Lambda([this, WeakItem]()
						{
							const APTSubsystem* Sx = Subsystem.Get();
							const UClass* Chosen = Sx ? Sx->GetInfChosen(PickerInventory.Get(), PickerSlot).Get() : nullptr;
							return FSlateColor(Chosen == WeakItem.Get() ? FLinearColor(0.95f, 0.55f, 0.15f) : TextNormal);
						})
					]
				]
			]
		];
	};

	AddRow(nullptr, NSLOCTEXT("PioneerToolkit", "T_Auto_what_is_in_it", "Auto (what is in it)"), nullptr);
	TArray<TSubclassOf<UFGItemDescriptor>> Candidates;
	S->GetInfCandidates(Inventory, PickerSlot, Candidates);
	for (const TSubclassOf<UFGItemDescriptor>& Item : Candidates)
	{
		AddRow(Item, UFGItemDescriptor::GetItemName(Item), UFGItemDescriptor::GetSmallIcon(Item));
	}
}

void SPTInfButtons::FindTargets()
{
	APTSubsystem* S = Subsystem.Get();
	int32 Count = 0;
	auto HasTarget = [this, &Count](const UFGInventoryComponent* Inventory, int32 Slot)
	{
		for (int32 i = 0; i < Count; ++i) if (Targets[i].Inventory.Get() == Inventory && Targets[i].Slot == Slot) return true;
		return false;
	};
	auto AddTarget = [this, &Count, &HasTarget](UFGInventoryComponent* Inventory, int32 Slot, UWidget* Anchor, EPlace Place, bool bPicker)
	{
		if (!Inventory || HasTarget(Inventory, Slot) || Count >= MaxTargets) return;
		FTarget& T = Targets[Count++];
		if (T.Inventory.Get() != Inventory || T.Slot != Slot) T.BrushItem.Reset();
		T.Inventory = Inventory;
		T.Slot = Slot;
		T.Anchor = Anchor;
		T.Place = Place;
		T.bPicker = bPicker;
	};

	if (S && S->GetSettings().bInfButtons)
	{
		static const FObjectPropertyBase* InteractProp = FindFProperty<FObjectPropertyBase>(UFGInteractWidget::StaticClass(), TEXT("mInteractObject"));
		TArray<UObject*> Found;
		GetObjectsOfClass(UFGInteractWidget::StaticClass(), Found, true);
		for (UObject* Obj : Found)
		{
			UFGInteractWidget* Interact = Cast<UFGInteractWidget>(Obj);
			if (!Interact || !InteractProp || Interact->HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject) || Interact->GetWorld() != S->GetWorld()) continue;
			AActor* Building = Cast<AActor>(InteractProp->GetObjectPropertyValue_InContainer(Interact));
			if (!Building || !S->CanUseInf(Building) || !PTWidgetUtil::IsShown(Interact)) continue;
			const bool bLog = !LoggedClasses.Contains(Interact->GetClass()->GetFName());
			if (bLog) LoggedClasses.Add(Interact->GetClass()->GetFName());

			if (S->IsInfWholeInventory(Building))
			{
				AFGBuildableStorage* Storage = Cast<AFGBuildableStorage>(Building);
				UFGInventoryComponent* Whole = Storage ? Storage->GetStorageInventory() : nullptr;
				if (Whole)
				{
					UWidget* Sort = FindStorageSort(Interact);
					if (bLog) UE_LOG(LogPioneerToolkit, Display, TEXT("Fill/trash: container window %s, sort button %s"), *Interact->GetClass()->GetName(), Sort ? *Sort->GetName() : TEXT("NOT found"));
					AddTarget(Whole, -1, Sort ? Sort : FindWindow(Interact), Sort ? EPlace::BesideSort : EPlace::Window, false);
				}
				continue;
			}

			// vehicles and truck stations: one fuel slot, buttons under its FUEL label
			const bool bVehicle = S->IsInfVehicle(Building) || Building->IsA<AFGBuildableDockingStation>();
			AFGBuildableGeneratorFuel* Generator = Cast<AFGBuildableGeneratorFuel>(Building);
			AFGBuildablePowerBooster* Booster = Cast<AFGBuildablePowerBooster>(Building);
			UFGInventoryComponent* FuelInventory = Generator ? Generator->GetFuelInventory() : Booster ? Booster->GetFuelInventory() : nullptr;
			const int32 WaterSlot = Generator && Generator->GetSupplementalResourceClass() ? Generator->GetSupplementalResourceInventoryIndex() : INDEX_NONE;

			TArray<UFGInventoryComponent*> Inventories;
			S->GetInfInventories(Building, Inventories);
			TArray<UUserWidget*> All;
			PTWidgetUtil::CollectUserWidgets(Interact, All);
			int32 SlotWidgets = 0;
			for (UUserWidget* Widget : All)
			{
				UFGInventoryComponent* Inventory = nullptr;
				int32 Slot = INDEX_NONE;
				FString Props;
				if (!ReadSlotWidget(Widget, Inventories, Inventory, Slot, Props)) continue;
				++SlotWidgets;
				if (bLog) UE_LOG(LogPioneerToolkit, Display, TEXT("Fill/trash: slot widget %s (%s) -> %s slot %d"), *Widget->GetClass()->GetName(), *Props, *Inventory->GetName(), Slot);
				if (!PTWidgetUtil::IsShown(Widget)) continue;

				EPlace Place = EPlace::Row;
				bool bPicker = false;
				if (bVehicle)
				{
					Place = EPlace::BelowFuel;
					bPicker = true;
				}
				else if (FuelInventory)
				{
					if (Inventory != FuelInventory) Place = EPlace::Below; // nuclear waste
					else if (Slot == WaterSlot) Place = EPlace::Fluid;
					else { Place = EPlace::Corner; bPicker = true; }
				}
				AddTarget(Inventory, Slot, Widget, Place, bPicker);
				if (bPicker)
				{
					TArray<TSubclassOf<UFGItemDescriptor>> Candidates;
					S->GetInfCandidates(Inventory, Slot, Candidates); // fills the cache (single fuel = default)
				}
			}

			// generator water: the water panel is no slot widget
			if (FuelInventory && WaterSlot != INDEX_NONE && FuelInventory->IsValidIndex(WaterSlot) && !HasTarget(FuelInventory, WaterSlot))
			{
				// the round water tank (centered in it), else the water panel (top left)
				FString Names;
				UWidget* Tank = FindNamedWidget(Interact, { TEXT("FluidTank") }, Names);
				UWidget* Water = Tank ? Tank : FindNamedWidget(Interact, { TEXT("Supplement"), TEXT("Water"), TEXT("Fluid"), TEXT("Liquid") }, Names);
				if (bLog) UE_LOG(LogPioneerToolkit, Display, TEXT("Fill/trash: water panel candidates: %s-> %s"), *Names, Water ? *Water->GetName() : TEXT("none"));
				AddTarget(FuelInventory, WaterSlot, Water ? Water : FindWindow(Interact), Tank ? EPlace::Center : Water ? EPlace::Fluid : EPlace::Window, false);
			}

			if (bLog)
			{
				UE_LOG(LogPioneerToolkit, Display, TEXT("Fill/trash: window %s for %s, %d slot widgets"), *Interact->GetClass()->GetName(), *Building->GetClass()->GetName(), SlotWidgets);
				if (SlotWidgets == 0) S->DumpGameUIOnce(Interact);
			}
		}
	}

	for (int32 i = Count; i < MaxTargets; ++i)
	{
		Targets[i].Inventory.Reset();
		Targets[i].Anchor.Reset();
		Targets[i].BrushItem.Reset();
		Targets[i].bVisible = false;
		Targets[i].bPicker = false;
	}
	NumTargets = Count;

	// item list belongs to a pair that is gone
	if (PickerIndex != INDEX_NONE && (PickerIndex >= NumTargets || Targets[PickerIndex].Inventory != PickerInventory || Targets[PickerIndex].Slot != PickerSlot))
	{
		OpenPicker(INDEX_NONE);
	}
}

void SPTInfButtons::PlaceTargets(const FGeometry& AllottedGeometry)
{
	APTSubsystem* S = Subsystem.Get();
	const float PairH = FillH + Gap + TrashH;
	for (int32 i = 0; i < NumTargets; ++i)
	{
		FTarget& T = Targets[i];
		T.bVisible = false;
		UWidget* Anchor = T.Anchor.Get();
		UFGInventoryComponent* Inventory = T.Inventory.Get();
		if (!S || !Anchor || !Inventory) continue;

		FVector2D Pos, Size;
		if (!PTWidgetUtil::GetLocalRect(Anchor, AllottedGeometry, Pos, Size)) continue;
		switch (T.Place)
		{
		case EPlace::BesideSort:
			T.Position = FVector2D(Pos.X + Size.X + 10.f, Pos.Y + (Size.Y - PairH) * 0.5f);
			break;
		case EPlace::Window:
			T.Position = FVector2D(Pos.X - PairW - 8.f, Pos.Y + 8.f);
			if (T.Position.X < 4.f) T.Position.X = Pos.X + 8.f;
			break;
		case EPlace::Below:
			// under the slot, its name and its rate line ("50 Uranium Waste", "1 per minute")
			T.Position = FVector2D(Pos.X + (Size.X - BtnW) * 0.5f, Pos.Y + Size.Y + 40.f);
			break;
		case EPlace::BelowFuel:
			// vehicle: the FUEL label stays readable
			T.Position = FVector2D(Pos.X + (Size.X - PairW) * 0.5f, Pos.Y + Size.Y + 34.f);
			break;
		case EPlace::Fluid:
			T.Position = FVector2D(Pos.X + 6.f, Pos.Y + 6.f);
			break;
		case EPlace::Center:
			T.Position = FVector2D(Pos.X + (Size.X - BtnW) * 0.5f, Pos.Y + (Size.Y - PairH) * 0.5f);
			break;
		case EPlace::Corner:
		{
			// left of the fuel slot (its item stays visible), at the top of the white panel
			T.Position = FVector2D(Pos.X - PairW - 6.f, Pos.Y);
			const TSharedPtr<SWidget> SlotSlate = Anchor->GetCachedWidget();
			int32 Guard = 0;
			FString Chain;
			for (TSharedPtr<SWidget> It = SlotSlate.IsValid() ? SlotSlate->GetParentWidget() : nullptr; It.IsValid() && Guard++ < 16; It = It->GetParentWidget())
			{
				FVector2D PPos, PSize;
				if (!PTWidgetUtil::GetLocalRect(It, AllottedGeometry, PPos, PSize)) continue;
				Chain += FString::Printf(TEXT("%s %.0fx%.0f; "), *It->GetTypeAsString(), PSize.X, PSize.Y);
				if (PSize.X >= Size.X + 60.f && PSize.Y >= Size.Y + 40.f && PSize.X < 700.f)
				{
					T.Position.Y = PPos.Y + 6.f;
					break;
				}
			}
			const FName AnchorClass = Anchor->GetClass()->GetFName();
			if (!LoggedCorner.Contains(AnchorClass))
			{
				LoggedCorner.Add(AnchorClass);
				UE_LOG(LogPioneerToolkit, Display, TEXT("Fill/trash: fuel slot %.0fx%.0f, parents: %s"), Size.X, Size.Y, *Chain);
			}
			break;
		}
		default:
		{
			// machine row: right end, a bit below the middle (the first line of the name stays free)
			const float Right = Pos.X + Size.X - 4.f;
			if (!bLoggedRow)
			{
				bLoggedRow = true;
				UE_LOG(LogPioneerToolkit, Display, TEXT("Fill/trash: slot row %.0fx%.0f at %.0f,%.0f"), Size.X, Size.Y, Pos.X, Pos.Y);
			}
			T.Position = FVector2D(Right - BtnW, Pos.Y + (Size.Y - PairH) * 0.5f + 19.f);
			break;
		}
		}

		// item icon
		UClass* Item = S->GetInfItem(Inventory, T.Slot);
		if (Item != T.BrushItem.Get())
		{
			T.BrushItem = Item;
			if (Item)
			{
				T.ItemBrush = FSlateBrush();
				T.ItemBrush.SetResourceObject(UFGItemDescriptor::GetSmallIcon(Item));
				T.ItemBrush.ImageSize = FVector2D(23.f, 23.f);
			}
		}
		T.bVisible = true;
	}
}

void SPTInfButtons::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	PTPerf::FScope PerfScope(PTPerf::InfButtons);
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	FindTimer -= InDeltaTime;
	if (FindTimer <= 0.f)
	{
		FindTimer = 0.25f;
		FindTargets();
	}
	PlaceTargets(AllottedGeometry);
}
