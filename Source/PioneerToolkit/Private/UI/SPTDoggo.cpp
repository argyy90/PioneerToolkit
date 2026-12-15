#include "UI/SPTDoggo.h"

#include "PTLog.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "UObject/UObjectGlobals.h"
#include "UObject/SoftObjectPath.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"

namespace
{
	// the game's Lizard Doggo icon (creature descriptor), loaded at runtime
	const TCHAR* DoggoIconPath = TEXT("/Game/FactoryGame/Character/Creature/CreatureDescriptors/UI/IconDesc_LizardDoggo_256.IconDesc_LizardDoggo_256");
	// which way the doggo looks in the icon: true = to the left. If it walks backwards in the menu, flip this.
	constexpr bool bDoggoIconLooksLeft = true;

	// timeline in seconds
	constexpr double DoggoWalkIn = 2.4;   // walk in from the left edge to the middle
	constexpr double DoggoLook = 2.2;     // stand still, small hop, look at the player
	constexpr double DoggoTurn = 0.25;    // turn around
	constexpr double DoggoWalkOut = 2.0;  // walk back out to the left
	constexpr double DoggoTotal = DoggoWalkIn + DoggoLook + DoggoTurn + DoggoWalkOut;
}

void SPTDoggo::Construct(const FArguments& InArgs)
{
	SetVisibility(EVisibility::HitTestInvisible);
	SetClipping(EWidgetClipping::ClipToBounds); // comes in from behind the window edge
}

void SPTDoggo::Play()
{
	if (bPlaying) return;
	if (!Texture.IsValid())
	{
		// load the game's icon in the background (the world streams all the time, a blocking load could hitch or crash),
		// the walk starts as soon as it is there
		if (bLoading) return;
		bLoading = true;
		UE_LOG(LogPioneerToolkit, Display, TEXT("Easter egg: loading %s"), DoggoIconPath);
		UAssetManager::GetStreamableManager().RequestAsyncLoad(FSoftObjectPath(DoggoIconPath),
			FStreamableDelegate::CreateSP(this, &SPTDoggo::OnIconLoaded));
		return;
	}
	bPlaying = true;
	UE_LOG(LogPioneerToolkit, Display, TEXT("Easter egg: Lizard Doggo walks (area %.0f x %.0f)"), GetCachedGeometry().GetLocalSize().X, GetCachedGeometry().GetLocalSize().Y);
	StartTime = FSlateApplication::Get().GetCurrentTime();
	RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateSP(this, &SPTDoggo::OnAnimTick));
	Invalidate(EInvalidateWidgetReason::Paint);
}

void SPTDoggo::OnIconLoaded()
{
	bLoading = false;
	UTexture2D* Tex = Cast<UTexture2D>(FSoftObjectPath(DoggoIconPath).ResolveObject());
	if (!Tex)
	{
		UE_LOG(LogPioneerToolkit, Warning, TEXT("Easter egg: Lizard Doggo icon not found: %s"), DoggoIconPath);
		return;
	}
	Texture.Reset(Tex);
	Brush.SetResourceObject(Tex);
	Brush.ImageSize = FVector2D(DoggoSize, DoggoSize);
	Brush.DrawAs = ESlateBrushDrawType::Image;
	Play();
}

EActiveTimerReturnType SPTDoggo::OnAnimTick(double InCurrentTime, float InDeltaTime)
{
	if (FSlateApplication::Get().GetCurrentTime() - StartTime >= DoggoTotal) bPlaying = false;
	Invalidate(EInvalidateWidgetReason::Paint); // last call clears the final frame
	return bPlaying ? EActiveTimerReturnType::Continue : EActiveTimerReturnType::Stop;
}

int32 SPTDoggo::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	if (!bPlaying || !Texture.IsValid()) return LayerId;
	const double T = FSlateApplication::Get().GetCurrentTime() - StartTime;
	if (T < 0.0 || T >= DoggoTotal) return LayerId;

	const FVector2f Area = AllottedGeometry.GetLocalSize();
	const float Size = DoggoSize;
	const float OffLeft = -Size - 4.f;              // fully outside the left edge
	const float Middle = (Area.X - Size) * 0.5f;    // where it stops

	float X = OffLeft, Hop = 0.f, Scale = 1.f, Tilt = 0.f;
	float Facing = 1.f; // +1 = walks/looks right, -1 = left
	bool bWalking = false;
	double Walk = 0.0;  // time used for the step bob

	if (T < DoggoWalkIn)
	{
		const float A = float(T / DoggoWalkIn);
		const float Ease = 1.f - (1.f - A) * (1.f - A); // slows down before it stops
		X = FMath::Lerp(OffLeft, Middle, Ease);
		bWalking = true;
		Walk = T;
	}
	else if (T < DoggoWalkIn + DoggoLook)
	{
		const float A = float((T - DoggoWalkIn) / DoggoLook);
		X = Middle;
		// small hop right after stopping, then it leans toward the player (a bit bigger) and back
		if (A < 0.15f) Hop = FMath::Sin(A / 0.15f * PI) * 10.f;
		Scale = 1.f + 0.12f * FMath::Sin(FMath::Clamp((A - 0.15f) / 0.85f, 0.f, 1.f) * PI);
		Tilt = 6.f * FMath::Sin(FMath::Clamp((A - 0.3f) / 0.5f, 0.f, 1.f) * 2.f * PI) * 0.5f; // curious head tilt
	}
	else if (T < DoggoWalkIn + DoggoLook + DoggoTurn)
	{
		const float A = float((T - DoggoWalkIn - DoggoLook) / DoggoTurn);
		X = Middle;
		Facing = FMath::Cos(A * PI); // 1 -> -1: squeezes through the middle like turning around
		if (FMath::Abs(Facing) < 0.08f) Facing = Facing < 0.f ? -0.08f : 0.08f;
	}
	else
	{
		const double W = T - DoggoWalkIn - DoggoLook - DoggoTurn;
		const float A = float(W / DoggoWalkOut);
		X = FMath::Lerp(Middle, OffLeft, A * A); // speeds up as it leaves
		Facing = -1.f;
		bWalking = true;
		Walk = W;
	}

	if (bWalking)
	{
		const float Step = float(Walk * 2.0 * PI * 2.6); // 2.6 steps per second
		Hop = FMath::Abs(FMath::Sin(Step)) * 5.f;
		Tilt = FMath::Sin(Step) * 4.f;
	}

	// the icon looks to one side: mirror it so it looks where it walks
	const float FlipX = (bDoggoIconLooksLeft ? -Facing : Facing) * Scale;
	const float Rad = FMath::DegreesToRadians(Tilt);
	const float C = FMath::Cos(Rad), S = FMath::Sin(Rad);
	const FSlateRenderTransform Render(TMatrix2x2<float>(FlipX * C, FlipX * S, -Scale * S, Scale * C));

	const float Y = Area.Y - Size - Hop;
	const FGeometry Child = AllottedGeometry.MakeChild(FVector2f(Size, Size), FSlateLayoutTransform(FVector2f(X, Y)),
		Render, FVector2f(0.5f, 1.f)); // pivot: feet
	FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1, Child.ToPaintGeometry(), &Brush,
		ESlateDrawEffect::None, InWidgetStyle.GetColorAndOpacityTint());
	return LayerId + 1;
}
