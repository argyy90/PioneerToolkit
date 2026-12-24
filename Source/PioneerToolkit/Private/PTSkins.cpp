#include "PTSkins.h"

// This version does not know the Pioneer Toolkit Lib yet: no skins, so the page never shows (only its preview in the dev
// tools). The lib is connected here.
TArray<FPTSkin> PTSkins::GetInstalled() { return {}; }
FString PTSkins::GetChosen(const APTSubsystem*) { return FString(); }
void PTSkins::Choose(APTSubsystem*, const FString&) {}
