#include "UI/SPTChristmas.h"

#include "UI/PTStyle.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Misc/DateTime.h"
#include "HAL/PlatformTime.h"

namespace
{
	// snow behind the cards
	constexpr int32 FlakeCount = 110;
	constexpr int32 DriftLumps = 70;
	// roof: tree, snowman (pictures keep their aspect: tree 96 x 128, snowman 72 x 96)
	constexpr float TreeHeight = 96.f;
	constexpr float TreeWidth = TreeHeight * 96.f / 128.f;
	constexpr float TreeRightGap = 46.f;     // tree center from the window's right edge
	constexpr float SnowmanHeight = 62.f;
	constexpr float SnowmanWidth = SnowmanHeight * 72.f / 96.f;
	constexpr float SnowmanRightGap = 122.f; // snowman center from the window's right edge
	// light chain along the top edge
	constexpr float ChainHookGap = 82.f;     // wire hooks this far apart
	constexpr float ChainHookY = -9.f;       // hooks above the edge
	constexpr float ChainSag = 6.f;          // wire sags this much between two hooks
	constexpr float BulbGap = 15.f;
	constexpr float BulbSize = 5.5f;

	const FLinearColor SnowColor(0.87f, 0.92f, 1.f, 1.f);
	const FLinearColor SnowShade(0.56f, 0.65f, 0.82f, 1.f);
	const FLinearColor WireColor(0.01f, 0.03f, 0.015f, 1.f);
	const FLinearColor BulbColors[] = {
		FLinearColor(1.f, 0.06f, 0.05f),   // red
		FLinearColor(1.f, 0.62f, 0.05f),   // gold
		FLinearColor(0.08f, 0.85f, 0.18f), // green
		FLinearColor(0.12f, 0.35f, 1.f),   // blue
	};
	constexpr int32 BulbColorCount = UE_ARRAY_COUNT(BulbColors);

	/** baubles on the tree (fractions of the picture, from tools/christmas.py): they glow and twinkle */
	struct FTreeLight { float X, Y; int32 Color; };
	const FTreeLight TreeLights[] = {
		{ 0.40f, 0.33f, 0 }, { 0.60f, 0.40f, 1 }, { 0.33f, 0.55f, 3 }, { 0.62f, 0.60f, 0 },
		{ 0.48f, 0.70f, 1 }, { 0.26f, 0.77f, 0 }, { 0.72f, 0.78f, 3 },
	};
	constexpr int32 TreeLightCount = UE_ARRAY_COUNT(TreeLights);

	/** 0..1, soft on / off of one light (each light its own rhythm) */
	float Twinkle(double Time, int32 Index)
	{
		const float A = FMath::Sin(float(Time) * (1.3f + 0.37f * (Index % 5)) + Index * 2.1f);
		const float B = FMath::Sin(float(Time) * 0.7f + Index * 0.9f);
		return FMath::Clamp(0.55f + 0.3f * A + 0.15f * B, 0.f, 1.f);
	}
}

bool PTChristmas::IsSeason()
{
	static double NextCheck = -1.0;
	static bool bSeason = false;
	const double Now = FPlatformTime::Seconds();
	if (Now >= NextCheck)
	{
		NextCheck = Now + 60.0;
		const FDateTime Today = FDateTime::Now(); // local time of the computer
		const int32 Month = Today.GetMonth();
		bSeason = Month == 12 || (Month == 1 && Today.GetDay() <= 15);
	}
	return bSeason;
}

void SPTChristmas::Construct(const FArguments& InArgs)
{
	Part = InArgs._Part;
	Width = InArgs._Width;
	SetCanTick(false);
	// the drift and the swaying flakes would reach out over the window's bottom / side edges
	if (Part == EPart::Backdrop) SetClipping(EWidgetClipping::ClipToBounds);

	FRandomStream Rand(Part == EPart::Backdrop ? 1224 : 2512);
	if (Part == EPart::Backdrop)
	{
		SnowRand.Initialize(1224);
		Flakes.SetNum(FlakeCount); // placed on the first frame the area size is known
		// drift: lumps along the bottom, X as a fraction of the width, Y above the bottom line
		Lumps.Reserve(DriftLumps);
		for (int32 i = 0; i < DriftLumps; ++i)
		{
			FLump& L = Lumps.AddDefaulted_GetRef();
			L.X = (i + Rand.FRandRange(-0.4f, 0.4f)) / (DriftLumps - 1);
			L.R = Rand.FRandRange(7.f, 15.f);
			L.Y = Rand.FRandRange(-3.f, 2.f);
			L.Shade = Rand.FRand() < 0.35f ? 1.f : 0.f;
		}
	}
	else
	{
		// snow cap on the window edge: lumps every few units, a bit bigger towards the middle
		for (float X = 2.f; X < Width - 1.f; X += Rand.FRandRange(4.f, 7.f))
		{
			FLump& L = Lumps.AddDefaulted_GetRef();
			L.X = X;
			L.R = Rand.FRandRange(2.5f, 5.f);
			L.Y = Rand.FRandRange(-1.5f, 1.f);
			L.Shade = Rand.FRand() < 0.3f ? 1.f : 0.f;
		}
	}
	RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateSP(this, &SPTChristmas::OnTimer));
}

