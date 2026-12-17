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
	constexpr float BuddyBubbleWidth = 275.f; // room for her speech bubble right of her (placing frame)
	constexpr float BuddyClapScale = 1.3f;  // the grown-up clap is taller
	constexpr float BuddyFadeIn = 0.35f;
	constexpr float BuddyFadeOut = 0.45f;
	constexpr float BuddyWalkSpeed = 110.f; // Slate units per second (a little faster than her steps, the walk is long)
	constexpr float BuddyDoorRight = 230.f; // door scene: her feet this far from the right edge when she is out
	constexpr float BuddyDefaultTop = 307.f; // default place: top left, she and her bubble (also the fright jump) below the game's messages there (power out, ...)
	constexpr float BuddyFloor = 6.f;       // walks: her feet this far above the bottom of the screen
}

void SPTIrisBuddy::Construct(const FArguments& InArgs)
{
	Accent = InArgs._Accent;
	Spot = InArgs._Spot;
	OnMoved = InArgs._OnMoved;
	static const FSlateRoundedBoxBrush FrameBrush(FLinearColor::Transparent, 6.f, FLinearColor::White, 2.f); // outline only, tinted
	static const FSlateRoundedBoxBrush BubbleBrush(FLinearColor(0.012f, 0.014f, 0.02f, 0.93f), 9.f, FLinearColor(1.f, 1.f, 1.f, 0.16f), 1.f);
	SetVisibility(EVisibility::Collapsed);
	ChildSlot
	[
		SNew(SOverlay)
		// placing: the room she needs (her and her speech bubble), drag it with the mouse
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom)
		[
			SAssignNew(Frame, SBorder)
			.Visibility_Lambda([this]() { return bPlacing ? EVisibility::Visible : EVisibility::Collapsed; })
			.BorderImage(&FrameBrush)
			.BorderBackgroundColor_Lambda([this]() { return FSlateColor(Accent.Get(DefaultAccent)); })
			.Cursor(EMouseCursor::CardinalCross)
			.Padding(2.f)
			.OnMouseButtonDown(FPointerEventHandler::CreateSP(this, &SPTIrisBuddy::OnFrameDown))
			.OnMouseMove(FPointerEventHandler::CreateSP(this, &SPTIrisBuddy::OnFrameMove))
			.OnMouseButtonUp(FPointerEventHandler::CreateSP(this, &SPTIrisBuddy::OnFrameUp))
			.RenderTransform_Lambda([this]()
			{
				return TOptional<FSlateRenderTransform>(FSlateRenderTransform(FVector2f(StandX() - BuddyHeight * 0.36f, -Lift())));
			})
			[
				SNew(SBorder).BorderImage(White()).Padding(FMargin(8.f, 6.f)).HAlign(HAlign_Right).VAlign(VAlign_Top)
				.BorderBackgroundColor_Lambda([this]() { FLinearColor C = Accent.Get(DefaultAccent); C.A = bDragging ? 0.16f : 0.08f; return FSlateColor(C); })
				[
					SNew(SBox).WidthOverride(BuddyHeight * 0.62f + BuddyBubbleWidth - 20.f).HeightOverride(BuddyHeight - 4.f)
					.HAlign(HAlign_Right).VAlign(VAlign_Top)
					[
						SNew(STextBlock).Font(Font(FontSize::Small, true)).WrapTextAt(BuddyBubbleWidth - 10.f)
						.ColorAndOpacity_Lambda([this]() { return FSlateColor(Accent.Get(DefaultAccent)); })
						.Text(NSLOCTEXT("PioneerToolkit", "IrisPlaceHint", "Drag to place Iris. Her speech bubble needs the room on the right."))
					]
				]
			]
		]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom)
		[
			SAssignNew(Bubble, SBorder)
			.BorderImage(&BubbleBrush)
			.Padding(FMargin(11.f, 7.f, 11.f, 8.f))
			.Visibility(EVisibility::HitTestInvisible)
			.RenderTransform_Lambda([this]()
			{
				// right of her head, the bubble's bottom at her shoulders
				return TOptional<FSlateRenderTransform>(FSlateRenderTransform(FVector2f(CurX + BuddyHeight * 0.26f, -(Lift() + BuddyHeight * 0.66f))));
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
	bOnFloor = false;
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
	UpdateVisibility();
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
	Start({ { EPTIrisClip::Talk, 0, 29, Time } }, InBubble, 0.4f, Time - 0.4f, StandX());
}

void SPTIrisBuddy::PlayJoy(const FText& InBubble)
{
	// jumps for joy once, then keeps talking a moment so the bubble can be read
	Start({ { EPTIrisClip::Joy, 0, 29, 3.f }, { EPTIrisClip::Talk, 0, 29, 2.5f } }, InBubble, 0.3f, 5.1f, StandX());
}

void SPTIrisBuddy::PlayStroll(bool bHappy, bool bTrip, bool bFromDoor)
{
	// the GIFs show her walking to the left (from the viewer's right): she comes in on the right and leaves on the left
	const EPTIrisClip Walk = bHappy ? EPTIrisClip::WalkHappy : EPTIrisClip::Walk;
	const float From = bFromDoor ? LastWidth - BuddyDoorRight : LastWidth + BuddyHeight * 0.5f;
	TArray<FSeg> Walks;
	if (bFromDoor)
	{
		// the door opens, she steps out and waves, then the door fades while she starts walking
		Walks = { { EPTIrisClip::Door, 0, 29, 3.f }, { EPTIrisClip::Door, 29, 29, 0.5f },
			{ Walk, 0, 0, 0.45f, 0.f, 0.45f } };
	}
	const float Distance = From + BuddyHeight * 0.5f;
	if (bTrip)
	{
		// trips somewhere on the way, stays down a moment, then she is gone
		const float WalkTime = Distance * FMath::FRandRange(0.3f, 0.55f) / BuddyWalkSpeed;
		Walks.Append({ { Walk, 0, 29, WalkTime, -BuddyWalkSpeed }, { EPTIrisClip::Trip, 0, 29, 3.f }, { EPTIrisClip::Trip, 29, 29, 1.6f } });
	}
	else Walks.Add({ Walk, 0, 29, 120.f, -BuddyWalkSpeed }); // ends when she is off the screen (any width)
	Start(MoveTemp(Walks), FText::GetEmpty(), 0.f, 0.f, From);
	bInterruptible = !bTrip && !bFromDoor;
	bWalkOff = !bTrip;
	bOnFloor = true;
}

void SPTIrisBuddy::PlayCelebrate(const FText& InBubble)
{
	// claps twice through the clip among balloons and confetti, a little taller than usual
	Start({ { EPTIrisClip::Clap, 0, 29, 6.f, 0.f, 0.f, BuddyClapScale }, { EPTIrisClip::Clap, 29, 29, 1.2f, 0.f, 0.f, BuddyClapScale } },
		InBubble, 0.8f, 6.8f, StandX());
}

float SPTIrisBuddy::StandX() const
{
	return float(Spot.X) * LastWidth;
}

float SPTIrisBuddy::Lift() const
{
	// feet above the bottom of the screen: walks along the bottom; Spot.Y < 0 is the default place (top left)
	if (bOnFloor && StartTime >= 0.0) return BuddyFloor;
	if (Spot.Y < 0.0) return FMath::Max(0.f, LastHeight - BuddyDefaultTop - BuddyHeight);
	return float(Spot.Y);
}

void SPTIrisBuddy::UpdateVisibility()
{
	// placing: only the frame takes the mouse; a scene: nothing does; away and not placing: not painted at all
	SetVisibility(bPlacing ? EVisibility::SelfHitTestInvisible : StartTime >= 0.0 ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
}

void SPTIrisBuddy::SetPlacing(bool bOn)
{
	if (bPlacing == bOn) return;
	bPlacing = bOn;
	if (!bOn && bDragging)
	{
		bDragging = false;
		if (OnMoved) OnMoved(Spot);
	}
	UpdateVisibility();
}

FReply SPTIrisBuddy::OnFrameDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (Event.GetEffectingButton() != EKeys::LeftMouseButton || !Frame.IsValid()) return FReply::Unhandled();
	bDragging = true;
	DragStartMouse = GetCachedGeometry().AbsoluteToLocal(Event.GetScreenSpacePosition());
	DragStartSpot = FVector2D(Spot.X, Lift()); // the default place (Y < 0) becomes a real one
	return FReply::Handled().CaptureMouse(Frame.ToSharedRef());
}

FReply SPTIrisBuddy::OnFrameMove(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (!bDragging) return FReply::Unhandled();
	const FVector2D Delta = GetCachedGeometry().AbsoluteToLocal(Event.GetScreenSpacePosition()) - DragStartMouse;
	const float W = FMath::Max(1.f, LastWidth);
	const float MinX = BuddyHeight * 0.36f / W;
	const float MaxX = 1.f - (BuddyHeight * 0.26f + BuddyBubbleWidth) / W;
	Spot.X = FMath::Clamp(DragStartSpot.X + Delta.X / W, (double)MinX, (double)FMath::Max(MinX, MaxX));
	Spot.Y = FMath::Clamp(DragStartSpot.Y - Delta.Y, 0.0, (double)FMath::Max(0.f, LastHeight - BuddyHeight - 12.f));
	return FReply::Handled();
}

FReply SPTIrisBuddy::OnFrameUp(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (!bDragging) return FReply::Unhandled();
	bDragging = false;
	if (OnMoved) OnMoved(Spot);
	return FReply::Handled().ReleaseMouseCapture();
}

void SPTIrisBuddy::PlayStartle(const FText& InBubble)
{
	Start({ { EPTIrisClip::Startle, 0, 29, 3.f }, { EPTIrisClip::Startle, 29, 29, 1.8f } }, InBubble, 1.4f, 4.5f, StandX());
}

void SPTIrisBuddy::PlaySit(const FText& InBubble, bool bUntilInput)
{
	// sits down (first 3 s of the clip), then stays sitting (last second of the clip, looped)
	Start({ { EPTIrisClip::Sit, 0, 29, 3.f }, { EPTIrisClip::Sit, 20, 29, bUntilInput ? -1.f : 6.f } }, InBubble, 2.2f, bUntilInput ? 1.0e9f : 8.6f, StandX());
	bInterruptible = bUntilInput;
}

void SPTIrisBuddy::PlayTrip(const FText& InBubble)
{
	Start({ { EPTIrisClip::Trip, 0, 29, 3.f }, { EPTIrisClip::Trip, 29, 29, 2.4f } }, InBubble, 2.3f, 5.f, StandX());
}

void SPTIrisBuddy::PlayWave(const FText& InBubble)
{
	Start({ { EPTIrisClip::Wave, 0, 29, 3.f } }, InBubble, 0.3f, 2.6f, StandX());
}

void SPTIrisBuddy::Stop()
{
	if (StartTime < 0.0) return;
	const float T = Now();
	EndTime = FMath::Min(EndTime, T + BuddyFadeOut);
	BubbleTo = FMath::Min(BubbleTo, T);
	bWaitForInput = false;
}

SPTIrisBuddy::FPose SPTIrisBuddy::Sample(float T) const
{
	FPose Out;
	Out.X = StartX;
	if (Segs.Num()) Out.Clip = Segs[0].Clip;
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
			if (i > 0 && S.BlendIn > 0.f && L < S.BlendIn)
			{
				const FSeg& P = Segs[i - 1];
				Out.PrevClip = P.Clip;
				Out.PrevFrame = P.Last;
				Out.PrevX = Out.X;
				Out.PrevScale = P.Scale;
				Out.PrevAlpha = 1.f - L / S.BlendIn;
			}
			Out.Clip = S.Clip;
			Out.Scale = S.Scale;
			Out.Frame = S.First + FMath::FloorToInt(L * PTIrisAnim::Fps) % Count;
			Out.X += S.Speed * L;
			return Out;
		}
		Out.X += S.Speed * Len;
		At += Len;
	}
	return Out;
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
	if (bWalkOff && CurX < -BuddyHeight * 0.5f) EndTime = T; // walked off the screen on the left
	if (StartTime < 0.0 || T >= EndTime)
	{
		StartTime = -1.0;
		Segs.Reset();
		UpdateVisibility();
		bTimerActive = false;
		return EActiveTimerReturnType::Stop;
	}
	CurX = Sample(T).X;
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
	LastHeight = Area.Y;
	if (StartTime < 0.0)
	{
		if (!bPlacing) return LayerId;
		// placing while she is away: her (first talk picture) inside the frame
		PTIrisAnim::Paint(EPTIrisClip::Talk, 0, AllottedGeometry, OutDrawElements, LayerId, FVector2f(StandX(), Area.Y - Lift()), BuddyHeight,
			FLinearColor(1.f, 1.f, 1.f, 0.9f * InWidgetStyle.GetColorAndOpacityTint().A));
		return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 2, InWidgetStyle, bParentEnabled);
	}
	const float T = Now();
	const FPose Pose = Sample(T);
	const float Alpha = Opacity(T) * InWidgetStyle.GetColorAndOpacityTint().A;
	if (Alpha > 0.f)
	{
		const float Rise = (1.f - FMath::Clamp(T / BuddyFadeIn, 0.f, 1.f)) * 10.f; // comes up a little while fading in
		const float FeetY = Area.Y - Lift() + Rise;
		if (Pose.PrevAlpha > 0.f)
		{
			// the part before fades out where it ended (the door stays a moment while she starts walking)
			PTIrisAnim::Paint(Pose.PrevClip, Pose.PrevFrame, AllottedGeometry, OutDrawElements, LayerId, FVector2f(Pose.PrevX, FeetY), BuddyHeight * Pose.PrevScale,
				FLinearColor(1.f, 1.f, 1.f, Alpha * Pose.PrevAlpha));
		}
		PTIrisAnim::Paint(Pose.Clip, Pose.Frame, AllottedGeometry, OutDrawElements, LayerId + 1, FVector2f(Pose.X, FeetY), BuddyHeight * Pose.Scale,
			FLinearColor(1.f, 1.f, 1.f, Alpha * (Pose.PrevAlpha > 0.f ? 1.f - Pose.PrevAlpha * 0.5f : 1.f)));
	}
	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 2, InWidgetStyle, bParentEnabled);
}
