#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"

class APTSubsystem;
class AFGCreature;

/** Health bars above creatures near the player (setting "Show enemy health"). */
class SPTEnemyHealth : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SPTEnemyHealth) {}
		SLATE_ARGUMENT(APTSubsystem*, Subsystem)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
	/** repainted every frame (positions follow the camera) */
	virtual bool ComputeVolatility() const override { return true; }

private:
	TWeakObjectPtr<APTSubsystem> Subsystem;
	/** creatures in range, refreshed a few times per second */
	struct FEntry
	{
		TWeakObjectPtr<AFGCreature> Creature;
		/** crab hatcher (the egg plant that releases flying crabs): not a creature, own health value */
		TWeakObjectPtr<class AFGCrabHatcher> Hatcher;
		float HatcherMax = 0.f;
		float BarHeightCm = 0.f;
		FString Name;
		bool bPassive = false;
	};
	TArray<FEntry> Creatures;
	TMap<TWeakObjectPtr<class AFGCrabHatcher>, float> HatcherMaxSeen;
	float RefreshTimer = 0.f;
};
