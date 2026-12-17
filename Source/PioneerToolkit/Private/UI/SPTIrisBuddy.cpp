#include "UI/SPTIrisBuddy.h"

#include "UI/PTStyle.h"
#include "UI/PTIrisAnimData.h"
#include "PTLog.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "ImageUtils.h"
#include "Rendering/DrawElements.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

using namespace PTStyle;

// ---------------------------------------------------------------- clips (sheets from PTIrisAnimData.h)

namespace
{
	constexpr int32 ClipCount = static_cast<int32>(EPTIrisClip::Count);
	static_assert(UE_ARRAY_COUNT(PTIrisAnimData::Clips) == ClipCount, "PTIrisAnimData.h does not match EPTIrisClip");

	struct FClipBrushes
	{
		bool bTried = false;
		TArray<FSlateBrush> Frames;
	};
	FClipBrushes GClipBrushes[ClipCount];

	/** sheet of a clip as texture + one brush per picture (UV region of the sheet); decoded on first use, kept for the session */
	const TArray<FSlateBrush>& ClipBrushes(EPTIrisClip Clip)
	{
		const int32 Index = static_cast<int32>(Clip);
		FClipBrushes& Out = GClipBrushes[Index];
		if (Out.bTried) return Out.Frames;
		Out.bTried = true;
		const PTIrisAnimData::FClip& C = PTIrisAnimData::Clips[Index];
		const double Start = FPlatformTime::Seconds();
		TArray<uint8> Buffer(C.Png, C.PngSize);
		UTexture2D* Texture = FImageUtils::ImportBufferAsTexture2D(Buffer);
		if (!Texture)
		{
			UE_LOG(LogPioneerToolkit, Warning, TEXT("Iris: animation sheet %d could not be decoded"), Index);
			return Out.Frames;
		}
		Texture->AddToRoot(); // keep it alive for the whole session
		Out.Frames.SetNum(C.Frames);
		for (int32 i = 0; i < C.Frames; ++i)
		{
			const float X = float((i % C.Cols) * (C.FrameW + 2));
			const float Y = float((i / C.Cols) * (C.FrameH + 2));
			FSlateBrush& B = Out.Frames[i];
			B.DrawAs = ESlateBrushDrawType::Image;
			B.SetResourceObject(Texture);
			B.ImageSize = FVector2D(C.FrameW, C.FrameH);
			B.SetUVRegion(FBox2f(FVector2f(X / C.SheetW, Y / C.SheetH), FVector2f((X + C.FrameW) / C.SheetW, (Y + C.FrameH) / C.SheetH)));
		}
		UE_LOG(LogPioneerToolkit, Display, TEXT("Iris: animation sheet %d ready (%dx%d, %.1f ms)"), Index, C.SheetW, C.SheetH,
			(FPlatformTime::Seconds() - Start) * 1000.0);
		return Out.Frames;
	}
}

int32 PTIrisAnim::NumFrames(EPTIrisClip Clip)
{
	const int32 Index = static_cast<int32>(Clip);
	return Index >= 0 && Index < ClipCount ? PTIrisAnimData::Clips[Index].Frames : 1;
}

void PTIrisAnim::Paint(EPTIrisClip Clip, int32 Frame, const FGeometry& Geometry, FSlateWindowElementList& OutDrawElements, int32 LayerId,
	const FVector2f& Feet, float Height, const FLinearColor& Tint)
{
	const int32 Index = static_cast<int32>(Clip);
	if (Index < 0 || Index >= ClipCount || Height <= 0.f) return;
	const PTIrisAnimData::FClip& C = PTIrisAnimData::Clips[Index];
	const TArray<FSlateBrush>& Brushes = ClipBrushes(Clip);
	if (Brushes.Num() == 0)
	{
		// sheet could not be decoded: her still picture instead
		const FVector2f Size(Height * FigureAspect, Height);
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId, Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(Feet - FVector2f(Size.X * 0.5f, Size.Y))),
			Icon(TEXT("iris")), ESlateDrawEffect::None, Tint);
		return;
	}
	// GIF pixels -> Slate units: her feet line (FeetY) is her height (the helmet touches the top of the GIF)
	const float K = Height / FMath::Max(1.f, C.FeetY);
	const FVector2f TopLeft = Feet + FVector2f(C.OffX - C.FeetX, C.OffY - C.FeetY) * K;
	const FVector2f Size = FVector2f(C.FrameW, C.FrameH) * (K / C.Scale);
	FSlateDrawElement::MakeBox(OutDrawElements, LayerId, Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(TopLeft)),
		&Brushes[FMath::Clamp(Frame, 0, Brushes.Num() - 1)], ESlateDrawEffect::None, Tint);
}

// ---------------------------------------------------------------- Iris in the game

