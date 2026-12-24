#include "UI/SPTMenuRing.h"

#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "UI/PTStyle.h"
#include "UI/PTTheme.h"
#include "UI/SPTThemeWidgets.h"

using namespace PTStyle;

namespace
{
	constexpr float LightUpTime = 0.10f; // seconds until a sector is lit
	constexpr float RingIconSize = 32.f;

	/** name of a page; long translations get a smaller font */
	struct FPTRingLabel
	{
		FSlateFontInfo Font;
		FVector2f Size;
		explicit FPTRingLabel(const FText& Name) : Font(PTStyle::Font(FontSize::Body, true))
		{
			const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
			Size = FVector2f(Measure->Measure(Name, Font));
			while (Size.X > 92.f && Font.Size > 7.f)
			{
				Font.Size -= 1.f;
				Size = FVector2f(Measure->Measure(Name, Font));
			}
		}
	};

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
	Gauge = InArgs._Gauge;
	ArtWidth = InArgs._ArtWidth;
	Caption = InArgs._Caption;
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
	if (PTTheme::Current() == PTTheme::EId::Uranium)
	{
		const float Before = GaugeShown;
		GaugeShown = FMath::FInterpTo(GaugeShown, FMath::Clamp(Gauge.Get(0.f), 0.f, 60.f), Step, 6.f);
		bChanged |= Before != GaugeShown;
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
	if (PTTheme::Active()) return PaintThemed(AllottedGeometry, OutDrawElements, LayerId, InWidgetStyle.GetColorAndOpacityTint().A);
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

	for (int32 i = 0; i < Entries.Num(); ++i)
	{
		const float Angle = -UE_HALF_PI + i * Width;
		const FLinearColor Lit = FMath::Lerp(Base, Hex(44, 50, 56, 248), Hover[i]);
		DrawArc(OutDrawElements, LayerId, AllottedGeometry, Middle, HoleRadius, Outer, Angle - Width * 0.5f + Seam, Angle + Width * 0.5f - Seam,
			Fade(FMath::Lerp(Lit, AccentColor, Selected[i])));

		PaintEntry(AllottedGeometry, OutDrawElements, LayerId + 1, i, Fade(FMath::Lerp(FMath::Lerp(TextNormal, FLinearColor::White, Hover[i]), OnAccent, Selected[i])));
	}
	return LayerId + 1;
}

void SPTMenuRing::PaintEntry(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer, int32 Index, const FLinearColor& Color) const
{
	const FPTRingLabel Label(Entries[Index].Name);
	const FVector2f Middle = FVector2f(Geometry.GetLocalSize()) * 0.5f;
	const float Angle = -UE_HALF_PI + Index * UE_TWO_PI / Entries.Num();
	const FVector2f Spot = Middle + FVector2f(FMath::Cos(Angle), FMath::Sin(Angle)) * ((HoleRadius + Diameter * 0.5f) * 0.5f + 2.f);
	// icon above, name below, together in the middle of the sector
	if (Entries[Index].Icon)
	{
		FSlateDrawElement::MakeBox(Out, Layer,
			Geometry.ToPaintGeometry(FVector2f(RingIconSize, RingIconSize), FSlateLayoutTransform(Spot + FVector2f(-RingIconSize * 0.5f, -RingIconSize * 0.5f - 9.f))),
			Entries[Index].Icon, ESlateDrawEffect::None, Color);
	}
	FSlateDrawElement::MakeText(Out, Layer,
		Geometry.ToPaintGeometry(Label.Size, FSlateLayoutTransform(Spot + FVector2f(-Label.Size.X * 0.5f, RingIconSize * 0.5f - 7.f))),
		Entries[Index].Name, Label.Font, ESlateDrawEffect::None, Color);
}

int32 SPTMenuRing::PaintThemed(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer, float Opacity) const
{
	const PTTheme::EId Theme = PTTheme::Current();
	const FVector2f Middle = FVector2f(Geometry.GetLocalSize()) * 0.5f;
	const float Outer = Diameter * 0.5f;
	const float Width = UE_TWO_PI / Entries.Num();
	const FLinearColor AccentColor = Accent.Get(DefaultAccent);
	const FLinearColor Ink = PTTheme::Ink(AccentColor);
	auto Fade = [Opacity](FLinearColor Color) { Color.A *= Opacity; return Color; };

	// the drawings go beyond the ring: never over the cards next to it
	const float Room = FMath::Max(Diameter, ArtWidth.Get(Diameter));
	const FVector2f ClipSize(Room, 1600.f);
	Out.PushClip(FSlateClippingZone(Geometry.ToPaintGeometry(ClipSize, FSlateLayoutTransform(Middle - ClipSize * 0.5f))));

	// both pictures were drawn on a canvas with the middle of the ring at this point
	const FVector2f CanvasMiddle(326.f, 520.f);
	auto DrawArt = [&](const TCHAR* Name)
	{
		if (const PTTheme::FArt* Art = PTTheme::Art(Name))
		{
			Layer = SPTThemeArt::Paint(*Art, Out, Layer, Geometry, Middle + Art->Offset - CanvasMiddle, Art->Size, AccentColor, Opacity) + 1;
		}
	};
	DrawArt(TEXT("ringback"));
	const PTTheme::FArt* Petal = PTTheme::Art(TEXT("petal"));
	if (!Petal)
	{
		DrawArc(Out, Layer++, Geometry, Middle, 0.f, Outer, 0.f, UE_TWO_PI, Fade(GroupBg));
		for (int32 i = 0; i < Entries.Num(); ++i)
		{
			if (Hover[i] + Selected[i] <= 0.f) continue;
			const float Angle = -UE_HALF_PI + i * Width;
			DrawArc(Out, Layer, Geometry, Middle, HoleRadius, Outer, Angle - Width * 0.5f, Angle + Width * 0.5f,
				Fade(FMath::Lerp(AccentColor.CopyWithNewOpacity(0.18f * Hover[i]), AccentColor, Selected[i])));
		}
		++Layer;
	}
	DrawArt(TEXT("ringfront"));
	if (Petal)
	{
		// blue rose: petals instead of sectors
		for (int32 i = 0; i < Entries.Num(); ++i)
		{
			const float Lit = FMath::Max(Selected[i], Hover[i] * 0.3f);
			if (Lit <= 0.f) continue;
			const FVector2f Pivot(70.f, 236.f);
			SPTThemeArt::Paint(*Petal, Out, Layer, Geometry, Middle - Pivot, Petal->Size, AccentColor, Opacity * Lit, i * Width, Pivot);
		}
		Layer += 3;
	}
	if (const PTTheme::FArt* Needle = PTTheme::Art(TEXT("needle")))
	{
		const FVector2f Pivot(20.f, 296.f);
		const float Angle = FMath::DegreesToRadians(-65.f + GaugeShown / 60.f * 130.f);
		Layer = SPTThemeArt::Paint(*Needle, Out, Layer, Geometry, Middle - Pivot, Needle->Size, AccentColor, Opacity, Angle, Pivot) + 1;
	}
	Out.PopClip();

	auto SmallText = [&](const FString& Text, const FVector2f& At, const FLinearColor& Color)
	{
		const FSlateFontInfo SmallFont = Font(FontSize::Tiny, true);
		const FVector2f Size = FVector2f(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Text, SmallFont));
		FSlateDrawElement::MakeText(Out, Layer, Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(At - Size * 0.5f)), Text, SmallFont, ESlateDrawEffect::None, Fade(Color));
	};
	for (int32 i = 0; i < Entries.Num(); ++i)
	{
		PaintEntry(Geometry, Out, Layer, i, Fade(FMath::Lerp(FMath::Lerp(TextNormal, TextTitle, Hover[i]), Ink, Selected[i])));
		if (Theme == PTTheme::EId::Blueprint)
		{
			// numbered like the parts of a drawing
			const float Angle = -UE_HALF_PI + i * Width;
			SmallText(FString::Printf(TEXT("%02d"), i + 1), Middle + FVector2f(FMath::Cos(Angle), FMath::Sin(Angle)) * (HoleRadius + 13.f), FMath::Lerp(TextDim, Ink, Selected[i]));
		}
	}
	if (!Caption.IsEmpty()) SmallText(Caption.ToString(), Middle + FVector2f(0.f, 90.f), TextDim);
	return Layer + 1;
}
