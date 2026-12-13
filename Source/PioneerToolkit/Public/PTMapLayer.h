#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "PTMapLayer.generated.h"

/**
 * Layer inside the game's map (Widget_Map), right above the map image: it zooms and pans with the map.
 * Paints the collectibles as colored dots of a fixed screen size.
 */
UCLASS(NotBlueprintable)
class PIONEERTOOLKIT_API UPTMapLayer : public UUserWidget
{
	GENERATED_BODY()
public:
	UPTMapLayer(const FObjectInitializer& ObjectInitializer);

protected:
	virtual void NativeConstruct() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
};