namespace
{
	constexpr float BuddyHeight = 200.f;    // her height on screen (Slate units)
	constexpr float BuddyStandX = 150.f;    // feet x where she stands (from the left edge)
	constexpr float BuddyBottom = 6.f;      // feet above the bottom edge
	constexpr float BuddyFadeIn = 0.35f;
	constexpr float BuddyFadeOut = 0.45f;
	constexpr float BuddyWalkSpeed = 85.f;  // Slate units per second, matches her steps
}

void SPTIrisBuddy::Construct(const FArguments& InArgs)
{
	Accent = InArgs._Accent;
	static const FSlateRoundedBoxBrush BubbleBrush(FLinearColor(0.012f, 0.014f, 0.02f, 0.93f), 9.f, FLinearColor(1.f, 1.f, 1.f, 0.16f), 1.f);
	SetVisibility(EVisibility::Collapsed);
	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom)
		[
			SAssignNew(Bubble, SBorder)
			.BorderImage(&BubbleBrush)
			.Padding(FMargin(11.f, 7.f, 11.f, 8.f))
			.Visibility(EVisibility::HitTestInvisible)
			.RenderTransform_Lambda([this]()
			{
				// right of her head, the bubble's bottom at her shoulders
				return TOptional<FSlateRenderTransform>(FSlateRenderTransform(FVector2f(CurX + BuddyHeight * 0.26f, -(BuddyBottom + BuddyHeight * 0.66f))));
			})
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 2.f)
				[
					SNew(STextBlock).Font(Font(FontSize::Small, true))
					.ColorAndOpacity_Lambda([this]() { return FSlateColor(Accent.Get(DefaultAccent)); })
					.Text(NSLOCTEXT("PioneerToolkit", "IrisName", "Iris"))
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SAssignNew(BubbleText, STextBlock).Font(Font(FontSize::Body)).ColorAndOpacity(FSlateColor(TextNormal)).WrapTextAt(250.f)
				]
			]
		]
	];
}

float SPTIrisBuddy::Now() const
{
	return StartTime < 0.0 ? 0.f : float(FSlateApplication::Get().GetCurrentTime() - StartTime);
}

void SPTIrisBuddy::Start(TArray<FSeg>&& InSegs, const FText& InBubble, float InBubbleFrom, float InBubbleTo, float InStartX)
{
	Segs = MoveTemp(InSegs);
	EndTime = 0.f;
	bWaitForInput = false;
	for (const FSeg& S : Segs)
	{
		if (S.Time < 0.f) bWaitForInput = true;
		else EndTime += S.Time;
	}
	if (bWaitForInput) EndTime = TNumericLimits<float>::Max();
	StartX = CurX = InStartX;
	BubbleFrom = InBubbleFrom;
	BubbleTo = InBubble.IsEmpty() ? -1.f : InBubbleTo;
	if (BubbleText.IsValid()) BubbleText->SetText(InBubble);
	if (Bubble.IsValid()) Bubble->SetRenderOpacity(0.f);
	bInterruptible = false;
	bWalkOff = false;
	StartTime = FSlateApplication::Get().GetCurrentTime();
	SetVisibility(EVisibility::HitTestInvisible);
	if (!bTimerActive)
	{
		bTimerActive = true;
		RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateSP(this, &SPTIrisBuddy::OnTimer));
	}
}

void SPTIrisBuddy::PlayTalk(const FText& InBubble)
{
	// longer texts stay longer (about 15 characters per second, at least 6 s)
	const float Time = FMath::Clamp(2.5f + InBubble.ToString().Len() / 15.f, 6.f, 14.f);
	Start({ { EPTIrisClip::Talk, 0, 29, Time } }, InBubble, 0.4f, Time - 0.4f, BuddyStandX);
}

void SPTIrisBuddy::PlayJoy(const FText& InBubble)
{
	// jumps for joy once, then keeps talking a moment so the bubble can be read
	Start({ { EPTIrisClip::Joy, 0, 29, 3.f }, { EPTIrisClip::Talk, 0, 29, 2.5f } }, InBubble, 0.3f, 5.1f, BuddyStandX);
}

void SPTIrisBuddy::PlayStroll(bool bHappy, bool bTrip)
{
	const EPTIrisClip Walk = bHappy ? EPTIrisClip::WalkHappy : EPTIrisClip::Walk;
	const float From = -BuddyHeight * 0.5f;
	const float Distance = LastWidth + BuddyHeight;
	TArray<FSeg> Walks;
	if (bTrip)
	{
		// trips somewhere in the left half of the screen, stays down a moment, then she is gone
		const float WalkTime = Distance * FMath::FRandRange(0.25f, 0.45f) / BuddyWalkSpeed;
		Walks = { { Walk, 0, 29, WalkTime, BuddyWalkSpeed }, { EPTIrisClip::Trip, 0, 29, 3.f }, { EPTIrisClip::Trip, 29, 29, 1.6f } };
	}
	else Walks = { { Walk, 0, 29, 120.f, BuddyWalkSpeed } }; // ends when she is off the screen (any width)
	Start(MoveTemp(Walks), FText::GetEmpty(), 0.f, 0.f, From);
	bInterruptible = !bTrip;
	bWalkOff = !bTrip;
}

