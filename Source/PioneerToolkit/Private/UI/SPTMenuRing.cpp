#include "UI/SPTMenuRing.h"

#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "UI/PTStyle.h"

using namespace PTStyle;

namespace
{
	constexpr float LightUpTime = 0.10f; // seconds until a sector is lit
	constexpr float RingIconSize = 32.f;

	/** a part of a ring, drawn as triangles with a soft edge of one pixel at the inside and the outside */
	void DrawArc(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FVector2f& Middle, float Inner, float Outer,
		float FromAngle, float ToAngle, const FLinearColor& Color)
	{
		const FSlateResourceHandle Handle = FSlateApplication::Get().GetRenderer()->GetResourceHandle(*White());
		const FSlateShaderResourceProxy* Proxy = Handle.GetResourceProxy();
		const FVector2f UV = Proxy ? Proxy->StartUV + Proxy->SizeUV * 0.5f : FVector2f(0.5f, 0.5f);
		const float Soft = 1.f / FMath::Max(Geometry.Scale, 0.01f);
		const float Radii[4] = { Inner, Inner + Soft, Outer - Soft, Outer };
		const FColor Solid = Color.ToFColor(true);
		const FColor Clear = Color.CopyWithNewOpacity(0.f).ToFColor(true);
		const int32 Steps = FMath::Max(2, FMath::CeilToInt((ToAngle - FromAngle) / 0.035f));
		const FSlateRenderTransform& Transform = Geometry.GetAccumulatedRenderTransform();
		TArray<FSlateVertex> Vertices;
		TArray<SlateIndex> Indices;
		Vertices.Reserve((Steps + 1) * 4);
		Indices.Reserve(Steps * 18);
		for (int32 Step = 0; Step <= Steps; ++Step)
		{
			const float Angle = FMath::Lerp(FromAngle, ToAngle, float(Step) / Steps);
			const FVector2f Direction(FMath::Cos(Angle), FMath::Sin(Angle));
			for (int32 i = 0; i < 4; ++i)
			{
				Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Transform, Middle + Direction * Radii[i], UV, i == 0 || i == 3 ? Clear : Solid));
			}
			if (Step == 0) continue;
			const int32 Now = Step * 4;
			const int32 Before = Now - 4;
			for (int32 i = 0; i < 3; ++i)
			{
				Indices.Append({ SlateIndex(Before + i), SlateIndex(Before + i + 1), SlateIndex(Now + i), SlateIndex(Now + i), SlateIndex(Before + i + 1), SlateIndex(Now + i + 1) });
			}
		}
		FSlateDrawElement::MakeCustomVerts(Out, Layer, Handle, Vertices, Indices, nullptr, 0, 0);
	}
}

void SPTMenuRing::Construct(const FArguments& InArgs)
{
	Entries = InArgs._Entries;
	ActivePage = InArgs._ActivePage;
	Accent = InArgs._Accent;
	OnPick = InArgs._OnPick;
	Hover.Init(0.f, Entries.Num());
	Selected.Init(0.f, Entries.Num());
	for (int32 i = 0; i < Entries.Num(); ++i) Selected[i] = Entries[i].Page == ActivePage.Get() ? 1.f : 0.f;
}

int32 SPTMenuRing::EntryAt(const FGeometry& Geometry, const FVector2D& ScreenPosition) const
{
	if (Entries.Num() == 0) return INDEX_NONE;
	const FVector2D Local = Geometry.AbsoluteToLocal(ScreenPosition) - Geometry.GetLocalSize() * 0.5;
	const double Radius = Local.Size();
	if (Radius < HoleRadius || Radius > Diameter * 0.5f) return INDEX_NONE;
	// 0 = up, clockwise; the sector of an entry lies around its direction
	const double Turn = FMath::Atan2(Local.X, -Local.Y) / UE_DOUBLE_TWO_PI + 0.5 / Entries.Num() + 1.0;
	return FMath::Min(FMath::FloorToInt32(FMath::Frac(Turn) * Entries.Num()), Entries.Num() - 1);
}

void SPTMenuRing::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	const int32 Page = ActivePage.Get();
	const float Step = FMath::Min(InDeltaTime, 0.05f);
	bool bChanged = false;
	for (int32 i = 0; i < Entries.Num(); ++i)
	{
		const float Before = Hover[i] + Selected[i];
		Hover[i] = FMath::FInterpConstantTo(Hover[i], i == HoveredEntry ? 1.f : 0.f, Step, 1.f / LightUpTime);
		Selected[i] = FMath::FInterpConstantTo(Selected[i], Entries[i].Page == Page ? 1.f : 0.f, Step, 1.f / LightUpTime);
		bChanged |= Before != Hover[i] + Selected[i];
	}
	if (bChanged) Invalidate(EInvalidateWidgetReason::Paint);
}

