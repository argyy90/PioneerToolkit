#include "UI/SPTThemeWidgets.h"

#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "UI/PTStyle.h"

using namespace PTStyle;

// ---------------------------------------------------------------- SPTThemeArt

void SPTThemeArt::Construct(const FArguments& InArgs)
{
	Art = PTTheme::Art(*InArgs._Name.ToString());
	Accent = InArgs._Accent;
	bFill = InArgs._Fill;
	SetVisibility(EVisibility::HitTestInvisible);
}

int32 SPTThemeArt::Paint(const PTTheme::FArt& Art, FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FVector2f& Position,
	const FVector2f& Size, const FLinearColor& Accent, float Opacity, float Angle, const FVector2f& Pivot)
{
	auto Draw = [&](const TSharedPtr<FSlateBrush>& Brush, const FLinearColor& Tint)
	{
		if (!Brush.IsValid()) return;
		const FPaintGeometry Place = Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(Position));
		const FLinearColor Color = Tint.CopyWithNewOpacity(Tint.A * Opacity);
		if (Angle == 0.f) FSlateDrawElement::MakeBox(Out, Layer, Place, Brush.Get(), ESlateDrawEffect::None, Color);
		else FSlateDrawElement::MakeRotatedBox(Out, Layer, Place, Brush.Get(), ESlateDrawEffect::None, Angle, TOptional<FVector2f>(Pivot), FSlateDrawElement::RelativeToElement, Color);
		++Layer;
	};
	Draw(Art.Fixed, FLinearColor::White);
	Draw(Art.Accent, Accent);
	if (Art.Ink.IsValid()) Draw(Art.Ink, PTTheme::Ink(Accent));
	return Layer;
}

int32 SPTThemeArt::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	if (!Art) return LayerId;
	const FVector2f Size = bFill ? FVector2f(AllottedGeometry.GetLocalSize()) : Art->Size;
	return Paint(*Art, OutDrawElements, LayerId, AllottedGeometry, FVector2f::ZeroVector, Size, Accent.Get(DefaultAccent), InWidgetStyle.GetColorAndOpacityTint().A);
}

// ---------------------------------------------------------------- SPTSwitchBox

namespace
{
	/** space of a themed switch; the pictures may be larger (glow of a lamp) and are centered on it */
	FVector2f ThemeSwitchSize()
	{
		return PTTheme::Current() == PTTheme::EId::DayShift ? FVector2f(26.f, 14.f) : FVector2f(14.f, 14.f);
	}
}

void SPTSwitchBox::Construct(const FArguments& InArgs)
{
	Inner = InArgs._Inner;
	Brush = InArgs._Brush ? InArgs._Brush : White();
	Color = InArgs._Color.IsSet() ? InArgs._Color : TAttribute<FLinearColor>(ControlBg);
}

void SPTSwitchBox::SetColor(const FLinearColor& NewColor)
{
	Color = NewColor;
	Invalidate(EInvalidateWidgetReason::Paint);
}

float SPTSwitchBox::Gap(float DefaultGap)
{
	return PTTheme::Active() ? FMath::Max(6.f, DefaultGap - 3.f) : DefaultGap;
}

FVector2D SPTSwitchBox::ComputeDesiredSize(float) const
{
	return PTTheme::Active() ? FVector2D(ThemeSwitchSize()) : FVector2D(Inner + 2.f, Inner + 2.f);
}

