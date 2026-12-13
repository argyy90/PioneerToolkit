#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Styling/SlateBrush.h"

class APTSubsystem;
class SVerticalBox;
class UFGInventoryComponent;
class UFGItemDescriptor;
class UUserWidget;
class UWidget;

/**
 * Fill (infinity) and trash buttons drawn on top of machine, generator, vehicle and container windows.
 * Machines: one pair at the right end of every input / output row. Generators and vehicles: fuel slot with an item list.
 * Containers: one pair for the whole container, right of its Sort button.
 */
class SPTInfButtons : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPTInfButtons) {}
		SLATE_ARGUMENT(APTSubsystem*, Subsystem)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

private:
	static constexpr int32 MaxTargets = 16;

	enum class EPlace : uint8
	{
		Row,        // machine row: right end, a bit below the middle
		Corner,     // generator fuel: top left corner of the white panel
		Below,      // nuclear waste: under the slot and its label
		BelowFuel,  // vehicle fuel: under the slot and the FUEL label
		BesideSort, // container: right of its Sort button
		Window,     // fallback: left of the window
		Fluid,      // generator water: top left of the water panel
		Center      // generator water: middle of the round water tank
	};

	struct FTarget
	{
		TWeakObjectPtr<UFGInventoryComponent> Inventory;
		int32 Slot = -1;
		/** game widget the buttons follow */
		TWeakObjectPtr<UWidget> Anchor;
		EPlace Place = EPlace::Row;
		/** small button that opens the item list */
		bool bPicker = false;
		bool bVisible = false;
		FVector2D Position = FVector2D::ZeroVector;
		FSlateBrush ItemBrush;
		TWeakObjectPtr<UClass> BrushItem;
	};

	void FindTargets();
	void PlaceTargets(const FGeometry& AllottedGeometry);
	TSharedRef<SWidget> MakePair(int32 Index);
	TSharedRef<SWidget> MakePicker();
	void OpenPicker(int32 Index);
	void RebuildPicker();
	int32 GetMode(int32 Index) const;
	void Toggle(int32 Index, int32 Mode);

	TWeakObjectPtr<APTSubsystem> Subsystem;
	FTarget Targets[MaxTargets];
	int32 NumTargets = 0;
	float FindTimer = 0.f;
	TSet<FName> LoggedClasses;
	bool bLoggedRow = false;
	TSet<FName> LoggedCorner;

	/** item list (generators / vehicles) */
	int32 PickerIndex = INDEX_NONE;
	TWeakObjectPtr<UFGInventoryComponent> PickerInventory;
	int32 PickerSlot = -1;
	TSharedPtr<SVerticalBox> PickerList;
	TArray<TSharedPtr<FSlateBrush>> PickerBrushes;
};