FReply SPTMenuRing::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
	const int32 Entry = EntryAt(MyGeometry, MouseEvent.GetScreenSpacePosition());
	if (Entry == INDEX_NONE) return FReply::Unhandled();
	if (OnPick) OnPick(Entries[Entry].Page);
	return FReply::Handled();
}

FReply SPTMenuRing::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	HoveredEntry = EntryAt(MyGeometry, MouseEvent.GetScreenSpacePosition());
	return FReply::Unhandled();
}

void SPTMenuRing::OnMouseLeave(const FPointerEvent& MouseEvent)
{
	HoveredEntry = INDEX_NONE;
	SLeafWidget::OnMouseLeave(MouseEvent);
}

FCursorReply SPTMenuRing::OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const
{
	return EntryAt(MyGeometry, CursorEvent.GetScreenSpacePosition()) != INDEX_NONE ? FCursorReply::Cursor(EMouseCursor::Hand) : FCursorReply::Unhandled();
}

int32 SPTMenuRing::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	if (Entries.Num() == 0) return LayerId;
	const FVector2f Middle = FVector2f(AllottedGeometry.GetLocalSize()) * 0.5f;
	const float Outer = Diameter * 0.5f;
	const float Opacity = InWidgetStyle.GetColorAndOpacityTint().A;
	const FLinearColor AccentColor = Accent.Get(DefaultAccent);
	const FLinearColor Base = Hex(17, 20, 23, 242);
	// text on the lit sector: dark on a bright menu color, white on a dark one
	const FLinearColor OnAccent = AccentColor.GetLuminance() > 0.25f ? Hex(8, 12, 14) : FLinearColor::White;
	const float Width = UE_TWO_PI / Entries.Num();
	const float Seam = 0.75f / Outer; // half the line between two sectors, as an angle

	auto Fade = [Opacity](FLinearColor Color) { Color.A *= Opacity; return Color; };

	// the middle, and a ring around it
	DrawArc(OutDrawElements, LayerId, AllottedGeometry, Middle, 0.f, HoleRadius - 6.f, 0.f, UE_TWO_PI, Fade(Hex(10, 12, 14, 235)));
	DrawArc(OutDrawElements, LayerId, AllottedGeometry, Middle, HoleRadius - 7.f, HoleRadius - 3.f, 0.f, UE_TWO_PI, Fade(AccentColor.CopyWithNewOpacity(0.45f)));

	const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	for (int32 i = 0; i < Entries.Num(); ++i)
	{
		const float Angle = -UE_HALF_PI + i * Width;
		const FLinearColor Lit = FMath::Lerp(Base, Hex(44, 50, 56, 248), Hover[i]);
		DrawArc(OutDrawElements, LayerId, AllottedGeometry, Middle, HoleRadius, Outer, Angle - Width * 0.5f + Seam, Angle + Width * 0.5f - Seam,
			Fade(FMath::Lerp(Lit, AccentColor, Selected[i])));

		const FVector2f Spot = Middle + FVector2f(FMath::Cos(Angle), FMath::Sin(Angle)) * ((HoleRadius + Outer) * 0.5f + 2.f);
		const FLinearColor Ink = Fade(FMath::Lerp(FMath::Lerp(TextNormal, FLinearColor::White, Hover[i]), OnAccent, Selected[i]));
		// icon above, name below, together in the middle of the sector
		if (Entries[i].Icon)
		{
			FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1,
				AllottedGeometry.ToPaintGeometry(FVector2f(RingIconSize, RingIconSize), FSlateLayoutTransform(Spot + FVector2f(-RingIconSize * 0.5f, -RingIconSize * 0.5f - 9.f))),
				Entries[i].Icon, ESlateDrawEffect::None, Ink);
		}
		// long translations get a smaller font
		FSlateFontInfo NameFont = Font(FontSize::Body, true);
		FVector2f NameSize = FVector2f(Measure->Measure(Entries[i].Name, NameFont));
		while (NameSize.X > 92.f && NameFont.Size > 7.f)
		{
			NameFont.Size -= 1.f;
			NameSize = FVector2f(Measure->Measure(Entries[i].Name, NameFont));
		}
		FSlateDrawElement::MakeText(OutDrawElements, LayerId + 1,
			AllottedGeometry.ToPaintGeometry(NameSize, FSlateLayoutTransform(Spot + FVector2f(-NameSize.X * 0.5f, RingIconSize * 0.5f - 7.f))),
			Entries[i].Name, NameFont, ESlateDrawEffect::None, Ink);
	}
	return LayerId + 1;
}
