#include "UI/SPTIris.h"

#include "UI/PTStyle.h"
#include "UI/SPTIrisBuddy.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "Math/RandomStream.h"
#include "Rendering/DrawElements.h"

namespace
{
	constexpr float IrisFallbackAspect = 331.f / 512.f; // width / height of Resources/Icons/iris.png

	// entrance timeline (s)
	constexpr int32 IrisSparkCount = 80;
	constexpr float IrisSparkMaxDelay = 0.45f;  // sparkles set off one after another
	constexpr float IrisSparkFlight = 0.75f;    // from around her to the spot on her
	constexpr float IrisSparkAfter = 0.9f;      // after landing: drift up and fade
	constexpr float IrisFormStart = 0.45f;      // she starts to show
	constexpr float IrisFormEnd = 1.25f;        // fully there
	constexpr float IrisTintEnd = 1.6f;         // blue tint gone
	constexpr float IrisEntranceEnd = IrisSparkMaxDelay + IrisSparkFlight + IrisSparkAfter;
	constexpr float IrisWaveBlend = 0.18f;      // her picture <-> the wave animation
	constexpr float IrisWaveAfterEntrance = IrisEntranceEnd; // a wave asked for during the entrance starts right after it
	constexpr float IrisWaveInEntrance = IrisFormEnd;        // her entrance: she forms as the first wave picture and waves once she is there

	const FLinearColor IrisDeepBlue(0.16f, 0.36f, 1.f);   // like the rose
	const FLinearColor IrisPaleBlue(0.62f, 0.82f, 1.f);

	float Smooth(float A) { A = FMath::Clamp(A, 0.f, 1.f); return A * A * (3.f - 2.f * A); }
	float EaseInOut(float A) { A = FMath::Clamp(A, 0.f, 1.f); return A < 0.5f ? 4.f * A * A * A : 1.f - FMath::Pow(-2.f * A + 2.f, 3.f) * 0.5f; }
}

void SPTIris::Construct(const FArguments& InArgs)
{
	Height = InArgs._Height;
	SetVisibility(EVisibility::HitTestInvisible);
}

float SPTIris::WidthFor(float InHeight)
{
	float Aspect = IrisFallbackAspect;
	if (const UTexture2D* T = PTStyle::IconTexture(TEXT("iris")))
	{
		if (T->GetSizeY() > 0) Aspect = float(T->GetSizeX()) / float(T->GetSizeY());
	}
	return InHeight * Aspect;
}

FVector2D SPTIris::ComputeDesiredSize(float) const
{
	const float H = Height.Get();
	return FVector2D(WidthFor(H), H);
}

void SPTIris::Show(bool bEntrance)
{
	bShown = true;
	if (!bEntrance)
	{
		EntranceStart = -1.0;
		Invalidate(EInvalidateWidgetReason::Paint);
		return;
	}

	// new sparkles each time: they land on her (mostly body and face, a few on the helmet and hair)
	FRandomStream Rand(static_cast<int32>(FPlatformTime::Cycles()));
	Sparks.Reset(IrisSparkCount);
	for (int32 i = 0; i < IrisSparkCount; ++i)
	{
		FSpark& S = Sparks.AddDefaulted_GetRef();
		S.To = FVector2f(Rand.FRandRange(0.2f, 0.8f), Rand.FRandRange(0.06f, 0.95f));
		const float Angle = Rand.FRandRange(0.f, 2.f * PI);
		const float Dist = Rand.FRandRange(0.45f, 0.85f);
		S.From = FVector2f(0.5f + FMath::Cos(Angle) * Dist * 0.8f, 0.5f + FMath::Sin(Angle) * Dist);
		S.Delay = Rand.FRandRange(0.f, IrisSparkMaxDelay);
		S.Swirl = Rand.FRandRange(0.12f, 0.28f); // all bend the same way: a swirl around her
		S.Size = Rand.FRandRange(0.025f, 0.06f);
		S.Drift = Rand.FRandRange(0.04f, 0.14f);
		S.Hue = Rand.FRand();
	}

	EntranceStart = FSlateApplication::Get().GetCurrentTime();
	// she appears waving: the sparkles form the wave animation, which turns into her picture at its end
	WaveStart = EntranceStart + IrisWaveInEntrance;
	bWaveFromEntrance = true;
	EnsureTimer();
	Invalidate(EInvalidateWidgetReason::Paint);
}