int32 SPTSwitchBox::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FLinearColor Fill = Color.Get();
	const float Opacity = InWidgetStyle.GetColorAndOpacityTint().A;
	const FVector2f Size = FVector2f(AllottedGeometry.GetLocalSize());
	if (const PTTheme::FArt* Art = PTTheme::Art(Fill.Equals(ControlBg) ? TEXT("swoff") : TEXT("swon")))
	{
		return SPTThemeArt::Paint(*Art, OutDrawElements, LayerId, AllottedGeometry, (Size - Art->Size) * 0.5f, Art->Size, Fill, Opacity);
	}
	auto Fade = [Opacity](const FLinearColor& C) { return C.CopyWithNewOpacity(C.A * Opacity); };
	FSlateDrawElement::MakeBox(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(), Brush, ESlateDrawEffect::None, Fade(ControlOutline));
	FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1, AllottedGeometry.ToPaintGeometry(Size - FVector2f(2.f, 2.f), FSlateLayoutTransform(FVector2f(1.f, 1.f))),
		Brush, ESlateDrawEffect::None, Fade(Fill));
	return LayerId + 1;
}

// ---------------------------------------------------------------- SPTSliderBar

namespace
{
	/** slanted or straight stripes over a bar: Width wide, one every Step px, clipped to the bar */
	void DrawStripes(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FVector2f& Position, const FVector2f& Size,
		float Width, float Step, float First, bool bSlanted, const FLinearColor& Color)
	{
		const FSlateResourceHandle Handle = FSlateApplication::Get().GetRenderer()->GetResourceHandle(*White());
		const FSlateShaderResourceProxy* Proxy = Handle.GetResourceProxy();
		const FVector2f UV = Proxy ? Proxy->StartUV + Proxy->SizeUV * 0.5f : FVector2f(0.5f, 0.5f);
		const FSlateRenderTransform& Transform = Geometry.GetAccumulatedRenderTransform();
		const FColor Packed = Color.ToFColor(true);
		const float Slant = bSlanted ? Size.Y : 0.f;
		TArray<FSlateVertex> Vertices;
		TArray<SlateIndex> Indices;
		for (float X = First - Slant; X < Size.X; X += Step)
		{
			const FVector2f Corners[4] = { FVector2f(X + Slant, 0.f), FVector2f(X + Slant + Width, 0.f), FVector2f(X + Width, Size.Y), FVector2f(X, Size.Y) };
			const int32 Base = Vertices.Num();
			for (const FVector2f& Corner : Corners)
			{
				const FVector2f Point = Position + FVector2f(FMath::Clamp(Corner.X, 0.f, Size.X), Corner.Y);
				Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Transform, Point, UV, Packed));
			}
			Indices.Append({ SlateIndex(Base), SlateIndex(Base + 1), SlateIndex(Base + 2), SlateIndex(Base), SlateIndex(Base + 2), SlateIndex(Base + 3) });
		}
		if (Indices.Num() > 0) FSlateDrawElement::MakeCustomVerts(Out, Layer, Handle, Vertices, Indices, nullptr, 0, 0);
	}
}

void SPTSliderBar::Construct(const FArguments& InArgs)
{
	Value = InArgs._Value;
	Accent = InArgs._Accent;
	SetVisibility(EVisibility::HitTestInvisible);
}

