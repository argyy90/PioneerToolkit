#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Containers/Ticker.h"
#include "PTLockerWatcher.generated.h"

class SPTLockerSection;
class UUserWidget;

/**
 * Lives while the game's locker window ("Customize Pioneer", BPW_CharCustomizer) is open: adds the "Player model"
 * and "Wings" sections above the helmets and shows the chosen model and wings on the locker's preview pioneer.
 * Started and ended by our hook on the game's interact windows (FPTGameAccess::InstallLockerWindowHook). Code: PTLocker.cpp.
 */
UCLASS(Transient)
class PIONEERTOOLKIT_API UPTLockerWatcher : public UObject
{
	GENERATED_BODY()
public:
	void Open(UUserWidget* InCustomizer);
	void Close();
	UUserWidget* GetCustomizer() const { return Customizer.Get(); }

	/** the game's "Revert Changes" button: model and wings go back to what they were when the window opened */
	UFUNCTION()
	void OnRevertClicked();

private:
	/** every frame while the window is open: puts the sections in once, keeps the preview on the chosen model and wings */
	bool TickOpen(float Delta);
	/** both sections go above the game's helmet section (same panel); false = not possible (logged) */
	bool InjectSections(UUserWidget* Window);
	/** "Revert Changes" also takes the model and wings back (OnRevertClicked) */
	void BindRevert(UUserWidget* Window);
	AActor* FindLocker(UUserWidget* Window) const;

	TWeakObjectPtr<UUserWidget> Customizer;
	FTSTicker::FDelegateHandle TickHandle;
	TSharedPtr<SPTLockerSection> ModelSection;
	/** the wings section right below it */
	TSharedPtr<SPTLockerSection> WingSection;
	TWeakObjectPtr<AActor> Locker;
	/** irisPlayerModel when the window opened (Revert Changes) */
	int32 ModelAtOpen = -1;
	int32 ShownModel = -2;
	/** irisWings when the window opened (Revert Changes) */
	int32 WingsAtOpen = 0;
	int32 ShownWings = -1;
	/** the locker is looked up again a few times when the window did not know it yet */
	int32 LockerSearches = 0;
	bool bSetUp = false;
};
