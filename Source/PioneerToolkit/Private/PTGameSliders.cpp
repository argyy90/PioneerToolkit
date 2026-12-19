// Sliders for the game's own options (Player card): field of view and first person equipment scale (Options > Video).
// Read from and written to the game's settings every time, like the creature options (PTCreatures.cpp): the game applies them
// itself (as if changed in its own menu), they stay after restarts and nothing new goes into PioneerToolkit.json.
// Only the local camera: works the same in single player, as host and as a joined client.

#include "PTSubsystem.h"
#include "PTLog.h"

#include "Containers/Ticker.h"
#include "FGGameUserSettings.h"
#include "Settings/FGUserSetting.h"
#include "Settings/FGUserSettingApplyType.h"

namespace
{
	/** saving the game's settings writes a file: wait until the slider rests for half a second */
	FTSTicker::FDelegateHandle GSaveTicker;

	/** the game's slider for an option, if it can be found (stored range and shown range can differ) */
	const UFGUserSetting_Slider* FindSlider(const UFGGameUserSettings* UserSettings, const FString& Id)
	{
		const UFGUserSettingApplyType* Apply = UserSettings ? UserSettings->FindUserSetting(Id) : nullptr;
		const UFGUserSetting* Setting = Apply ? Apply->GetUserSetting() : nullptr;
		return Setting ? Cast<UFGUserSetting_Slider>(Setting->ValueSelector) : nullptr;
	}

	/** stored value -> value as the game's menu shows it */
	float ToDisplay(const UFGUserSetting_Slider* Slider, float Stored)
	{
		if (!Slider || FMath::IsNearlyEqual(Slider->MaxValue, Slider->MinValue)) return Stored;
		const float Alpha = (Stored - Slider->MinValue) / (Slider->MaxValue - Slider->MinValue);
		return FMath::Lerp(Slider->MinDisplayValue, Slider->MaxDisplayValue, Alpha);
	}

	float ToStored(const UFGUserSetting_Slider* Slider, float Display)
	{
		if (!Slider || FMath::IsNearlyEqual(Slider->MaxDisplayValue, Slider->MinDisplayValue)) return Display;
		const float Alpha = (Display - Slider->MinDisplayValue) / (Slider->MaxDisplayValue - Slider->MinDisplayValue);
		return FMath::Lerp(Slider->MinValue, Slider->MaxValue, Alpha);
	}

	float VariantToFloat(const FVariant& Value, float Fallback)
	{
		switch (Value.GetType())
		{
		case EVariantTypes::Int32: return static_cast<float>(Value.GetValue<int32>());
		case EVariantTypes::Float: return Value.GetValue<float>();
		case EVariantTypes::Double: return static_cast<float>(Value.GetValue<double>());
		default: return Fallback;
		}
	}
}

bool APTSubsystem::GetGameSliderRange(const FString& Id, float& OutMin, float& OutMax, int32& OutDigits) const
{
	const UFGUserSetting_Slider* Slider = FindSlider(UFGGameUserSettings::GetFGGameUserSettings(), Id);
	if (!Slider) return false;
	OutMin = FMath::Min(Slider->MinDisplayValue, Slider->MaxDisplayValue);
	OutMax = FMath::Max(Slider->MinDisplayValue, Slider->MaxDisplayValue);
	OutDigits = FMath::Clamp(Slider->MaxFractionalDigits, 0, 3);
	return OutMax > OutMin;
}

float APTSubsystem::GetGameSlider(const FString& Id, float Fallback) const
{
	const UFGGameUserSettings* UserSettings = UFGGameUserSettings::GetFGGameUserSettings();
	if (!UserSettings) return Fallback;
	const FVariant Value = UserSettings->GetOptionValue(Id, FVariant());
	if (Value.IsEmpty()) return Fallback;
	return ToDisplay(FindSlider(UserSettings, Id), VariantToFloat(Value, Fallback));
}

void APTSubsystem::SetGameSlider(const FString& Id, float Value)
{
	UFGGameUserSettings* UserSettings = UFGGameUserSettings::GetFGGameUserSettings();
	if (!UserSettings) return;
	// the game's slider unknown (FOV in the toolkit's fallback range): whole numbers, no clamp
	float Min = 0.f, Max = 0.f;
	int32 Digits = 0;
	const bool bRange = GetGameSliderRange(Id, Min, Max, Digits);
	const float Step = FMath::Pow(10.f, -static_cast<float>(Digits));
	Value = FMath::RoundToFloat(Value / Step) * Step;
	if (bRange) Value = FMath::Clamp(Value, Min, Max);
	if (FMath::IsNearlyEqual(GetGameSlider(Id, Value + 1.f), Value, Step * 0.5f)) return;

	// keep the type the game stores (int or float)
	const FVariant Current = UserSettings->GetOptionValue(Id, FVariant());
	const float Stored = ToStored(FindSlider(UserSettings, Id), Value);
	if (Current.GetType() == EVariantTypes::Int32) UserSettings->SetOptionValue(Id, FVariant(FMath::RoundToInt(Stored)));
	else UserSettings->SetOptionValue(Id, FVariant(Stored));
	// like the options menu: set and apply (the game updates the camera right away) ...
	UserSettings->ApplyChanges();

	// ... and save the game's settings once the slider rests
	if (GSaveTicker.IsValid()) FTSTicker::GetCoreTicker().RemoveTicker(GSaveTicker);
	GSaveTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float)
	{
		GSaveTicker.Reset();
		if (UFGGameUserSettings* Settings = UFGGameUserSettings::GetFGGameUserSettings())
		{
			Settings->SaveSettings();
			UE_LOG(LogPioneerToolkit, Display, TEXT("Game options saved (toolkit sliders)"));
		}
		return false;
	}), 0.5f);
}
