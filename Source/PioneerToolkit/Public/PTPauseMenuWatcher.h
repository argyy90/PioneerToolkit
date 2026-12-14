#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "PTPauseMenuWatcher.generated.h"

/**
 * Invisible widget that Pioneer Toolkit puts into the game's pause menu (BP_PauseWidget) with a
 * widget blueprint hook, like SML does with its "Mods" button. It is built when the pause menu
 * opens and taken down when it closes: that tells the toolkit when to put its on-screen widgets
 * behind the pause menu and back. Nothing runs in between.
 */
UCLASS()
class PIONEERTOOLKIT_API UPTPauseMenuWatcher : public UUserWidget
{
	GENERATED_BODY()
protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
};
