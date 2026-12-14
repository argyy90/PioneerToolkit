#include "PTLocalization.h"

#include "PTLog.h"
#include "PTLocData.h"
#include "Internationalization/Internationalization.h"
#include "Internationalization/Culture.h"
#include "Internationalization/TextLocalizationManager.h"
#include "Internationalization/TextLocalizationResource.h"

namespace PTLoc
{
	static FString GActiveCode = TEXT("en");

	const TArray<FLanguage>& GetLanguages()
	{
		static TArray<FLanguage> Languages;
		if (Languages.Num() == 0)
		{
			for (const PTLocData::FLanguageData& Data : PTLocData::Languages)
			{
				Languages.Add({ Data.Code, FText::FromString(Data.NativeName), FString::Printf(TEXT("flag_%s"), Data.Code) });
			}
		}
		return Languages;
	}

	const FLanguage* FindLanguage(const FString& Code)
	{
		return GetLanguages().FindByPredicate([&Code](const FLanguage& L) { return L.Code == Code; });
	}

	FString GetGameLanguageCode()
	{
		const FCultureRef Culture = FInternationalization::Get().GetCurrentLanguage();
		const FString Name = Culture->GetName();                          // "de-DE", "zh-Hans", "pt-BR"
		const FString Two = Culture->GetTwoLetterISOLanguageName();       // "de", "zh", "pt"
		// try the full name first ("zh-Hans", "pt-BR"), then the two letters
		for (const FLanguage& L : GetLanguages())
		{
			if (Name.StartsWith(L.Code)) return L.Code;
		}
		for (const FLanguage& L : GetLanguages())
		{
			if (L.Code.StartsWith(Two)) return L.Code;
		}
		return TEXT("en");
	}

	FString ResolveCode(const FString& Setting)
	{
		if (Setting.IsEmpty() || Setting == TEXT("auto")) return GetGameLanguageCode();
		return FindLanguage(Setting) ? Setting : FString(TEXT("en"));
	}

	FString Apply(const FString& Setting)
	{
		const FString Code = ResolveCode(Setting);
		int32 LangIndex = INDEX_NONE;
		for (int32 i = 0; i < (int32)UE_ARRAY_COUNT(PTLocData::Languages); ++i)
		{
			if (Code == PTLocData::Languages[i].Code) LangIndex = i;
		}
		const TCHAR* const* Texts = LangIndex != INDEX_NONE ? PTLocData::Languages[LangIndex].Texts : nullptr;

		// every key gets an entry: the translation, or the English text (so switching back to English works too)
		FTextLocalizationResource Resource;
		int32 Translated = 0;
		for (int32 i = 0; i < PTLocData::NumTexts; ++i)
		{
			const PTLocData::FSourceText& Src = PTLocData::Source[i];
			const TCHAR* Text = Texts && Texts[i] ? Texts[i] : Src.Text;
			if (Texts && Texts[i]) ++Translated;
			Resource.AddEntry(FTextKey(Src.Namespace), FTextKey(Src.Key), FString(Src.Text), FString(Text), 0);
		}
		FTextLocalizationManager::Get().UpdateFromLocalizationResource(Resource);
		GActiveCode = Code;
		UE_LOG(LogPioneerToolkit, Display, TEXT("Language: %s (setting %s, game %s), %d of %d texts translated"),
			*Code, *Setting, *FInternationalization::Get().GetCurrentLanguage()->GetName(), Code == TEXT("en") ? PTLocData::NumTexts : Translated, PTLocData::NumTexts);
		return Code;
	}

	const FString& GetActiveCode()
	{
		return GActiveCode;
	}
}
