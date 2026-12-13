#pragma once

#include "CoreMinimal.h"
#include "Module/GameInstanceModule.h"
#include "PTGameInstanceModule.generated.h"

/** Native root game instance module: widget hooks and remote call objects (taken over from Node Upgrade). */
UCLASS()
class PIONEERTOOLKIT_API UPTGameInstanceModule : public UGameInstanceModule
{
	GENERATED_BODY()
public:
	UPTGameInstanceModule();
};
