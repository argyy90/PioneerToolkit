#pragma once

#include "CoreMinimal.h"
#include "Module/GameWorldModule.h"
#include "PTGameWorldModule.generated.h"

/** Native root game world module: registers the toolkit subsystem. */
UCLASS()
class PIONEERTOOLKIT_API UPTGameWorldModule : public UGameWorldModule
{
	GENERATED_BODY()
public:
	UPTGameWorldModule();
};