void SPTIrisBuddy::PlaySit(const FText& InBubble, bool bUntilInput)
{
	// sits down (first 3 s of the clip), then stays sitting (last second of the clip, looped)
	Start({ { EPTIrisClip::Sit, 0, 29, 3.f }, { EPTIrisClip::Sit, 20, 29, bUntilInput ? -1.f : 6.f } }, InBubble, 2.2f, bUntilInput ? 1.0e9f : 8.6f, BuddyStandX);
	bInterruptible = bUntilInput;
}

void SPTIrisBuddy::PlayTrip(const FText& InBubble)
{
	Start({ { EPTIrisClip::Trip, 0, 29, 3.f }, { EPTIrisClip::Trip, 29, 29, 2.4f } }, InBubble, 2.3f, 5.f, BuddyStandX);
}

void SPTIrisBuddy::PlayWave(const FText& InBubble)
{
	Start({ { EPTIrisClip::Wave, 0, 29, 3.f } }, InBubble, 0.3f, 2.6f, BuddyStandX);
}

void SPTIrisBuddy::Stop()
{
	if (StartTime < 0.0) return;
	const float T = Now();
	EndTime = FMath::Min(EndTime, T + BuddyFadeOut);
	BubbleTo = FMath::Min(BubbleTo, T);
	bWaitForInput = false;
}

void SPTIrisBuddy::Sample(float T, EPTIrisClip& OutClip, int32& OutFrame, float& OutX) const
{
	OutX = StartX;
	OutClip = Segs.Num() ? Segs[0].Clip : EPTIrisClip::Talk;
	OutFrame = 0;
	float At = 0.f;
	for (int32 i = 0; i < Segs.Num(); ++i)
	{
		const FSeg& S = Segs[i];
		const bool bLast = i == Segs.Num() - 1;
		const float Len = S.Time < 0.f ? TNumericLimits<float>::Max() : S.Time;
		const float Local = T - At;
		if (Local < Len || bLast)
		{
			const float L = FMath::Clamp(Local, 0.f, Len);
			const int32 Count = FMath::Max(1, S.Last - S.First + 1);
			OutClip = S.Clip;
			OutFrame = S.First + FMath::FloorToInt(L * PTIrisAnim::Fps) % Count;
			OutX += S.Speed * L;
			return;
		}
		OutX += S.Speed * Len;
		At += Len;
	}
}

float SPTIrisBuddy::Opacity(float T) const
{
	return FMath::Clamp(T / BuddyFadeIn, 0.f, 1.f) * FMath::Clamp((EndTime - T) / BuddyFadeOut, 0.f, 1.f);
}

EActiveTimerReturnType SPTIrisBuddy::OnTimer(double InCurrentTime, float InDeltaTime)
{
	const float T = Now();
	if (bWaitForInput && FSlateApplication::Get().GetLastUserInteractionTime() > StartTime + 1.0)
	{
		Stop(); // the player is back: she gets up and goes (fades out)
	}
	if (bWalkOff && CurX > LastWidth + BuddyHeight * 0.5f) EndTime = T; // walked off the screen on the right
	if (StartTime < 0.0 || T >= EndTime)
	{
		StartTime = -1.0;
		Segs.Reset();
		SetVisibility(EVisibility::Collapsed);
		bTimerActive = false;
		return EActiveTimerReturnType::Stop;
	}
	EPTIrisClip Clip;
	int32 Frame;
	Sample(T, Clip, Frame, CurX);
	if (Bubble.IsValid())
	{
		const float B = BubbleTo < 0.f ? 0.f : FMath::Clamp((T - BubbleFrom) / 0.25f, 0.f, 1.f) * FMath::Clamp((BubbleTo - T) / 0.3f, 0.f, 1.f);
		Bubble->SetRenderOpacity(B * Opacity(T));
		Bubble->SetVisibility(B > 0.f ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
	}
	Invalidate(EInvalidateWidgetReason::Paint);
	return EActiveTimerReturnType::Continue;
}

int32 SPTIrisBuddy::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FVector2f Area = AllottedGeometry.GetLocalSize();
	LastWidth = Area.X; // walks cross the whole screen
	if (StartTime < 0.0) return LayerId;
	const float T = Now();
	EPTIrisClip Clip;
	int32 Frame;
	float X;
	Sample(T, Clip, Frame, X);
	const float Alpha = Opacity(T) * InWidgetStyle.GetColorAndOpacityTint().A;
	if (Alpha > 0.f)
	{
		const float Rise = (1.f - FMath::Clamp(T / BuddyFadeIn, 0.f, 1.f)) * 10.f; // comes up a little while fading in
		PTIrisAnim::Paint(Clip, Frame, AllottedGeometry, OutDrawElements, LayerId, FVector2f(X, Area.Y - BuddyBottom + Rise), BuddyHeight,
			FLinearColor(1.f, 1.f, 1.f, Alpha));
	}
	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 1, InWidgetStyle, bParentEnabled);
}
