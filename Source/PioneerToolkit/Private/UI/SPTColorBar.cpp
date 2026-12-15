#include "UI/SPTColorBar.h"

#include "PTSettings.h"
#include "UI/PTStyle.h"
#include "Rendering/DrawElements.h"

void SPTColorBar::Construct(const FArguments& InArgs)
{
	Kind = InArgs._Kind;
	Hsv = InArgs._Hsv;
	OnValue = InArgs._OnValue;
}

float SPTColorBar::GetValue() const
{
	if (!Hsv.IsValid()) return 0.f;
	return Kind == EKind::Hue ? Hsv->X : Kind == EKind::Saturation ? Hsv->Y : Hsv->Z;
}

float SPTColorBar::ValueAt(const FGeometry& Geometry, const FVector2D& ScreenPos) const
{
	// the marker's middle shows the value: 0 = marker at the left end, 1 = at the right end
	const float Width = Geometry.GetLocalSize().X - MarkerWidth;
	if (Width <= 1.f) return 0.f;
	const float X = Geometry.AbsoluteToLocal(ScreenPos).X - MarkerWidth * 0.5f;
	return FMath::Clamp(X / Width, 0.f, 1.f);
}

void SPTColorBar::SetValue(float Value, bool bFinished)
{
	if (OnValue) OnValue(Value, bFinished);
	Redraw();
}

int32 SPTColorBar::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FVector2f Size = AllottedGeometry.GetLocalSize();
	if (Size.X < MarkerWidth || Size.Y < 2.f) return LayerId;
	const FVector3f Color = Hsv.IsValid() ? *Hsv : FVector3f(0.f, 0.f, 1.f);
	const int32 Axis = Kind == EKind::Hue ? 0 : Kind == EKind::Saturation ? 1 : 2;

	// gradient: the picker's color with only this bar's value going from 0 to 1 (hue: full colors)
	// many stops, so the blend between two stops looks the same as the real colors
	const int32 Steps = Kind == EKind::Hue ? 24 : 12;
	const float Left = MarkerWidth * 0.5f;
	const float Width = Size.X - MarkerWidth;
	TArray<FSlateGradientStop> Stops;
	Stops.Reserve(Steps + 3);
	auto ColorAt = [&Color, Axis, this](float T)
	{
		FVector3f P = Kind == EKind::Hue ? FVector3f(T, 1.f, 1.f) : Color;
		P[Axis] = T;
		return PTColor::FromHsv(P);
	};
	Stops.Add(FSlateGradientStop(FVector2f(0.f, 0.f), ColorAt(0.f)));
	for (int32 i = 0; i <= Steps; ++i)
	{
		const float T = float(i) / float(Steps);
		Stops.Add(FSlateGradientStop(FVector2f(Left + T * Width, 0.f), ColorAt(T)));
	}
	Stops.Add(FSlateGradientStop(FVector2f(Size.X, 0.f), ColorAt(1.f)));
	FSlateDrawElement::MakeGradient(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(), MoveTemp(Stops), Orient_Vertical);

	// marker: dark edge, white frame, the color inside (hue bar: the pure hue, like the game)
	const float X = Left + GetValue() * Width - MarkerWidth * 0.5f;
	const FSlateBrush* White = PTStyle::White();
	auto Box = [&](float BX, float BY, float BW, float BH, const FLinearColor& Tint, int32 Layer)
	{
		FSlateDrawElement::MakeBox(OutDrawElements, Layer,
			AllottedGeometry.ToPaintGeometry(FVector2f(BW, BH), FSlateLayoutTransform(FVector2f(BX, BY))),
			White, ESlateDrawEffect::None, Tint);
	};
	Box(X - 1.f, 0.f, MarkerWidth + 2.f, Size.Y, FLinearColor(0.f, 0.f, 0.f, 0.7f), LayerId + 1);
	Box(X, 0.f, MarkerWidth, Size.Y, FLinearColor::White, LayerId + 2);
	const FLinearColor Inner = Kind == EKind::Hue ? PTColor::FromHsv(FVector3f(Color.X, 1.f, 1.f)) : PTColor::FromHsv(Color);
	Box(X + 2.f, 2.f, MarkerWidth - 4.f, Size.Y - 4.f, Inner, LayerId + 3);
	return LayerId + 3;
}

FReply SPTColorBar::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
	bDragging = true;
	SetValue(ValueAt(MyGeometry, MouseEvent.GetScreenSpacePosition()), false);
	// focus moves here, so a color code typed into the hex box is taken (or dropped) first
	return FReply::Handled().CaptureMouse(SharedThis(this)).SetUserFocus(SharedThis(this), EFocusCause::Mouse);
}

FReply SPTColorBar::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (!bDragging || !HasMouseCapture()) return FReply::Unhandled();
	const float Value = ValueAt(MyGeometry, MouseEvent.GetScreenSpacePosition());
	if (!FMath::IsNearlyEqual(Value, GetValue(), 0.0005f)) SetValue(Value, false);
	return FReply::Handled();
}

FReply SPTColorBar::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (!bDragging || MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
	bDragging = false;
	SetValue(ValueAt(MyGeometry, MouseEvent.GetScreenSpacePosition()), true);
	return FReply::Handled().ReleaseMouseCapture();
}

void SPTColorBar::OnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent)
{
	// menu closed while dragging: keep (and save) what was chosen
	if (bDragging)
	{
		bDragging = false;
		SetValue(GetValue(), true);
	}
}

FCursorReply SPTColorBar::OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const
{
	return FCursorReply::Cursor(EMouseCursor::Hand);
}
