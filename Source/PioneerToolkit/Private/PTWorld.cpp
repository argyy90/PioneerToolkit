// World: pause, time of day, game speed, weather, fog.
// Part of APTSubsystem (PTSubsystem.h); the actor itself, tick, menu, HUD and settings are in PTSubsystem.cpp.

#include "PTSubsystem.h"
#include "PTCompat.h"
#include "HAL/IConsoleManager.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "FGSkySphere.h"
#include "FGWeatherReaction.h"
#include "PTLog.h"
#include "EngineUtils.h"
#include "PTPerf.h"
#include "FGTimeSubsystem.h"

bool APTSubsystem::IsGamePausedPT() const
{
	return UGameplayStatics::IsGamePaused(this);
}

void APTSubsystem::SetGamePausedPT(bool bPause)
{
	UGameplayStatics::SetGamePaused(this, bPause);
}

void APTSubsystem::SetTimeOfDayPaused(bool bPause)
{
	if (ForwardGlobal(EPTGlobal::TimeOfDayPaused, bPause)) return;
	if (AFGTimeOfDaySubsystem* Time = AFGTimeOfDaySubsystem::Get(GetWorld()))
	{
		Time->SetTimeSpeedMultiplier(bPause ? 0.f : 1.f);
	}
	Settings.bTimeOfDayPaused = bPause;
	Settings.Save();
	PushServerState();
}

float APTSubsystem::GetTimeOfDayHours() const
{
	const AFGTimeOfDaySubsystem* Time = AFGTimeOfDaySubsystem::Get(GetWorld());
	return Time ? Time->GetTimeOfDayHours() : 12.f;
}

void APTSubsystem::SetTimeOfDayHours(float Hours)
{
	if (ForwardGlobal(EPTGlobal::TimeOfDayHours, Hours)) return;
	if (AFGTimeOfDaySubsystem* Time = AFGTimeOfDaySubsystem::Get(GetWorld()))
	{
		Time->SetDaySeconds(FMath::Clamp(Hours, 0.f, 23.99f) * 3600.f);
		Time->ForceReplicateTimeToClients();
	}
}

void APTSubsystem::SetNoFog(bool bEnable)
{
	Settings.bNoFog = bEnable;
	Settings.Save();
	ApplyFog();
}

void APTSubsystem::ApplyFog()
{
	PTPerf::FScope PerfScope(PTPerf::Fog);
	// same as the console command "r.Fog 0": the renderer skips all fog, whatever the weather does
	IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Fog"));
	if (!CVar)
	{
		UE_LOG(LogPioneerToolkit, Warning, TEXT("No fog: console variable r.Fog not found"));
		return;
	}
	// on: r.Fog 0, off: r.Fog 1
	CVar->Set(Settings.bNoFog ? 0 : 1, ECVF_SetByCode);
}

void APTSubsystem::SetGameSpeedActive(bool bActive)
{
	if (IsGameSpeedActive() != bActive) PlayToggleSound(bActive);
	if (ForwardGlobal(EPTGlobal::GameSpeedActive, bActive)) return;
	bGameSpeedActive = bActive;
	ApplyGameSpeed();
	PushServerState();
}

void APTSubsystem::SetGameSpeed(float Speed)
{
	if (ForwardGlobal(EPTGlobal::GameSpeed, Speed)) return;
	Settings.GameSpeed = FMath::Clamp(FMath::RoundToFloat(Speed * 2.f) / 2.f, 1.f, 10.f); // steps of 0.5
	Settings.Save();
	ApplyGameSpeed();
	PushServerState();
}

void APTSubsystem::ApplyGameSpeed()
{
	PTPerf::FScope PerfScope(PTPerf::GameSpeed);
	UWorld* World = GetWorld();
	if (!World || IsJoinedClient()) return; // the server's game speed comes to the clients by itself
	const float Wanted = bGameSpeedActive ? Settings.GameSpeed : 1.f;
	if (!FMath::IsNearlyEqual(UGameplayStatics::GetGlobalTimeDilation(World), Wanted)) UGameplayStatics::SetGlobalTimeDilation(World, Wanted);
}

namespace
{
	struct FPTWeather { const TCHAR* Name; const TCHAR* Icon; const TCHAR* Class; };
	const FPTWeather PTWeathers[] =
	{
		{ TEXT("Game default"), TEXT("w_default"),    nullptr },
		{ TEXT("Clear"),        TEXT("w_clear"),      TEXT("BP_Weather_Clear") },
		{ TEXT("Overcast"),     TEXT("w_overcast"),   TEXT("BP_Weather_Overcast") },
		{ TEXT("Light rain"),   TEXT("w_rain_light"), TEXT("BP_Weather_Rain_Light") },
		{ TEXT("Heavy rain"),   TEXT("w_rain_heavy"), TEXT("BP_Weather_Rain_Heavy") },
		{ TEXT("Thunderstorm"), TEXT("w_thunder"),    TEXT("BP_Weather_Thunderstorm") },
		{ TEXT("Windy"),        TEXT("w_windy"),      TEXT("BP_Weather_Windy_Strong") },
		{ TEXT("Rainbow"),      TEXT("w_rainbow"),    TEXT("BP_Weather_Rainbow") },
		{ TEXT("Aurora"),       TEXT("w_aurora"),     TEXT("BP_Weather_Clear_aurora") },
	};

