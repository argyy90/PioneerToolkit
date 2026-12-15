#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"

/** One bar of the menu color picker (hue, saturation or brightness), built like the game's picker:
    a color gradient with a marker, click or drag to choose. It reads the picker's color (shared HSV value)
    only while it is drawn: no bindings, nothing rebuilt. */
class SPTColorBar : public SLeafWidget
{
public:
	enum class EKind : uint8 { Hue, Saturation, Brightness };
	/** new value 0..1; bFinished = mouse released (time to save) */
	using FOnValue = TFunction<void(float, bool)>;

	SLATE_BEGIN_ARGS(SPTColorBar) : _Kind(EKind::Hue) {}
		SLATE_ARGUMENT(EKind, Kind)
		SLATE_ARGUMENT(TSharedPtr<FVector3f>, Hsv)
		SLATE_ARGUMENT(FOnValue, OnValue)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** the color changed: draw again (only the paint, no layout) */
	void Redraw() { Invalidate(EInvalidateWidgetReason::Paint); }

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(160.f, 20.f); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent) override;
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FCursorReply OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const override;

private:
	static constexpr float MarkerWidth = 10.f;
	float ValueAt(const FGeometry& Geometry, const FVector2D& ScreenPos) const;
	float GetValue() const;
	void SetValue(float Value, bool bFinished);

	EKind Kind = EKind::Hue;
	TSharedPtr<FVector3f> Hsv;
	FOnValue OnValue;
	bool bDragging = false;
};
