#include "UI/SPTRose.h"

#include "UI/PTStyle.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"

namespace
{
	constexpr int32 RoseLayers = 4;           // outer petals, middle petals, outer spiral, inner spiral
	constexpr double RoseLayerStart = 0.3;    // each layer starts this much after the one before
	constexpr double RoseLayerGrow = 1.2;     // how long one layer takes to open
	constexpr double RoseHoldEnd = 3.4;       // full bloom shown until here
	constexpr double RoseFadeEnd = 4.6;       // faded out (the backdrop behind the cards is shown by then)

	const TCHAR* RoseLayerName(int32 i)
	{
		static const TCHAR* Names[RoseLayers] = { TEXT("rose_l0"), TEXT("rose_l1"), TEXT("rose_l2"), TEXT("rose_l3") };
		return Names[i];
	}

	float RoseEaseOutBack(float A)
	{
		// overshoots a little, like petals springing open
		const float K = 1.5f;
		const float B = A - 1.f;
		return 1.f + (K + 1.f) * B * B * B + K * B * B;
	}
}

void SPTRose::Construct(const FArguments& InArgs)
{
	SizeFactor = InArgs._SizeFactor;
	BackdropAlpha = InArgs._BackdropAlpha;
	SetVisibility(EVisibility::HitTestInvisible);
	SetClipping(EWidgetClipping::ClipToBounds);
}

void SPTRose::Bloom(TFunction<void()> InOnSettle)
{
	OnSettle = MoveTemp(InOnSettle);
	Stage = EStage::Blooming;
	StartTime = FSlateApplication::Get().GetCurrentTime();
	if (!bTimerActive)
	{
		bTimerActive = true;
		RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateSP(this, &SPTRose::OnTimer));
	}
	Invalidate(EInvalidateWidgetReason::Paint);
}

void SPTRose::ShowAsBackdrop()
{
	Stage = EStage::Backdrop;
	Invalidate(EInvalidateWidgetReason::Paint);
}

EActiveTimerReturnType SPTRose::OnTimer(double InCurrentTime, float InDeltaTime)
{
	if (Stage != EStage::Blooming) { bTimerActive = false; return EActiveTimerReturnType::Stop; }
	const double T = FSlateApplication::Get().GetCurrentTime() - StartTime;
	if (T >= RoseHoldEnd && OnSettle)
	{
		TFunction<void()> Settle = MoveTemp(OnSettle);
		OnSettle = nullptr;
		Settle();
	}
	Invalidate(EInvalidateWidgetReason::Paint);
	if (T >= RoseFadeEnd)
	{
		Stage = EStage::Hidden;
		bTimerActive = false;
		return EActiveTimerReturnType::Stop;
	}
	return EActiveTimerReturnType::Continue;
}

int32 SPTRose::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	if (Stage == EStage::Hidden) return LayerId;
	const FVector2f Area = AllottedGeometry.GetLocalSize();
	const float RoseSize = FMath::Min(Area.X, Area.Y) * SizeFactor;
	const FVector2f Pos((Area.X - RoseSize) * 0.5f, (Area.Y - RoseSize) * 0.5f);
	const float Tint = InWidgetStyle.GetColorAndOpacityTint().A;

	if (Stage == EStage::Backdrop)
	{
		// static: the finished rose, faint, all layers in place
		for (int32 i = 0; i < RoseLayers; ++i)
		{
			FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1 + i,
				AllottedGeometry.ToPaintGeometry(FVector2f(RoseSize, RoseSize), FSlateLayoutTransform(Pos)),
				PTStyle::Icon(RoseLayerName(i)), ESlateDrawEffect::None, FLinearColor(1.f, 1.f, 1.f, BackdropAlpha * Tint));
		}
		return LayerId + RoseLayers;
	}

	const double T = FSlateApplication::Get().GetCurrentTime() - StartTime;
	// whole rose: a little "breath" at full bloom, then it fades out (the backdrop behind the cards takes over)
	float Whole = 1.f, Alpha = 1.f;
	const double OpenEnd = RoseLayerStart * (RoseLayers - 1) + RoseLayerGrow;
	if (T > OpenEnd && T < RoseHoldEnd) Whole = 1.f + 0.025f * FMath::Sin(float((T - OpenEnd) / (RoseHoldEnd - OpenEnd)) * PI);
	if (T >= RoseHoldEnd)
	{
		const float A = FMath::Clamp(float((T - RoseHoldEnd) / (RoseFadeEnd - RoseHoldEnd)), 0.f, 1.f);
		Alpha = 1.f - A * A * (3.f - 2.f * A);
	}

	for (int32 i = 0; i < RoseLayers; ++i)
	{
		const float A = FMath::Clamp(float((T - RoseLayerStart * i) / RoseLayerGrow), 0.f, 1.f);
		if (A <= 0.f) continue;
		const float Scale = FMath::Max(0.01f, (0.25f + 0.75f * RoseEaseOutBack(A)) * Whole);
		// outer petals turn one way, the spiral the other way while opening
		const float TurnDeg = (1.f - A) * (1.f - A) * (i < 2 ? -50.f : 70.f);
		const float LayerAlpha = FMath::Min(1.f, A * 2.5f) * Alpha * Tint;
		const float Rad = FMath::DegreesToRadians(TurnDeg);
		const float C = FMath::Cos(Rad) * Scale, S = FMath::Sin(Rad) * Scale;
		const FSlateRenderTransform Render(TMatrix2x2<float>(C, S, -S, C));
		const FGeometry Child = AllottedGeometry.MakeChild(FVector2f(RoseSize, RoseSize), FSlateLayoutTransform(Pos), Render, FVector2f(0.5f, 0.5f));
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1 + i, Child.ToPaintGeometry(),
			PTStyle::Icon(RoseLayerName(i)), ESlateDrawEffect::None, FLinearColor(1.f, 1.f, 1.f, LayerAlpha));
	}
	return LayerId + RoseLayers;
}