	AFGSkySphere* PT_FindSky(UWorld* World)
	{
		if (!World) return nullptr;
		for (TActorIterator<AFGSkySphere> It(World); It; ++It) return *It;
		return nullptr;
	}
}

int32 APTSubsystem::GetWeatherCount() { return UE_ARRAY_COUNT(PTWeathers); }

FString APTSubsystem::GetWeatherName(int32 Index) { return PTWeathers[FMath::Clamp(Index, 0, GetWeatherCount() - 1)].Name; }

FString APTSubsystem::GetWeatherIcon(int32 Index) { return PTWeathers[FMath::Clamp(Index, 0, GetWeatherCount() - 1)].Icon; }

void APTSubsystem::SetForcedWeather(int32 Index)
{
	Index = FMath::Clamp(Index, 0, GetWeatherCount() - 1);
	if (ForwardGlobal(EPTGlobal::Weather, (float)Index)) return;
	const int32 Old = Settings.ForcedWeather;
	Settings.ForcedWeather = Index;
	Settings.Save();
	ApplyWeatherChange(Old);
	PushServerState();
}

void APTSubsystem::ApplyWeatherChange(int32 OldIndex)
{
	if (PTCompat::IsOff(EPTCompat::Weather)) return; // game update protection
	if (GetForcedWeather() == 0)
	{
		// back to the game's own weather: end the game's countdown, so its next tick picks new weather
		// (SetWeatherPreset only stores the preset, the forced weather would stay for up to 30 minutes)
		if (OldIndex > 0)
		{
			AFGSkySphere* Sky = PT_FindSky(GetWorld());
			if (Sky && Sky->HasAuthority()) Sky->mTimeUntilNextWeatherState = 0.f;
		}
		return;
	}
	ApplyWeather(true);
}

void APTSubsystem::ApplyWeather(bool bForce)
{
	PTPerf::FScope PerfScope(PTPerf::Weather);
	const int32 Index = GetForcedWeather();
	if (Index <= 0 || Index >= GetWeatherCount() || PTCompat::IsOff(EPTCompat::Weather)) return;

	if (WeatherClasses.Num() != GetWeatherCount())
	{
		WeatherClasses.SetNum(GetWeatherCount());
		for (int32 i = 1; i < GetWeatherCount(); ++i)
		{
			const FString Path = FString::Printf(TEXT("/Game/FactoryGame/World/Environment/Weather/%s.%s_C"), PTWeathers[i].Class, PTWeathers[i].Class);
			WeatherClasses[i] = StaticLoadClass(AFGWeatherReaction::StaticClass(), nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (!WeatherClasses[i]) UE_LOG(LogPioneerToolkit, Display, TEXT("Weather class not found: %s"), *Path);
		}
	}
	UClass* Wanted = WeatherClasses[Index];
	AFGSkySphere* Sky = PT_FindSky(GetWorld());
	if (!Wanted || !Sky) return;
	// the running weather object tells the truth (CurrentWeatherReactionClass is not updated by ForceSetWeather);
	// re-forcing the same weather restarts its fade-in, so only do it when the game switched to something else
	const UClass* Current = Sky->CurrentWeatherReaction ? Sky->CurrentWeatherReaction->GetClass() : Sky->CurrentWeatherReactionClass.Get();
	if (bForce ? Current != Wanted || !Sky->CurrentWeatherReaction : Current != Wanted)
	{
		// fast switch: the old weather fades out and the new one fades in within about a second
		// (TransitionTime is protected, set through reflection; only the forced switch is shortened)
		constexpr float FastTransition = 1.f;
		FFloatProperty* TransitionProp = FindFProperty<FFloatProperty>(AFGWeatherReaction::StaticClass(), TEXT("TransitionTime"));
		if (TransitionProp && Sky->CurrentWeatherReaction)
		{
			TransitionProp->SetPropertyValue_InContainer(Sky->CurrentWeatherReaction.Get(), FastTransition);
		}
		UObject* WantedDefaults = Wanted->GetDefaultObject();
		const float OriginalTransition = TransitionProp ? TransitionProp->GetPropertyValue_InContainer(WantedDefaults) : 0.f;
		if (TransitionProp) TransitionProp->SetPropertyValue_InContainer(WantedDefaults, FastTransition);

		Sky->ForceSetWeather(Wanted);

		if (TransitionProp) TransitionProp->SetPropertyValue_InContainer(WantedDefaults, OriginalTransition); // natural weather keeps its slow fade
	}
}

