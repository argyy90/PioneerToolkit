#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"

/** Easter egg: a blue rose (own artwork, embedded) blooms in front of the menu, layer by layer, then fades and stays
    as a faint static picture over the window until the game is closed. Clicks go through.
    The active timer runs only during the bloom; afterwards it is a plain static paint. */
class SPTRose : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SPTRose) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** start the bloom; OnDone runs when it has become the background */
	void Bloom(TFunction<void()> InOnDone);
	/** show it as background at once (menu built again after the rose was found) */
	void ShowAsBackdrop();
	bool IsBlooming() const { return Stage == EStage::Blooming; }

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1.f, 1.f); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	enum class EStage : uint8 { Hidden, Blooming, Backdrop };
	EActiveTimerReturnType OnTimer(double InCurrentTime, float InDeltaTime);

	EStage Stage = EStage::Hidden;
	double StartTime = 0.0;
	TFunction<void()> OnDone;
};
