#include "PTMapLayer.h"
#include "PTPerf.h"

#include "Components/OverlaySlot.h"
#include "Rendering/DrawElements.h"

#include "PTLog.h"
#include "PTSubsystem.h"
#include "UI/PTStyle.h"

namespace
{
	// The stock map: world rectangle that map UV 0..1 covers (same numbers the Atlas / Cartograph mods use)
	constexpr double MapWestCm = -324698.832031;
	constexpr double MapNorthCm = -375000.0;
	constexpr double MapWidthCm = 750000.664062;
	constexpr double MapHeightCm = 750000.0;

	constexpr float DotPixels = 9.f;
}

UPTMapLayer::UPTMapLayer(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetVisibilityInternal(ESlateVisibility::HitTestInvisible);
}

void UPTMapLayer::NativeConstruct()
{
	Super::NativeConstruct();
	// cover the whole map image
	if (UOverlaySlot* OverlaySlot = Cast<UOverlaySlot>(Slot))
	{
		OverlaySlot->SetHorizontalAlignment(HAlign_Fill);
		OverlaySlot->SetVerticalAlignment(VAlign_Fill);
	}
	UE_LOG(LogPioneerToolkit, Display, TEXT("Map layer added (slot %s)"), Slot ? *Slot->GetClass()->GetName() : TEXT("none"));
}

int32 UPTMapLayer::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	PTPerf::FScope PerfScope(PTPerf::MapLayer);
	const int32 SuperLayer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	const APTSubsystem* S = APTSubsystem::Get(this);
	if (!S || !S->GetShowCollectibles()) return SuperLayer;

	const FVector2f Size(AllottedGeometry.GetLocalSize());
	if (Size.X < 1.f || Size.Y < 1.f) return SuperLayer;

	// screen pixels per local unit (the map's zoom), so the dots keep their size
	const FSlateRenderTransform& Transform = AllottedGeometry.GetAccumulatedRenderTransform();
	const float PixelsPerUnit = FMath::Max(FMath::Abs((Transform.TransformPoint(FVector2f(1.f, 0.f)) - Transform.TransformPoint(FVector2f::ZeroVector)).X), 0.0001f);
	const float Dot = DotPixels / PixelsPerUnit;
	const FSlateBrush* Brush = PTStyle::Icon(TEXT("dot"));
	const int32 Layer = SuperLayer + 1;

	for (const TPair<FString, FPTCollectible>& Pair : S->GetCollectibles())
	{
		const FPTCollectible& Entry = Pair.Value;
		if (!S->IsCollectibleShown(Entry.Type)) continue;
		const FVector2f Uv(float((Entry.Location.X - MapWestCm) / MapWidthCm), float((Entry.Location.Y - MapNorthCm) / MapHeightCm));
		const FVector2f Center = Uv * Size;
		FSlateDrawElement::MakeBox(OutDrawElements, Layer,
			AllottedGeometry.ToPaintGeometry(FVector2f(Dot, Dot), FSlateLayoutTransform(Center - FVector2f(Dot * 0.5f, Dot * 0.5f))),
			Brush, ESlateDrawEffect::None, APTSubsystem::GetCollectibleColor(Entry.Type) * InWidgetStyle.GetColorAndOpacityTint());
	}
	return Layer;
}