void SPTChristmas::SpawnFlake(FFlake& F, bool bAnywhere)
{
	const float Depth = SnowRand.FRand(); // near flakes: bigger, faster, brighter
	F.Depth = Depth;
	F.Pos = FVector2f(SnowRand.FRandRange(-10.f, SimSize.X + 10.f), bAnywhere ? SnowRand.FRandRange(-6.f, SimSize.Y) : SnowRand.FRandRange(-14.f, -4.f));
	// far flakes are tiny dots, nearer ones real six-armed crystals that turn while they fall
	F.Shape = Depth < 0.35f ? -1 : SnowRand.RandRange(0, 2);
	F.Size = F.Shape < 0 ? FMath::Lerp(1.5f, 3.f, Depth / 0.35f) : FMath::Lerp(6.f, 15.f, FMath::Square((Depth - 0.35f) / 0.65f));
	F.Angle = SnowRand.FRandRange(0.f, 2.f * PI);
	F.Spin = SnowRand.FRandRange(0.4f, 1.6f) * (SnowRand.FRand() < 0.5f ? -1.f : 1.f);
	F.Fall = FMath::Lerp(14.f, 46.f, Depth) * SnowRand.FRandRange(0.85f, 1.15f);
	F.Flutter = SnowRand.FRandRange(4.f, 16.f);
	F.FlutterFreq = SnowRand.FRandRange(0.6f, 2.2f);
	F.Phase = SnowRand.FRandRange(0.f, 2.f * PI);
	F.Alpha = FMath::Lerp(0.3f, 0.85f, Depth);
	F.VelX = 0.f;
}

void SPTChristmas::StepSnow(float Dt)
{
	if (AreaSize.X < 1.f || AreaSize.Y < 1.f) return;
	if (SimSize.X < 1.f)
	{
		SimSize = AreaSize;
		for (FFlake& F : Flakes) SpawnFlake(F, true);
	}
	else if (AreaSize != SimSize)
	{
		const FVector2f Scale(AreaSize.X / SimSize.X, AreaSize.Y / SimSize.Y);
		for (FFlake& F : Flakes) F.Pos *= Scale;
		SimSize = AreaSize;
	}
	SimTime += Dt;
	const float T = float(SimTime);
	// wind: slow gusts that come and go, the same for all flakes (near flakes feel more of it)
	const float Wind = 9.f * FMath::Sin(T * 0.21f) + 6.f * FMath::Sin(T * 0.57f + 1.3f) + 3.f * FMath::Sin(T * 1.9f + 0.4f);
	const float Follow = FMath::Min(1.f, Dt * 2.5f); // inertia: sideways speed follows wind and flutter softly
	for (FFlake& F : Flakes)
	{
		const float Flutter = F.Flutter * FMath::Sin(T * F.FlutterFreq + F.Phase);
		F.VelX += (Wind * (0.4f + 0.6f * F.Depth) + Flutter - F.VelX) * Follow;
		// flakes slow down a little while they flutter sideways (they tumble)
		const float Fall = F.Fall * (1.f - 0.25f * FMath::Abs(FMath::Sin(T * F.FlutterFreq * 0.5f + F.Phase)));
		F.Pos += FVector2f(F.VelX, Fall) * Dt;
		F.Angle += (F.Spin + F.VelX * 0.02f) * Dt;
		if (F.Pos.Y > SimSize.Y + 6.f) SpawnFlake(F, false);
		else if (F.Pos.X < -12.f) F.Pos.X += SimSize.X + 24.f;
		else if (F.Pos.X > SimSize.X + 12.f) F.Pos.X -= SimSize.X + 24.f;
	}
}

EActiveTimerReturnType SPTChristmas::OnTimer(double InCurrentTime, float InDeltaTime)
{
	// only runs while the widget is painted (collapsed = no paint = no timer)
	if (Part == EPart::Backdrop) StepSnow(FMath::Clamp(InDeltaTime, 0.f, 0.05f));
	Invalidate(EInvalidateWidgetReason::Paint);
	return EActiveTimerReturnType::Continue;
}

