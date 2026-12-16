#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"

/** Easter egg: a blue rose (own artwork, embedded, tools/rose.py), used twice in the menu:
    - in front of the window: blooms layer by layer, then fades out (Bloom)
    - behind the cards: the finished rose, faint and static, until the game is closed (ShowAsBackdrop)
    Clicks go through. The active timer runs only during the bloom; the backdrop is a plain static paint. */
class SPTRose : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SPTRose) : _SizeFactor(0.86f), _BackdropAlpha(0.2f) {}
		/** rose size compared to the smaller side of the widget */
		SLATE_ARGUMENT(float, SizeFactor)
		/** opacity as static background */
		SLATE_ARGUMENT(float, BackdropAlpha)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** start (or restart) the bloom; OnSettle runs once when it starts to fade out (time to show the backdrop) */
	void Bloom(TFunction<void()> InOnSettle);
	/** show it as background at once (menu built again after the rose was found) */
	void ShowAsBackdrop();
	/** take the backdrop away again (player switched the rose look off) */
	void HideBackdrop() { if (Stage == EStage::Backdrop) { Stage = EStage::Hidden; Invalidate(EInvalidateWidgetReason::Paint); } }
	bool IsBlooming() const { return Stage == EStage::Blooming; }
	/** the bloom uses the size, position and clipping of this (backdrop) rose, so it ends exactly where that one lies */
	void MatchTo(const TSharedPtr<SPTRose>& InBackdrop) { MatchBackdrop = InBackdrop; }

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1.f, 1.f); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	enum class EStage : uint8 { Hidden, Blooming, Backdrop };
	EActiveTimerReturnType OnTimer(double InCurrentTime, float InDeltaTime);

	EStage Stage = EStage::Hidden;
	double StartTime = 0.0;
	TFunction<void()> OnSettle;
	TWeakPtr<SPTRose> MatchBackdrop;
	float SizeFactor = 0.86f;
	float BackdropAlpha = 0.2f;
	bool bTimerActive = false;
};
