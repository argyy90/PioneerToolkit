// Admin activity log (2.0.1), see PTActivity.h: the UObject that listens to the game's dynamic delegates.
#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Templates/SubclassOf.h"
#include "PTActivityListener.generated.h"

class AActor;
class AFGCharacterPlayer;
class UFGSchematic;

/** Listens to the game's dynamic delegates (they need a UObject with UFUNCTIONs): construction and purchases */
UCLASS()
class UPTActivityListener : public UObject
{
	GENERATED_BODY()
public:
	UFUNCTION()
	void OnActorsConstructed(AFGCharacterPlayer* Player, TArray<AActor*> ConstructedActors);
	UFUNCTION()
	void OnSchematicPurchased(TSubclassOf<UFGSchematic> Schematic, AFGCharacterPlayer* PurchaseInstigator);
};
