#pragma once

#include "CoreMinimal.h"

/**
 * Menu language of the toolkit, independent of the game's language.
 * The translations (Localization/<code>.json, embedded into the DLL by tools/loc_embed.py) are put straight
 * into Unreal's text table for our LOCTEXT keys, so every LOCTEXT of the mod shows the chosen language.
 */
namespace PTLoc
{
	struct FLanguage
	{
		FString Code;       // "en", "de", ...
		FText NativeName;   // "Deutsch"
		FString FlagIcon;   // icon name in PTIconData ("flag_de")
	};

	/** Languages the toolkit offers (English first) */
	const TArray<FLanguage>& GetLanguages();
	/** "auto" = the game's language when we have it, else English */
	FString ResolveCode(const FString& Setting);
	/** The language the game itself runs in, as one of our codes (English when we do not have it) */
	FString GetGameLanguageCode();
	/** Puts the texts of this setting ("auto" or a code) into the text table; returns the language used */
	FString Apply(const FString& Setting);
	/** Language currently shown */
	const FString& GetActiveCode();
	const FLanguage* FindLanguage(const FString& Code);
}
