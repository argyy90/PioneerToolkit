#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"
#include "UObject/StrongObjectPtr.h"

class UTexture2D;

/** Easter egg: a Lizard Doggo walks in along the bottom edge of the menu, stops, looks at the player and walks out again.
    Uses the game's own Lizard Doggo icon (loaded on the first play, nothing copied into the mod).
    Costs nothing while idle: OnPaint returns at once, and the active timer that redraws it runs only while it plays. */
class SPTDoggo : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SPTDoggo) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** start the walk (ignored while it already plays) */
	void Play();
	bool IsPlaying() const { return bPlaying; }

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1.f, DoggoSize + 8.f); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	static constexpr float DoggoSize = 84.f;
	EActiveTimerReturnType OnAnimTick(double InCurrentTime, float InDeltaTime);
	void OnIconLoaded();

	TStrongObjectPtr<UTexture2D> Texture;
	FSlateBrush Brush;
	bool bPlaying = false;
	bool bLoading = false;
	double StartTime = 0.0;
};
