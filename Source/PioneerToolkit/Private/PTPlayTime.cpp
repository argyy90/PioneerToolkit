// Time bar: play time popup (session / save / Steam play time, save stats) and the stopwatch.
// Part of APTSubsystem (PTSubsystem.h); the actor itself, tick, menu, HUD and settings are in PTSubsystem.cpp.

#include "PTSubsystem.h"
#include "FGGamePhaseManager.h"
#include "Engine/World.h"
#include "FGSchematicManager.h"
#include "FGBuildableSubsystem.h"
#include "FGLightweightBuildableSubsystem.h"
#include "FGGamePhase.h"
#include "PTGameAccess.h"
#include "FGSchematic.h"
#include "PTLog.h"
#include "PTPerf.h"
#include "UI/SPTHud.h"

int32 PT_ReadSteamPlayMinutes(); // PTSteamPlaytime.cpp

int32 APTSubsystem::GetSavePlaySeconds() const
{
	// playtime at load + real time since: steady every second. The game's own counter runs in game time and is
	// corrected for Game speed in whole seconds (Tick), so it would jump back and forth while Game speed is on.
	return FMath::Max(0, PlayAtLoad) + GetSessionPlaySeconds();
}

int32 APTSubsystem::GetSessionPlaySeconds() const
{
	return FMath::FloorToInt(RealPlaySinceLoad);
}

int32 APTSubsystem::GetSteamPlaySeconds() const
{
	if (SteamPlayMinutes == -2) SteamPlayMinutes = PT_ReadSteamPlayMinutes(); // once, when the popup opens first
	if (SteamPlayMinutes < 0) return -1;
	// Steam adds this run when the game quits: until then it is added here (real time since the game started)
	return SteamPlayMinutes * 60 + FMath::FloorToInt(FPlatformTime::Seconds() - GStartTime);
}

float APTSubsystem::GetSecondsSinceSave() const
{
	return GPTLastSaveTime > 0.0 ? (float)(FPlatformTime::Seconds() - GPTLastSaveTime) : -1.f;
}

float APTSubsystem::GetSecondsToAutosave() const
{
	return FPTGameAccess::GetSecondsToAutosave(GetWorld());
}

APTSubsystem::FSaveStats APTSubsystem::GetSaveStats() const
{
	FSaveStats Stats;
	UWorld* World = GetWorld();
	if (!World) return Stats;
	if (const AFGGamePhaseManager* Phases = AFGGamePhaseManager::Get(World))
	{
		if (const UFGGamePhase* Phase = Phases->GetCurrentGamePhase()) Stats.Phase = FPTGameAccess::GetDisplayNameOf(Phase);
	}
	if (const AFGSchematicManager* Schematics = AFGSchematicManager::Get(World))
	{
		TArray<TSubclassOf<UFGSchematic>> Milestones;
		Schematics->GetPurchasedSchematicsOfTypes({ ESchematicType::EST_Milestone }, Milestones);
		Stats.Milestones = Milestones.Num();
	}
	if (const AFGBuildableSubsystem* Buildables = AFGBuildableSubsystem::Get(World))
	{
		Stats.Buildings = Buildables->GetAllBuildablesRef().Num();
	}
	// foundations, walls, beams ... are no actors: counted from the lightweight lists (removed ones are left empty there)
	if (const AFGLightweightBuildableSubsystem* Light = AFGLightweightBuildableSubsystem::Get(World))
	{
		for (const auto& Pair : Light->GetAllLightweightBuildableInstances())
		{
			for (const FRuntimeBuildableInstanceData& Instance : Pair.Value)
			{
				if (Instance.BuiltWithRecipe) ++Stats.Buildings;
			}
		}
	}
	return Stats;
}

bool APTSubsystem::HandleTimeBarClick(const FVector2D& ScreenPos)
{
	return Hud.IsValid() && Hud->HandleClickAt(ScreenPos);
}

void APTSubsystem::ToggleStopwatch()
{
	const double Now = FPlatformTime::Seconds();
	if (bStopwatchRunning)
	{
		StopwatchElapsed = Now - StopwatchStartTime;
		StopwatchStopTime = Now;
		bStopwatchRunning = false;
	}
	else
	{
		StopwatchStartTime = Now; // every start begins at 0
		StopwatchElapsed = 0.0;
		bStopwatchRunning = true;
		bStopwatchUsed = true;
	}
	// stopwatch: two short high beeps on start, one longer low beep on stop
	if (bStopwatchRunning) PlayTones({ FVector2D(1320.f, 0.05f), FVector2D(0.f, 0.04f), FVector2D(1320.f, 0.05f) });
	else PlayTones({ FVector2D(784.f, 0.18f) });
}

void APTSubsystem::ResetStopwatch()
{
	bStopwatchRunning = false;
	bStopwatchUsed = false;
	StopwatchElapsed = 0.0;
	StopwatchStopTime = -1000.0;
}

double APTSubsystem::GetStopwatchSeconds() const
{
	return bStopwatchRunning ? FPlatformTime::Seconds() - StopwatchStartTime : StopwatchElapsed;
}

bool APTSubsystem::ShouldShowStopwatch() const
{
	if (bStopwatchRunning) return true;
	if (!bStopwatchUsed) return false;
	if (Settings.StopwatchShowSeconds >= 61.f) return true; // "always"
	return FPlatformTime::Seconds() - StopwatchStopTime < Settings.StopwatchShowSeconds;
}

