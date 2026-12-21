#include "UI/SPTEnemyHealth.h"
#include "PTCompat.h"

#include "Components/CapsuleComponent.h"
#include "Creature/FGCreature.h"
#include "Creature/Enemy/FGCrabHatcher.h"
#include "EngineUtils.h"
#include "FGHealthComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Rendering/DrawElements.h"
#include "Framework/Application/SlateApplication.h"
#include "Fonts/FontMeasure.h"
#include "Rendering/SlateRenderer.h"

#include "PTSubsystem.h"
#include "PTPerf.h"
#include "UI/PTStyle.h"

using namespace PTStyle;

namespace
{
	constexpr float RangeCm = 12000.f;    // 120 m
	constexpr float BarWidth = 76.f;
	constexpr float BarHeight = 7.f;
}

void SPTEnemyHealth::Construct(const FArguments& InArgs)
{
	Subsystem = InArgs._Subsystem;
	SetVisibility(EVisibility::HitTestInvisible);
}

void SPTEnemyHealth::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	PTPerf::FScope PerfScope(PTPerf::EnemyTick);
	SLeafWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	APTSubsystem* S = Subsystem.Get();
	if (!S || (!S->GetShowEnemyHealth() && !S->GetShowFriendlyHealth()))
	{
		Creatures.Reset();
		return;
	}
	RefreshTimer -= InDeltaTime;
	if (RefreshTimer > 0.f) return;
	RefreshTimer = 0.3f;

	Creatures.Reset();
	APlayerController* PC = S->GetLocalPlayerController();
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	UWorld* World = S->GetWorld();
	if (!Pawn || !World) return;
	const FVector Center = Pawn->GetActorLocation();
	for (TActorIterator<AFGCreature> It(World); It; ++It)
	{
		AFGCreature* Creature = *It;
		if (!IsValid(Creature) || FVector::DistSquared(Creature->GetActorLocation(), Center) > RangeCm * RangeCm) continue;
		const UFGHealthComponent* Health = Creature->GetHealthComponent();
		if (!Health || Health->IsDead()) continue;
		// passive creatures never attack: their own toggle; single kinds can be hidden in the filter
		const FPTCreatureType& Type = S->GetCreatureType(Creature->GetClass());
		if (Creature->IsPassiveCreature() ? !S->GetShowFriendlyHealth() : !S->GetShowEnemyHealth()) continue;
		if (!S->IsCreatureTypeShown(Type.ClassName)) continue;
		FEntry& Entry = Creatures.AddDefaulted_GetRef();
		Entry.Creature = Creature;
		Entry.Name = Type.Name.ToString();
		Entry.bPassive = Creature->IsPassiveCreature();
	}
	// crab hatchers: always hostile; full health = the value of the class (the start value)
	if (S->GetShowEnemyHealth() && PTCompat::IsOn(EPTCompat::Creatures)) // game update protection: hatcher health is a game field
	{
		for (TActorIterator<AFGCrabHatcher> It(World); It; ++It)
		{
			AFGCrabHatcher* Hatcher = *It;
			if (!IsValid(Hatcher) || Hatcher->mCurrentHealth <= 0.f || FVector::DistSquared(Hatcher->GetActorLocation(), Center) > RangeCm * RangeCm) continue;
			const FPTCreatureType& Type = S->GetCreatureType(Hatcher->GetClass());
			if (!S->IsCreatureTypeShown(Type.ClassName)) continue;
			const AFGCrabHatcher* Default = Hatcher->GetClass()->GetDefaultObject<AFGCrabHatcher>();
			float& Seen = HatcherMaxSeen.FindOrAdd(Hatcher);
			Seen = FMath::Max3(Seen, Hatcher->mCurrentHealth, Default ? Default->mCurrentHealth : 0.f);
			FVector Origin, Extent;
			Hatcher->GetActorBounds(true, Origin, Extent);
			FEntry& Entry = Creatures.AddDefaulted_GetRef();
			Entry.Hatcher = Hatcher;
			Entry.HatcherMax = Seen;
			Entry.BarHeightCm = Origin.Z + Extent.Z - Hatcher->GetActorLocation().Z + 40.f;
			Entry.Name = Type.Name.ToString();
		}
		for (auto It = HatcherMaxSeen.CreateIterator(); It; ++It) if (!It->Key.IsValid()) It.RemoveCurrent();
	}
}

