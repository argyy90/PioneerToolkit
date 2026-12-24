// Skins of other mods (player models that come through the Pioneer Toolkit Lib), for the Skins page of the menu
// (UI/SPTMenu_Skins.cpp). The toolkit's own Iris models are not in here, they stay on the Iris page.
#pragma once

#include "CoreMinimal.h"

class APTSubsystem;
class UTexture2D;

struct FPTSkin
{
	/** fixed name such as "iris.neon", saved as the choice */
	FString Id;
	FText Name;
	FText Description;
	/** asked every frame while the page is open (a picture can come later); may be empty or return null */
	TFunction<UTexture2D*()> Picture;
};

namespace PTSkins
{
	/** the installed skins, in the order of the page. Empty = the menu has no Skins page */
	TArray<FPTSkin> GetInstalled();
	/** Id of the chosen model, empty = the normal pioneer. Can also be one of the Iris models */
	FString GetChosen(const APTSubsystem* Sub);
	/** empty = back to the normal pioneer */
	void Choose(APTSubsystem* Sub, const FString& Id);
}
