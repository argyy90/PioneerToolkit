#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"

/** Easter egg: the mascot Iris (own artwork, embedded, tools/iris.py). Shows up together with the blue rose and stays
    beside the window until the game is closed or the player switches her off. Her entrance: blue sparkles swirl in from
    around her and gather into her, she forms out of a blue glow, the last sparkles drift up and fade.
    Clicks go through. The active timer runs only during the entrance. */
class SPTIris : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SPTIris) : _Height(300.f) {}
		/** height in Slate units (the width follows the picture) */
		SLATE_ATTRIBUTE(float, Height)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** show her (bEntrance: with the sparkle entrance, otherwise at once) */
	void Show(bool bEntrance);
	/** hide her (player switched her off) */
	void Hide();
	/** she waves (animation from the GIFs, about 3 s, blends from her picture and back). During the entrance: right after it */
	void Wave();
	bool IsShown() const { return bShown; }
	/** picture width for a height */
	static float WidthFor(float InHeight);

	virtual FVector2D ComputeDesiredSize(float) const override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	EActiveTimerReturnType OnTimer(double InCurrentTime, float InDeltaTime);

	/** one sparkle of the entrance, positions as fractions of her picture (0..1, may lie outside) */
	struct FSpark
	{
		FVector2f From;    // where it starts (around her)
		FVector2f To;      // where it lands on her
		float Delay;       // s after the start
		float Swirl;       // sideways bend of the path (fraction of her height, + or -)
		float Size;        // fraction of her height
		float Drift;       // how far it rises after landing (fraction of her height)
		float Hue;         // 0 = deep blue, 1 = pale blue
	};

	TAttribute<float> Height;
	bool bShown = false;
	double EntranceStart = -1.0; // < 0: no entrance running
	double WaveStart = -1.0;     // < 0: not waving
	bool bWaveFromEntrance = false; // the wave belongs to her entrance (she forms as the animation, no blend in)
	bool IsWaving(double Now) const;
	void EnsureTimer();
	bool bTimerActive = false;
	TArray<FSpark> Sparks;
};