void SPTIris::EnsureTimer()
{
	if (bTimerActive) return;
	bTimerActive = true;
	RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateSP(this, &SPTIris::OnTimer));
}

void SPTIris::Wave()
{
	if (!bShown) return;
	const double Now = FSlateApplication::Get().GetCurrentTime();
	if (IsWaving(Now)) return;
	WaveStart = EntranceStart >= 0.0 ? EntranceStart + IrisWaveAfterEntrance : Now;
	bWaveFromEntrance = false;
	EnsureTimer();
	Invalidate(EInvalidateWidgetReason::Paint);
}

bool SPTIris::IsWaving(double Now) const
{
	return WaveStart >= 0.0 && Now - WaveStart < PTIrisAnim::Duration(EPTIrisClip::Wave);
}

void SPTIris::Hide()
{
	bShown = false;
	EntranceStart = -1.0;
	WaveStart = -1.0;
	Invalidate(EInvalidateWidgetReason::Paint);
}

EActiveTimerReturnType SPTIris::OnTimer(double InCurrentTime, float InDeltaTime)
{
	Invalidate(EInvalidateWidgetReason::Paint);
	const double Now = FSlateApplication::Get().GetCurrentTime();
	if (EntranceStart >= 0.0 && Now - EntranceStart >= IrisEntranceEnd)
	{
		EntranceStart = -1.0;
		Sparks.Reset();
	}
	const bool bWaveLeft = WaveStart >= 0.0 && Now - WaveStart < PTIrisAnim::Duration(EPTIrisClip::Wave);
	if (!bWaveLeft) WaveStart = -1.0;
	if (EntranceStart < 0.0 && WaveStart < 0.0)
	{
		bTimerActive = false;
		return EActiveTimerReturnType::Stop;
	}
	return EActiveTimerReturnType::Continue;
}

