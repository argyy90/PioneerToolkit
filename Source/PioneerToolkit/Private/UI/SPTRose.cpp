#include "UI/SPTRose.h"

#include "UI/PTStyle.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"

namespace
{
	constexpr int32 RoseLayers = 4;           // glow, whole bloom, middle of the bloom, inner spiral (each on top of the one before)
	constexpr double RoseLayerStart = 0.3;    // each layer starts this much after the one before
	constexpr double RoseLayerGrow = 1.2;     // how long one layer takes to open
	constexpr double RoseHoldEnd = 3.4;       // full bloom shown until here
	constexpr double RoseFadeEnd = 4.6;       // faded out (the backdrop behind the cards is shown by then)

	const TCHAR* RoseLayerName(int32 i)
	{
		static const TCHAR* Names[RoseLayers] = { TEXT("rose_l0"), TEXT("rose_l1"), TEXT("rose_l2"), TEXT("rose_l3") };
		return Names[i];
	}

	// layers turn around the spiral of the rose, not the middle of the picture
	const FVector2f RosePivot(0.49f, 0.391f);
	const float RoseTurnDeg[RoseLayers] = { 0.f, -18.f, 28.f, 45.f };

	// picture size for an area: as high as SizeFactor allows, but the bloom (a bit over half the picture wide) stays inside narrow areas
	float RosePictureSize(const FVector2f& Area, float SizeFactor)
	{
		return FMath::Min(Area.Y * SizeFactor, Area.X * 1.4f);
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
	const float RoseSize = RosePictureSize(Area, SizeFactor);
	const FVector2f Pos((Area.X - RoseSize) * 0.5f, (Area.Y - RoseSize) * 0.5f);
	const float Tint = InWidgetStyle.GetColorAndOpacityTint().A;

	if (Stage == EStage::Backdrop)
	{
		// static: the finished rose, faint (glow + whole bloom; the upper layers only repeat parts of it)
		for (int32 i = 0; i < 2; ++i)
		{
			FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1 + i,
				AllottedGeometry.ToPaintGeometry(FVector2f(RoseSize, RoseSize), FSlateLayoutTransform(Pos)),
				PTStyle::Icon(RoseLayerName(i)), ESlateDrawEffect::None, FLinearColor(1.f, 1.f, 1.f, BackdropAlpha * Tint));
		}
		return LayerId + 2;
	}

	// bloom exactly on top of the backdrop rose (same size, place and clipping)
	FVector2f BloomPos = Pos;
	float BloomSize = RoseSize;
	bool bClip = false;
	if (TSharedPtr<SPTRose> Back = MatchBackdrop.Pin())
	{
		const FGeometry& BackGeo = Back->GetPaintSpaceGeometry();
		const float Ratio = AllottedGeometry.Scale > 0.f ? BackGeo.Scale / AllottedGeometry.Scale : 1.f;
		const FVector2f BackSize = BackGeo.GetLocalSize() * Ratio;
		const FVector2D BackPos = AllottedGeometry.AbsoluteToLocal(BackGeo.GetAbsolutePosition());
		if (BackSize.X > 1.f && BackSize.Y > 1.f)
		{
			BloomSize = RosePictureSize(BackSize, Back->SizeFactor);
			BloomPos = FVector2f(float(BackPos.X) + (BackSize.X - BloomSize) * 0.5f, float(BackPos.Y) + (BackSize.Y - BloomSize) * 0.5f);
			OutDrawElements.PushClip(FSlateClippingZone(BackGeo));
			bClip = true;
		}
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
		// the bloom turns one way, the spiral the other way while opening
		const float TurnDeg = (1.f - A) * (1.f - A) * RoseTurnDeg[i];
		const float LayerAlpha = FMath::Min(1.f, A * 2.5f) * Alpha * Tint;
		const float Rad = FMath::DegreesToRadians(TurnDeg);
		const float C = FMath::Cos(Rad) * Scale, S = FMath::Sin(Rad) * Scale;
		const FSlateRenderTransform Render(TMatrix2x2<float>(C, S, -S, C));
		const FGeometry Child = AllottedGeometry.MakeChild(FVector2f(BloomSize, BloomSize), FSlateLayoutTransform(BloomPos), Render, i == 0 ? FVector2f(0.5f, 0.5f) : RosePivot);
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1 + i, Child.ToPaintGeometry(),
			PTStyle::Icon(RoseLayerName(i)), ESlateDrawEffect::None, FLinearColor(1.f, 1.f, 1.f, LayerAlpha));
	}
	if (bClip) OutDrawElements.PopClip();
	return LayerId + RoseLayers;
}