FVector2D SPTChristmas::ComputeDesiredSize(float) const
{
	return Part == EPart::Roof ? FVector2D(Width, RoofHeight + RoofOverlap) : FVector2D::ZeroVector;
}

int32 SPTChristmas::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const float Tint = InWidgetStyle.GetColorAndOpacityTint().A;
	const double Time = FSlateApplication::Get().GetCurrentTime();
	return Part == EPart::Roof
		? PaintRoof(AllottedGeometry, OutDrawElements, LayerId, Tint, Time)
		: PaintBackdrop(AllottedGeometry, OutDrawElements, LayerId, Tint, Time);
}

int32 SPTChristmas::PaintBackdrop(const FGeometry& G, FSlateWindowElementList& Out, int32 LayerId, float Tint, double Time) const
{
	const FVector2D Local = G.GetLocalSize();
	const FVector2f Size(float(Local.X), float(Local.Y));
	AreaSize = Size; // for the simulation (active timer)
	if (Size.X < 1.f || Size.Y < 1.f) return LayerId;
	const FSlateBrush* Dot = PTStyle::Icon(TEXT("xmas_dot"));
	auto DrawDot = [&](int32 Layer, const FVector2f& Center, float D, const FLinearColor& C, ESlateDrawEffect Effect)
	{
		FSlateDrawElement::MakeBox(Out, Layer, G.ToPaintGeometry(FVector2f(D, D), FSlateLayoutTransform(Center - FVector2f(D * 0.5f))),
			Dot, Effect, C);
	};

	// falling snow (simulated in StepSnow). No pixel snapping: slow flakes glide smoothly instead of jumping pixel by pixel
	if (SimSize.X >= 1.f)
	{
		const FSlateBrush* Crystals[3] = { PTStyle::Icon(TEXT("xmas_flake0")), PTStyle::Icon(TEXT("xmas_flake1")), PTStyle::Icon(TEXT("xmas_flake2")) };
		for (const FFlake& F : Flakes)
		{
			const FLinearColor C(SnowColor.R, SnowColor.G, SnowColor.B, F.Alpha * 0.8f * Tint);
			if (F.Shape < 0)
			{
				DrawDot(LayerId, F.Pos, F.Size, C, ESlateDrawEffect::NoPixelSnapping);
				continue;
			}
			// crystal, turned around its middle
			const FVector2f Box(F.Size, F.Size);
			const FGeometry Child = G.MakeChild(Box, FSlateLayoutTransform(F.Pos - Box * 0.5f), FSlateRenderTransform(FQuat2f(F.Angle)), FVector2f(0.5f, 0.5f));
			FSlateDrawElement::MakeBox(Out, LayerId, Child.ToPaintGeometry(), Crystals[F.Shape], ESlateDrawEffect::NoPixelSnapping, C);
		}
	}

	// snow drift along the bottom (shaded lumps first, white ones on top)
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		for (const FLump& L : Lumps)
		{
			if ((L.Shade > 0.5f) != (Pass == 0)) continue;
			const FLinearColor C = Pass == 0 ? SnowShade : SnowColor;
			DrawDot(LayerId + 1, FVector2f(L.X * Size.X, Size.Y + 3.f - L.Y), L.R * 2.f, FLinearColor(C.R, C.G, C.B, 0.85f * Tint), ESlateDrawEffect::None);
		}
	}
	return LayerId + 1;
}

