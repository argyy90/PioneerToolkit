// Field of view slider (Player card): drives the game's own option "Field of view" (Options > Video).
// Read from and written to the game's settings every time, like the creature options (PTCreatures.cpp): the game applies it
// itself (as if changed in its own menu), it stays after restarts and nothing new goes into PioneerToolkit.json.
// Only the local camera: works the same in single player, as host and as a joined client.

#include "PTSubsystem.h"
#include "PTLog.h"

#include "Containers/Ticker.h"
#include "FGGameUserSettings.h"
#include "Settings/FGUserSetting.h"
#include "Settings/FGUserSettingApplyType.h"

namespace
{
	/** id of the game's option (from its setting asset US_FieldofView) */
	const TCHAR* const FovId = TEXT("FG.FOV");
	constexpr float FallbackMin = 70.f;
	constexpr float FallbackMax = 120.f;

	/** saving the game's settings writes a file: wait until the slider rests for half a second */
	FTSTicker::FDelegateHandle GFovSaveTicker;

	/** the game's slider for FG.FOV, if it can be found (stored range and shown range can differ) */
	const UFGUserSetting_Slider* FindFovSlider(const UFGGameUserSettings* UserSettings)
	{
		const UFGUserSettingApplyType* Apply = UserSettings ? UserSettings->FindUserSetting(FovId) : nullptr;
		const UFGUserSetting* Setting = Apply ? Apply->GetUserSetting() : nullptr;
		return Setting ? Cast<UFGUserSetting_Slider>(Setting->ValueSelector) : nullptr;
	}

	/** stored value -> degrees as the game's menu shows them */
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

void APTSubsystem::GetFovRange(float& OutMin, float& OutMax) const
{
	const UFGUserSetting_Slider* Slider = FindFovSlider(UFGGameUserSettings::GetFGGameUserSettings());
	OutMin = Slider ? FMath::Min(Slider->MinDisplayValue, Slider->MaxDisplayValue) : FallbackMin;
	OutMax = Slider ? FMath::Max(Slider->MinDisplayValue, Slider->MaxDisplayValue) : FallbackMax;
	if (OutMax - OutMin < 1.f) { OutMin = FallbackMin; OutMax = FallbackMax; }
}

float APTSubsystem::GetFov() const
{
	const UFGGameUserSettings* UserSettings = UFGGameUserSettings::GetFGGameUserSettings();
	if (!UserSettings) return 90.f;
	const float Stored = VariantToFloat(UserSettings->GetOptionValue(FovId, FVariant()), 90.f);
	return ToDisplay(FindFovSlider(UserSettings), Stored);
}

void APTSubsystem::SetFov(float Degrees)
{
	UFGGameUserSettings* UserSettings = UFGGameUserSettings::GetFGGameUserSettings();
	if (!UserSettings) return;
	float Min, Max;
	GetFovRange(Min, Max);
	Degrees = FMath::Clamp(FMath::RoundToFloat(Degrees), Min, Max);
	if (FMath::IsNearlyEqual(GetFov(), Degrees, 0.5f)) return;

	// keep the type the game stores (whole degrees as int, otherwise float)
	const FVariant Current = UserSettings->GetOptionValue(FovId, FVariant());
	const float Stored = ToStored(FindFovSlider(UserSettings), Degrees);
	if (Current.GetType() == EVariantTypes::Int32) UserSettings->SetOptionValue(FovId, FVariant(FMath::RoundToInt(Stored)));
	else UserSettings->SetOptionValue(FovId, FVariant(Stored));
	// like the options menu: set and apply (the player controller updates the camera right away) ...
	UserSettings->ApplyChanges();

	// ... and save the game's settings once the slider rests
	if (GFovSaveTicker.IsValid()) FTSTicker::GetCoreTicker().RemoveTicker(GFovSaveTicker);
	GFovSaveTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float)
	{
		GFovSaveTicker.Reset();
		if (UFGGameUserSettings* Settings = UFGGameUserSettings::GetFGGameUserSettings())
		{
			Settings->SaveSettings();
			UE_LOG(LogPioneerToolkit, Display, TEXT("Field of view (game option) saved: %.0f"), VariantToFloat(Settings->GetOptionValue(FovId, FVariant()), 0.f));
		}
		return false;
	}), 0.5f);
}
