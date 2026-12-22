// Dedicated server: the subsystem's tick on a dedicated server (no player, menu, HUD, chat or Iris there).
// Part of APTSubsystem (PTSubsystem.h); the actor itself, tick, menu, HUD and settings are in PTSubsystem.cpp.

#include "PTSubsystem.h"
#include "PTSessionStats.h"
#include "PTActivity.h"
#include "FGGameState.h"
#include "FGTimeSubsystem.h"
#include "PTLog.h"
#include "Misc/App.h"
#include "UObject/UObjectGlobals.h"

void APTSubsystem::TickDedicatedServer()
{
	// the server part only (see BeginPlay): no player, menu, HUD, chat or Iris here
	if (!bWorldStarted)
	{
		StartWaitCapped += FMath::Min((float)FApp::GetDeltaTime(), 0.1f);
		if (IsAsyncLoading() && StartWaitCapped < 15.f) return;
		bWorldStarted = true;
		PushServerState();
		if (Settings.bDepotUploadFast) ApplyDepotUpload(true);
		ApplyTrainStations();
		UE_LOG(LogPioneerToolkit, Display, TEXT("Dedicated server: world loaded, server part started"));
		PTSessionStats::ResetProduction(); // Session statistics: production of this save from now on
		PTActivity::Configure(Settings.bActivityLog, Settings.bActivityLogBuild, Settings.ActivityLogMax);
		PTActivity::OnWorldStarted(GetWorld()); // activity log of this save (settings in the server's PioneerToolkit.json)
	}
	const float RealDelta = FApp::GetDeltaTime();
	GameSpeedTimer -= RealDelta;
	if (GameSpeedTimer <= 0.f)
	{
		GameSpeedTimer = 1.f;
		if (bGameSpeedActive) ApplyGameSpeed();
		PushServerState();
		PushInfState();
		if (GetWorld() && GetWorld()->GetGameState())
		{
			const int32 Players = GetWorld()->GetGameState()->PlayerArray.Num();
			if (Players > KnownPlayerCount) FlushChangedNodes();
			KnownPlayerCount = Players;
		}
	}
	TickInf();
	PTSessionStats::TickProduction(GetWorld()); // "per minute" snapshots
	RunEventChecks(RealDelta);
	SinkTimer -= RealDelta;
	if (SinkTimer <= 0.f)
	{
		SinkTimer = 5.f;
		if (Settings.bSinkEverything) ApplySinkEverything();
		if (Settings.bSinkEverything || Settings.bTrashEverything) ApplyDiscardOverride();
		if (Settings.bBeltLengthUnlimited) ApplyBeltLength();
	}
	if (!bResearchTimesApplied) ApplyResearchTimes();
	if (!bSavedCheatsApplied)
	{
		// the world-wide toggles from the server's PioneerToolkit.json (ApplySavedCheats needs a local player)
		AFGGameState* GS = GetWorld() ? GetWorld()->GetGameState<AFGGameState>() : nullptr;
		AFGTimeOfDaySubsystem* Time = AFGTimeOfDaySubsystem::Get(GetWorld());
		if (GS && Time)
		{
			bSavedCheatsApplied = true;
			if (!IsNoCostOnlyMe() && GS->GetCheatNoCost() != Settings.bNoCost) GS->SetCheatNoCost(Settings.bNoCost); // "only me": PushServerState
			if (GS->GetCheatNoPower() != Settings.bNoPower) GS->SetCheatNoPower(Settings.bNoPower);
			if (GS->GetCheatNoFuel() != Settings.bNoFuel) GS->SetCheatNoFuel(Settings.bNoFuel);
			if (Settings.bTimeOfDayPaused) Time->SetTimeSpeedMultiplier(0.f);
			UE_LOG(LogPioneerToolkit, Display, TEXT("Dedicated server: world toggles applied (no cost %d, no power %d, no fuel %d, time paused %d)"),
				Settings.bNoCost, Settings.bNoPower, Settings.bNoFuel, Settings.bTimeOfDayPaused);
		}
	}
	if (!bNodePurityApplied)
	{
		bNodePurityApplied = true;
		ApplyNodePurity(); // also when off: a save from while it was on gets its originals back
	}
	CheckNodePurityForget();
}
