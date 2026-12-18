#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"

namespace PTChristmas
{
	/** Christmas time: 1 December to 15 January by the local date of the computer (checked at most once a minute) */
	bool IsSeason();
}

/** Christmas look of the menu (1 Dec - 15 Jan, for everybody, switched off with the tree button next to the flag).
    Pictures from tools/christmas.py (xmas_*), the rest is drawn here. Two parts:
    - Backdrop: snow falls behind the cards, a snow drift lies along the bottom of the page area
    - Roof: snow lies on the window's top edge, a light chain hangs along it, a tree and a snowman stand on it
    Clicks go through. The snow is simulated: each flake keeps its own position and speed, moved every frame in the
    active timer (gusts of wind, fluttering, near flakes faster); the timer does not run while the widget is collapsed. */
class SPTChristmas : public SLeafWidget
{
public:
	enum class EPart : uint8 { Backdrop, Roof };

	/** Roof: space above the window's top edge, and how far the widget reaches down over the edge */
	static constexpr float RoofHeight = 104.f;
	static constexpr float RoofOverlap = 6.f;

	SLATE_BEGIN_ARGS(SPTChristmas) : _Part(EPart::Backdrop), _Width(900.f) {}
		SLATE_ARGUMENT(EPart, Part)
		/** Roof: width of the window */
		SLATE_ARGUMENT(float, Width)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual FVector2D ComputeDesiredSize(float) const override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	EActiveTimerReturnType OnTimer(double InCurrentTime, float InDeltaTime);
	int32 PaintBackdrop(const FGeometry& G, FSlateWindowElementList& Out, int32 LayerId, float Tint, double Time) const;
	int32 PaintRoof(const FGeometry& G, FSlateWindowElementList& Out, int32 LayerId, float Tint, double Time) const;

	/** one snowflake (Slate units, units per second) */
	struct FFlake
	{
		FVector2f Pos;
		float VelX;      // sideways speed now (follows wind + flutter with some inertia)
		float Fall;      // falling speed
		float Depth;     // 0 = far (small, slow, faint), 1 = near
		float Size;      // diameter
		float Flutter;   // sideways flutter (units per second)
		float FlutterFreq;
		float Phase;
		float Alpha;
		int32 Shape;     // -1 = far: soft dot, 0..2 = snow crystal xmas_flake<n>
		float Angle;     // crystals turn slowly while they fall (radians)
		float Spin;      // radians per second
	};
	void SpawnFlake(FFlake& F, bool bAnywhere);
	void StepSnow(float Dt);
	FRandomStream SnowRand;
	double SimTime = 0.0;
	/** size of the snow area at the last paint (the simulation needs it, 0 = not painted yet) */
	mutable FVector2f AreaSize = FVector2f::ZeroVector;
	FVector2f SimSize = FVector2f::ZeroVector;
	/** a round lump of snow (drift on the bottom, cap on the window edge) */
	struct FLump
	{
		float X, Y, R;
		float Shade; // 0 = white, 1 = a bit blue-grey
	};

	EPart Part = EPart::Backdrop;
	float Width = 900.f;
	TArray<FFlake> Flakes;
	TArray<FLump> Lumps;
};