int32 SPTIris::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	if (!bShown) return LayerId;
	const float Tint = InWidgetStyle.GetColorAndOpacityTint().A;

	// picture in the allotted box, bottom aligned (feet on the window's bottom line), aspect kept
	const FVector2f Area = AllottedGeometry.GetLocalSize();
	float H = Area.Y;
	float W = WidthFor(H);
	if (W > Area.X && W > 0.f) { H *= Area.X / W; W = Area.X; }
	const FVector2f Pos((Area.X - W) * 0.5f, Area.Y - H);

	const double Now = FSlateApplication::Get().GetCurrentTime();
	const bool bEntrance = EntranceStart >= 0.0 && Now - EntranceStart < IrisEntranceEnd;
	const bool bWave = WaveStart >= 0.0 && Now >= WaveStart && IsWaving(Now);
	const int32 WaveFrames = PTIrisAnim::NumFrames(EPTIrisClip::Wave);
	auto WaveFrame = [&]() { return FMath::Clamp(FMath::FloorToInt(float(Now - WaveStart) * PTIrisAnim::Fps), 0, WaveFrames - 1); };
	if (bWave && !bEntrance)
	{
		// waving: her picture blends into the animation and back at the end (feet stay on the same line)
		const float WT = float(Now - WaveStart);
		const float Len = PTIrisAnim::Duration(EPTIrisClip::Wave);
		// coming from the entrance she already is the animation: only the end blends into her picture
		const float A = (bWaveFromEntrance ? 1.f : Smooth(WT / IrisWaveBlend)) * Smooth((Len - WT) / IrisWaveBlend);
		if (A < 1.f)
		{
			FSlateDrawElement::MakeBox(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(FVector2f(W, H), FSlateLayoutTransform(Pos)),
				PTStyle::Icon(TEXT("iris")), ESlateDrawEffect::None, FLinearColor(1.f, 1.f, 1.f, (1.f - A) * Tint));
		}
		const int32 Frame = WaveFrame();
		// her picture has a little room above the helmet and below the feet (crop padding): the figure is ~97 % of it
		PTIrisAnim::Paint(EPTIrisClip::Wave, Frame, AllottedGeometry, OutDrawElements, LayerId + 1,
			FVector2f(Pos.X + W * 0.5f, Pos.Y + H * 0.988f), H * 0.975f, FLinearColor(1.f, 1.f, 1.f, A * Tint));
		return LayerId + 2;
	}
	if (!bEntrance)
	{
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(FVector2f(W, H), FSlateLayoutTransform(Pos)),
			PTStyle::Icon(TEXT("iris")), ESlateDrawEffect::None, FLinearColor(1.f, 1.f, 1.f, Tint));
		return LayerId + 1;
	}

	const float T = float(Now - EntranceStart);
	const FSlateBrush* Spark = PTStyle::Icon(TEXT("iris_spark"));
	auto ToLocal = [&](const FVector2f& F) { return Pos + FVector2f(F.X * W, F.Y * H); };
	auto DrawSpark = [&](int32 Layer, const FVector2f& Center, float Size, const FLinearColor& Color)
	{
		FSlateDrawElement::MakeBox(OutDrawElements, Layer,
			AllottedGeometry.ToPaintGeometry(FVector2f(Size, Size), FSlateLayoutTransform(Center - FVector2f(Size, Size) * 0.5f)),
			Spark, ESlateDrawEffect::None, Color);
	};

	// 1) blue glow behind her: swells while the sparkles gather, fades once she is there
	const float Glow = Smooth(T / 0.8f) * (1.f - Smooth((T - 1.0f) / 0.8f));
	if (Glow > 0.f)
	{
		FLinearColor C = IrisDeepBlue; C.A = 0.45f * Glow * Tint;
		DrawSpark(LayerId, ToLocal(FVector2f(0.5f, 0.52f)), H * (0.9f + 0.15f * Glow), C);
	}

	// 2) Iris forms out of the glow: fades in, slightly grows from her feet, blue tint fades to her own colors
	const float Form = Smooth((T - IrisFormStart) / (IrisFormEnd - IrisFormStart));
	if (Form > 0.f)
	{
		const float Blue = 1.f - Smooth((T - IrisFormStart) / (IrisTintEnd - IrisFormStart));
		const float Scale = 0.94f + 0.06f * Form;
		const FVector2f Size(W * Scale, H * Scale);
		const FVector2f P(Pos.X + (W - Size.X) * 0.5f, Pos.Y + (H - Size.Y));
		const FLinearColor C = FMath::Lerp(FLinearColor::White, IrisPaleBlue, Blue * 0.8f);
		if (bWaveFromEntrance && WaveStart >= 0.0)
		{
			// she forms as the wave animation (first picture until she is there, then she waves)
			PTIrisAnim::Paint(EPTIrisClip::Wave, Now < WaveStart ? 0 : WaveFrame(), AllottedGeometry, OutDrawElements, LayerId + 1,
				FVector2f(P.X + Size.X * 0.5f, P.Y + Size.Y * 0.988f), Size.Y * 0.975f, FLinearColor(C.R, C.G, C.B, Form * Tint));
		}
		else
		{
			FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1, AllottedGeometry.ToPaintGeometry(Size, FSlateLayoutTransform(P)),
				PTStyle::Icon(TEXT("iris")), ESlateDrawEffect::None, FLinearColor(C.R, C.G, C.B, Form * Tint));
		}
	}

	// 3) sparkles: swirl in, flash where they land, then drift up and fade like fireflies
	for (const FSpark& S : Sparks)
	{
		const float Local = T - S.Delay;
		if (Local <= 0.f) continue;
		FVector2f F;
		float Alpha, SizeMul;
		if (Local < IrisSparkFlight)
		{
			const float A = Local / IrisSparkFlight;
			const float E = EaseInOut(A);
			const FVector2f Dir = S.To - S.From;
			const FVector2f Side(-Dir.Y, Dir.X);
			F = S.From + Dir * E + Side.GetSafeNormal() * (FMath::Sin(E * PI) * S.Swirl);
			Alpha = Smooth(A / 0.25f);
			SizeMul = 0.8f + 0.4f * E + (A > 0.85f ? (A - 0.85f) / 0.15f * 0.8f : 0.f); // little flash on landing
		}
		else
		{
			const float A = FMath::Clamp((Local - IrisSparkFlight) / IrisSparkAfter, 0.f, 1.f);
			F = S.To - FVector2f(0.f, S.Drift * Smooth(A));
			Alpha = 1.f - Smooth(A);
			SizeMul = 1.6f - 0.9f * A;
		}
		if (Alpha <= 0.f) continue;
		FLinearColor C = FMath::Lerp(IrisDeepBlue, IrisPaleBlue, S.Hue);
		C.A = Alpha * Tint;
		const float Size = S.Size * H * SizeMul;
		DrawSpark(LayerId + 2, ToLocal(F), Size, C);
		// bright core
		DrawSpark(LayerId + 2, ToLocal(F), Size * 0.35f, FLinearColor(1.f, 1.f, 1.f, Alpha * 0.8f * Tint));
	}
	return LayerId + 3;
}
