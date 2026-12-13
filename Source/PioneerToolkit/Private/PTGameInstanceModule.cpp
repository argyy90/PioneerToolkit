#include "PTGameInstanceModule.h"

#include "PTNodeUpgradeUI.h"
#include "PTMapLayer.h"
#include "Patching/WidgetBlueprintHookManager.h"

namespace
{
	/** The game's look-at prompt ("Press E to start mining..."). */
	const TCHAR* const PromptWidgetClassPath = TEXT("/Game/FactoryGame/Interface/UI/InGame/Widget_PlayerInteraction.Widget_PlayerInteraction_C");
}

UPTGameInstanceModule::UPTGameInstanceModule()
{
	bRootModule = true;

	// node upgrade: "Press [Y] to upgrade this node" line under the game's look-at prompt
	UWidgetBlueprintHookData* HintLineHook = CreateDefaultSubobject<UWidgetBlueprintHookData>(TEXT("HintLineHook"));
	HintLineHook->DeveloperComment = TEXT("Pioneer Toolkit: node upgrade hint under the look-at prompt.");
	HintLineHook->WidgetClass = TSoftClassPtr<UUserWidget>(FSoftObjectPath(PromptWidgetClassPath));
	HintLineHook->NewWidgetClass = UPTNodeHintRow::StaticClass();
	HintLineHook->NewWidgetName = TEXT("PioneerToolkitNodeHint");
	HintLineHook->ParentWidgetType = EWidgetBlueprintHookParentType::Indirect_Child;
	HintLineHook->ParentWidgetName = TEXT("mInteractionTextContainer");
	HintLineHook->ParentSlotIndex = 1;
	WidgetBlueprintHooks.Add(HintLineHook);

	// Collectibles: a layer inside the game's map, right above the map image (pans and zooms with it).
	// Widget_Map: ...ZoomContainer > ScrollContainer > Overlay > [mMap, our layer, map icons]
	UWidgetBlueprintHookData* MapHook = CreateDefaultSubobject<UWidgetBlueprintHookData>(TEXT("MapLayerHook"));
	MapHook->DeveloperComment = TEXT("Pioneer Toolkit: collectibles on the map.");
	MapHook->WidgetClass = TSoftClassPtr<UUserWidget>(FSoftObjectPath(TEXT("/Game/FactoryGame/Interface/UI/Minimap/Widget_Map.Widget_Map_C")));
	MapHook->NewWidgetClass = UPTMapLayer::StaticClass();
	MapHook->NewWidgetName = TEXT("PioneerToolkitMapLayer");
	MapHook->ParentWidgetType = EWidgetBlueprintHookParentType::Indirect_Child;
	MapHook->ParentWidgetName = TEXT("mMap");
	MapHook->ParentSlotIndex = 1;
	MapHook->SlotConfiguration = CreateDefaultSubobject<UWidgetBlueprintHookSlot_Generic>(TEXT("MapLayerSlot"));
	WidgetBlueprintHooks.Add(MapHook);

}