int32 SPTEnemyHealth::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	PTPerf::FScope PerfScope(PTPerf::EnemyPaint);
	const APTSubsystem* S = Subsystem.Get();
	if (!S || Creatures.Num() == 0) return LayerId;
	APlayerController* PC = S->GetLocalPlayerController();
	if (!PC) return LayerId;
	const float Scale = FMath::Max(AllottedGeometry.Scale, 0.01f);
	const FSlateBrush* Brush = White();

	const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	const FSlateFontInfo NameFont = FontOutlined(9, true);
	for (const FEntry& Entry : Creatures)
	{
		const AFGCreature* Creature = Entry.Creature.Get();
		const AFGCrabHatcher* Hatcher = Entry.Hatcher.Get();
		const int32 Kind = Entry.bPassive ? 1 : 0;
		const bool bNames = S->GetSettings().bCreatureNames[Kind];
		const bool bNumbers = S->GetSettings().bCreatureNumbers[Kind];
		float Current = 0.f, Max = 0.f;
		FVector Top;
		if (Hatcher)
		{
			Current = Hatcher->mCurrentHealth;
			Max = FMath::Max(Entry.HatcherMax, Current);
			Top = Hatcher->GetActorLocation() + FVector(0.f, 0.f, Entry.BarHeightCm);
		}
		else
		{
			const UFGHealthComponent* Health = Creature ? Creature->GetHealthComponent() : nullptr;
			if (!Health || Health->IsDead()) continue;
			Current = Health->GetCurrentHealth();
			Max = Health->GetMaxHealth();
			// a bit above the head
			const UCapsuleComponent* Capsule = Creature->GetCapsuleComponent();
			const float HalfHeight = Capsule ? Capsule->GetScaledCapsuleHalfHeight() : 100.f;
			Top = Creature->GetActorLocation() + FVector(0.f, 0.f, HalfHeight + 40.f);
		}
		if (Max <= 0.f || Current <= 0.f) continue;
		const float Fraction = FMath::Clamp(Current / Max, 0.f, 1.f);
		FVector2D Screen;
		if (!UGameplayStatics::ProjectWorldToScreen(PC, Top, Screen, false)) continue;
		const FVector2f Pos = FVector2f(Screen / Scale) - FVector2f(BarWidth * 0.5f, BarHeight);

		// outline, background, fill (green -> yellow -> red)
		// passive creatures: pink bar; enemies: green -> yellow -> red
		const FLinearColor Fill = Entry.bPassive ? FLinearColor(1.f, 0.35f, 0.75f) : Fraction > 0.5f
			? FLinearColor::LerpUsingHSV(FLinearColor(1.f, 0.85f, 0.1f), FLinearColor(0.2f, 0.85f, 0.25f), (Fraction - 0.5f) * 2.f)
			: FLinearColor::LerpUsingHSV(FLinearColor(0.9f, 0.15f, 0.1f), FLinearColor(1.f, 0.85f, 0.1f), Fraction * 2.f);
		const FLinearColor Frame(0.f, 0.f, 0.f, 0.85f);
		if (bNames && !Entry.Name.IsEmpty())
		{
			const FVector2f TextSize(Measure->Measure(Entry.Name, NameFont));
			FSlateDrawElement::MakeText(OutDrawElements, LayerId + 2,
				AllottedGeometry.ToPaintGeometry(TextSize, FSlateLayoutTransform(Pos + FVector2f((BarWidth - TextSize.X) * 0.5f, -TextSize.Y - 2.f))),
				Entry.Name, NameFont, ESlateDrawEffect::None, Entry.bPassive ? FLinearColor(1.f, 0.7f, 0.9f) : FLinearColor(1.f, 0.85f, 0.8f));
		}
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(FVector2f(BarWidth + 2.f, BarHeight + 2.f), FSlateLayoutTransform(Pos - FVector2f(1.f, 1.f))),
			Brush, ESlateDrawEffect::None, Frame);
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1, AllottedGeometry.ToPaintGeometry(FVector2f(BarWidth, BarHeight), FSlateLayoutTransform(Pos)),
			Brush, ESlateDrawEffect::None, FLinearColor(0.15f, 0.15f, 0.15f, 0.9f));
		if (Fraction > 0.f)
		{
			FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 2, AllottedGeometry.ToPaintGeometry(FVector2f(BarWidth * Fraction, BarHeight), FSlateLayoutTransform(Pos)),
				Brush, ESlateDrawEffect::None, Fill);
		}
		if (!bNumbers) continue;
		// numbers under the bar
		const FString Text = FString::Printf(TEXT("%d / %d"), FMath::CeilToInt(Current), FMath::RoundToInt(Max));
		FSlateDrawElement::MakeText(OutDrawElements, LayerId + 2, AllottedGeometry.ToPaintGeometry(FVector2f(BarWidth, 14.f), FSlateLayoutTransform(Pos + FVector2f(0.f, BarHeight + 2.f))),
			Text, FontOutlined(8, true), ESlateDrawEffect::None, FLinearColor::White);
	}
	return LayerId + 3;
}