int32 SPTChristmas::PaintRoof(const FGeometry& G, FSlateWindowElementList& Out, int32 LayerId, float Tint, double Time) const
{
	const float W = Width;
	const float Edge = RoofHeight; // y of the window's top edge in this widget
	const FSlateBrush* Dot = PTStyle::Icon(TEXT("xmas_dot"));
	const FSlateBrush* Glow = PTStyle::Icon(TEXT("iris_spark"));
	auto DrawAt = [&](int32 Layer, const FSlateBrush* Brush, const FVector2f& Center, float D, const FLinearColor& C)
	{
		FSlateDrawElement::MakeBox(Out, Layer, G.ToPaintGeometry(FVector2f(D, D), FSlateLayoutTransform(Center - FVector2f(D * 0.5f))),
			Brush, ESlateDrawEffect::None, C);
	};
	auto WithAlpha = [Tint](const FLinearColor& C, float A) { return FLinearColor(C.R, C.G, C.B, A * Tint); };

	// 1) snow lying on the window's top edge (a thin band so there are no gaps, lumps on it)
	FSlateDrawElement::MakeBox(Out, LayerId, G.ToPaintGeometry(FVector2f(W, 4.f), FSlateLayoutTransform(FVector2f(0.f, Edge - 2.5f))),
		PTStyle::White(), ESlateDrawEffect::None, WithAlpha(SnowColor, 1.f));
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		for (const FLump& L : Lumps)
		{
			if ((L.Shade > 0.5f) != (Pass == 0)) continue;
			DrawAt(LayerId, Dot, FVector2f(L.X, Edge - 1.f + L.Y), L.R * 2.f, WithAlpha(Pass == 0 ? SnowShade : SnowColor, 1.f));
		}
	}

	// 2) light chain: wire sags between hooks, bulbs hang below it and twinkle
	const int32 Spans = FMath::Max(1, FMath::RoundToInt((W - 8.f) / ChainHookGap));
	const float SpanW = (W - 8.f) / Spans;
	auto WireY = [&](float X)
	{
		const float T = FMath::Fmod(X - 4.f, SpanW) / SpanW; // 0..1 within a span
		return Edge + ChainHookY + ChainSag * 4.f * T * (1.f - T);
	};
	TArray<FVector2f> Wire;
	for (float X = 4.f; X <= W - 4.f + 0.01f; X += 3.f) Wire.Add(FVector2f(X, WireY(FMath::Min(X, W - 4.01f))));
	FSlateDrawElement::MakeLines(Out, LayerId + 1, G.ToPaintGeometry(), Wire, ESlateDrawEffect::None, WithAlpha(WireColor, 0.95f), true, 1.4f);
	int32 Index = 0;
	for (float X = 4.f + BulbGap * 0.5f; X < W - 4.f; X += BulbGap, ++Index)
	{
		const FVector2f Bulb(X, WireY(X) + 3.5f);
		const FLinearColor& C = BulbColors[Index % BulbColorCount];
		const float On = Twinkle(Time, Index);
		DrawAt(LayerId + 1, Glow, Bulb, 15.f + 5.f * On, WithAlpha(C, 0.18f + 0.4f * On));
		// socket, then the bulb (dim when off, bright with a white core when on)
		DrawAt(LayerId + 2, Dot, Bulb - FVector2f(0.f, 2.6f), 2.6f, WithAlpha(WireColor, 1.f));
		DrawAt(LayerId + 2, Dot, Bulb, BulbSize, WithAlpha(FMath::Lerp(C * 0.35f, C, On), 1.f));
		DrawAt(LayerId + 3, Dot, Bulb - FVector2f(0.6f, 0.6f), BulbSize * 0.45f, FLinearColor(1.f, 1.f, 1.f, 0.65f * On * Tint));
	}

	// 3) snowman and tree standing on the snow (feet just inside the snow cap)
	auto DrawPicture = [&](int32 Layer, const TCHAR* Name, float CenterX, float PicW, float PicH) -> FVector2f
	{
		const FVector2f TopLeft(CenterX - PicW * 0.5f, Edge + 2.f - PicH);
		FSlateDrawElement::MakeBox(Out, Layer, G.ToPaintGeometry(FVector2f(PicW, PicH), FSlateLayoutTransform(TopLeft)),
			PTStyle::Icon(Name), ESlateDrawEffect::None, FLinearColor(1.f, 1.f, 1.f, Tint));
		return TopLeft;
	};
	DrawPicture(LayerId + 4, TEXT("xmas_snowman"), W - SnowmanRightGap, SnowmanWidth, SnowmanHeight);
	const FVector2f TreeTopLeft = DrawPicture(LayerId + 4, TEXT("xmas_tree"), W - TreeRightGap, TreeWidth, TreeHeight);

	// baubles on the tree glow and twinkle, the star shines softly
	for (int32 i = 0; i < TreeLightCount; ++i)
	{
		const FTreeLight& L = TreeLights[i];
		const float On = Twinkle(Time * 0.8, 40 + i);
		DrawAt(LayerId + 5, Glow, TreeTopLeft + FVector2f(L.X * TreeWidth, L.Y * TreeHeight), 11.f + 6.f * On,
			WithAlpha(BulbColors[L.Color], 0.15f + 0.5f * On));
	}
	const float Star = 0.5f + 0.5f * FMath::Sin(float(Time) * 1.6f);
	DrawAt(LayerId + 5, Glow, TreeTopLeft + FVector2f(0.5f * TreeWidth, 0.075f * TreeHeight), 20.f + 8.f * Star,
		WithAlpha(FLinearColor(1.f, 0.75f, 0.25f), 0.25f + 0.35f * Star));
	return LayerId + 5;
}
