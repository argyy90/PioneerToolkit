#pragma once

// Small widgets that draw themselves in the look of the current theme (UI/PTTheme).
#include "CoreMinimal.h"
#include "UI/PTTheme.h"
#include "Widgets/SLeafWidget.h"

/** a picture of the theme, the menu color in it follows Accent. Takes no clicks */
class SPTThemeArt : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SPTThemeArt) : _Fill(false) {}
		SLATE_ARGUMENT(FName, Name) // of PTTheme::Art
		SLATE_ATTRIBUTE(FLinearColor, Accent)
		/** stretched to the space it gets, otherwise in its own size at the top left */
		SLATE_ARGUMENT(bool, Fill)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual FVector2D ComputeDesiredSize(float) const override { return Art ? FVector2D(Art->Size) : FVector2D::ZeroVector; }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

	/** all layers of a picture; Angle turns it around Pivot (a point of the picture) */
	static int32 Paint(const PTTheme::FArt& Art, FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FVector2f& Position,
		const FVector2f& Size, const FLinearColor& Accent, float Opacity, float Angle = 0.f, const FVector2f& Pivot = FVector2f::ZeroVector);

private:
	const PTTheme::FArt* Art = nullptr;
	TAttribute<FLinearColor> Accent;
	bool bFill = false;
};

/** the box of an on / off switch or check row. Off = filled with ControlBg, every other color = on */
class SPTSwitchBox : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SPTSwitchBox) : _Inner(9.f), _Brush(nullptr) {}
		/** default look: size inside of the 1 px line, and the shape */
		SLATE_ARGUMENT(float, Inner)
		SLATE_ARGUMENT(const FSlateBrush*, Brush)
		SLATE_ATTRIBUTE(FLinearColor, Color)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	void SetColor(const FLinearColor& NewColor);
	/** gap to the text that keeps the texts where they are in the default look */
	static float Gap(float DefaultGap);
	virtual FVector2D ComputeDesiredSize(float) const override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	float Inner = 9.f;
	const FSlateBrush* Brush = nullptr;
	TAttribute<FLinearColor> Color;
};

/** bar and handle of a slider in the look of the theme (the SSlider on top of it is invisible) */
class SPTSliderBar : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SPTSliderBar) {}
		SLATE_ATTRIBUTE(float, Value) // 0..1
		SLATE_ATTRIBUTE(FLinearColor, Accent)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(40.f, 13.f); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	TAttribute<float> Value;
	TAttribute<FLinearColor> Accent;
};

/** hand of a round gauge: turns around the middle of the widget, 0 = far left, 1 = far right */
class SPTGaugeHand : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SPTGaugeHand) : _Length(58.f) {}
		SLATE_ATTRIBUTE(float, Value)
		SLATE_ATTRIBUTE(FLinearColor, Accent)
		SLATE_ARGUMENT(float, Length)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(Length * 2.f, Length * 2.f); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	TAttribute<float> Value;
	TAttribute<FLinearColor> Accent;
	float Length = 58.f;
};
