// Dimensional depot upload at the rate of a belt tier (Factory page, Production card).
//
// The game uploads one item every "time to upload" seconds: UFGCentralStorageSettings::mDefaultTimeToUpload (4 s)
// minus the MAM upgrades (up to 93.75 % off = 0.25 s = 240 / min). Uploaders in the world (AFGCentralStorageContainer)
// keep their own copy in mTimeToUpload, read in UpdateTimeToUpload() from the central storage subsystem; the player's
// inventory upload reads the same getter. Both getters are hooked (FPTGameAccess::InstallDepotUploadHook) and return
// 60 / rate while the switch is on (GPTDepotUploadTime > 0); then every uploader reads it again.
// Nothing is saved with the game: turning it off (or removing the mod) gives the game's own value back.

#include "PTSubsystem.h"
#include "PTCompat.h"
#include "PTRemoteCallObject.h"
#include "PTLog.h"
#include "FGCentralStorageSubsystem.h"
#include "Buildables/FGCentralStorageContainer.h"
#include "EngineUtils.h"

extern float GPTDepotUploadTime;

int32 APTSubsystem::GetBeltRate(int32 Tier)
{
	static const int32 Rates[6] = { 60, 120, 270, 480, 780, 1200 };
	return Rates[FMath::Clamp(Tier, 1, 6) - 1];
}

void APTSubsystem::SetDepotUploadFast(bool bEnable)
{
	if (Settings.bDepotUploadFast == bEnable) return;
	if (ForwardGlobal(EPTGlobal::DepotUploadFast, bEnable)) return;
	Settings.bDepotUploadFast = bEnable;
	Settings.Save();
	ApplyDepotUpload();
}

void APTSubsystem::SetDepotUploadTier(int32 Tier)
{
	Tier = FMath::Clamp(Tier, 1, 6);
	if (Settings.DepotUploadTier == Tier) return;
	if (ForwardGlobal(EPTGlobal::DepotUploadTier, (float)Tier)) return;
	Settings.DepotUploadTier = Tier;
	Settings.Save();
	if (Settings.bDepotUploadFast) ApplyDepotUpload();
}

void APTSubsystem::ApplyDepotUpload(bool bForce)
{
	// the server uploads (a joined client only shows the progress it gets from the server)
	const float Time = (!IsJoinedClient() && Settings.bDepotUploadFast && PTCompat::IsOn(EPTCompat::DepotUpload)) ? 60.f / (float)GetBeltRate(Settings.DepotUploadTier) : 0.f;
	if (!bForce && FMath::IsNearlyEqual(Time, GPTDepotUploadTime)) return;
	GPTDepotUploadTime = Time;
	// uploaders keep a copy of the time: let each read it again (off: the game's own value comes back)
	int32 Count = 0;
	// all uploaders of the world (the central storage subsystem's own list was empty in testing)
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<AFGCentralStorageContainer> It(World); It; ++It)
		{
			if (IsValid(*It)) { It->UpdateTimeToUpload(); ++Count; }
		}
	}
	UE_LOG(LogPioneerToolkit, Display, TEXT("Depot upload: %s (%d uploaders updated)"),
		Time > 0.f ? *FString::Printf(TEXT("%d / min"), GetBeltRate(Settings.DepotUploadTier)) : TEXT("game default"), Count);
}
