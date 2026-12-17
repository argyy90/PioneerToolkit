#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class APTSubsystem;
class AActor;
class STextBlock;
class UFGInventoryComponent;
class UWidget;

/**
 * Info box above the game's window of a freight platform, truck station or train station (read only, also for joined clients).
 * Freight platform / truck station: fill level, change per minute (own measurement while the window is open), full / empty in.
 * Truck station also: items per minute of its vehicles, how long the fuel lasts. Train station: trains with this stop and their status.
 */
class SPTStationInfo : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPTStationInfo) {}
		SLATE_ARGUMENT(APTSubsystem*, Subsystem)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

private:
	enum class EKind : uint8 { None, Cargo, Truck, Station };

	struct FSample
	{
		double Time = 0.0;
		double Amount = 0.0;
	};

	/** the building whose window is on top of the game's window stack (one array read, every 0.25 s) */
	void FindTarget();
	/** new texts (every 0.5 s while shown); a text block is only touched when its text changed */
	void Refresh();
	void Place(const FGeometry& AllottedGeometry);

	/** fill level lines + own measurement of the change; false while the inventory is not there */
	void AddStorageLines(TArray<FText>& Lines, UFGInventoryComponent* Inventory);
	void AddCargoLines(TArray<FText>& Lines);
	void AddTruckLines(TArray<FText>& Lines);
	void AddStationLines(TArray<FText>& Lines);

	TWeakObjectPtr<APTSubsystem> Subsystem;
	TWeakObjectPtr<AActor> Building;
	TWeakObjectPtr<UWidget> Anchor;
	EKind Kind = EKind::None;
	bool bVisible = false;
	FVector2D Position = FVector2D::ZeroVector;

	TSharedPtr<SWidget> Box;
	TSharedPtr<STextBlock> TitleText;
	TSharedPtr<STextBlock> BodyText;
	FString LastBody;
	FString LastTitle;

	TArray<FSample> Samples;
	float FindTimer = 0.f;
	float RefreshTimer = 0.f;
};