int32 SPTSliderBar::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const PTTheme::EId Theme = PTTheme::Current();
	const bool bThin = Theme == PTTheme::EId::DayShift || Theme == PTTheme::EId::BlueRose;
	const float Height = bThin ? 6.f : 9.f;
	const FVector2f Size = FVector2f(AllottedGeometry.GetLocalSize());
	const FVector2f BarAt(0.f, (Size.Y - Height) * 0.5f);
	const float Part = FMath::Clamp(Value.Get(0.f), 0.f, 1.f);
	const FLinearColor AccentColor = Accent.Get(DefaultAccent);
	const float Opacity = InWidgetStyle.GetColorAndOpacityTint().A;
	auto Fade = [Opacity](const FLinearColor& C) { return C.CopyWithNewOpacity(C.A * Opacity); };
	const FSlateBrush* BarBrush = bThin ? PTTheme::RowBox() : White();

	FLinearColor Empty = Hex(0x15, 0x13, 0x11);
	if (Theme == PTTheme::EId::Blueprint) Empty = Hex(0x11, 0x13, 0x16);
	else if (Theme == PTTheme::EId::Uranium) Empty = Hex(0x0a, 0x0b, 0x0a);
	else if (Theme == PTTheme::EId::DayShift) Empty = Hex(0xd9, 0xde, 0xe2);
	else if (Theme == PTTheme::EId::BlueRose) Empty = Hex(0x0d, 0x0f, 0x24);

	if (!bThin)
	{
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(FVector2f(Size.X, Height), FSlateLayoutTransform(BarAt)), BarBrush, ESlateDrawEffect::None, Fade(ControlOutline));
	}
	const float Line = bThin ? 0.f : 1.f;
	const FVector2f InnerAt = BarAt + FVector2f(Line, Line);
	const FVector2f InnerSize(FMath::Max(0.f, Size.X - Line * 2.f), Height - Line * 2.f);
	FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1, AllottedGeometry.ToPaintGeometry(InnerSize, FSlateLayoutTransform(InnerAt)), BarBrush, ESlateDrawEffect::None, Fade(Empty));
	const FVector2f FillSize(InnerSize.X * Part, InnerSize.Y);
	if (FillSize.X >= 1.f)
	{
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 2, AllottedGeometry.ToPaintGeometry(FillSize, FSlateLayoutTransform(InnerAt)), BarBrush, ESlateDrawEffect::None, Fade(AccentColor));
		if (Theme == PTTheme::EId::Workshop) DrawStripes(OutDrawElements, LayerId + 3, AllottedGeometry, InnerAt, FillSize, 7.07f, 14.14f, 0.f, true, FLinearColor(0.f, 0.f, 0.f, 0.28f * Opacity));
		else if (Theme == PTTheme::EId::Blueprint) DrawStripes(OutDrawElements, LayerId + 3, AllottedGeometry, InnerAt, FillSize, 2.83f, 8.49f, 0.f, true, Fade(Hex(24, 27, 31, 191)));
		else if (Theme == PTTheme::EId::Uranium) DrawStripes(OutDrawElements, LayerId + 3, AllottedGeometry, InnerAt, FillSize, 3.f, 14.f, 11.f, false, Fade(Hex(0x0a, 0x0b, 0x0a)));
	}
	if (const PTTheme::FArt* Thumb = PTTheme::Art(TEXT("thumb")))
	{
		const FVector2f At(FMath::Clamp(Size.X * Part - Thumb->Size.X * 0.5f, 0.f, FMath::Max(0.f, Size.X - Thumb->Size.X)), (Size.Y - Thumb->Size.Y) * 0.5f);
		SPTThemeArt::Paint(*Thumb, OutDrawElements, LayerId + 4, AllottedGeometry, At, Thumb->Size, AccentColor, Opacity);
	}
	return LayerId + 6;
}

// ---------------------------------------------------------------- SPTGaugeHand

void SPTGaugeHand::Construct(const FArguments& InArgs)
{
	Value = InArgs._Value;
	Accent = InArgs._Accent;
	Length = InArgs._Length;
	SetVisibility(EVisibility::HitTestInvisible);
}

int32 SPTGaugeHand::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FVector2f Middle = FVector2f(AllottedGeometry.GetLocalSize()) * 0.5f;
	const float Angle = FMath::DegreesToRadians(FMath::Lerp(-70.f, 70.f, FMath::Clamp(Value.Get(0.f), 0.f, 1.f)));
	const FVector2f Direction(FMath::Sin(Angle), -FMath::Cos(Angle));
	const FLinearColor C = Accent.Get(DefaultAccent);
	FSlateDrawElement::MakeLines(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(), TArray<FVector2f>{ Middle + Direction * 6.f, Middle + Direction * Length },
		ESlateDrawEffect::None, C.CopyWithNewOpacity(C.A * InWidgetStyle.GetColorAndOpacityTint().A), true, 2.5f);
	return LayerId;
}
