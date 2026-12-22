#include "Modules/ModuleManager.h"

#include "PTLog.h"
#include "PTGameAccess.h"
#include "PTErrorReport.h"
#include "PTSessionStats.h"
#include "PTPlayerList.h"
#include "PTActivity.h"

DEFINE_LOG_CATEGORY(LogPioneerToolkit);

void PT_InstallNoAmmoHooks();
void PT_InstallTrashOutputHook();
void PT_InstallChainGuardHook();
void PT_InstallExtractorGridHook();

class FPioneerToolkitModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		PTErrorReport::Install(); // first: errors of the start are caught too
		UE_LOG(LogPioneerToolkit, Display, TEXT("Pioneer Toolkit loaded"));
		FPTGameAccess::ScheduleGameLayoutCheck(); // game update protection: features whose game class changed stay off
		PT_InstallNoAmmoHooks();
		PT_InstallTrashOutputHook();
		PT_InstallChainGuardHook();
		PT_InstallExtractorGridHook(); // miners etc. on the world grid
		FPTGameAccess::InstallOneHitKillHook();
		FPTGameAccess::InstallJetpackFuelHook();
		FPTGameAccess::InstallHoverpackNoDriftHook();
		FPTGameAccess::InstallHoverpackAccelerationHook();
		FPTGameAccess::InstallGameChatHook();
		FPTGameAccess::InstallLiftHologramMeshHook();
		FPTGameAccess::InstallLongPathHologramHook();
		FPTGameAccess::InstallSaveTimeHook();
		FPTGameAccess::InstallFuseHook();
		FPTGameAccess::InstallDepotUploadHook();
		FPTGameAccess::InstallTrainStationHooks(); // freight platforms keep running while a train is loaded
		FPTGameAccess::InstallLockerWindowHook();
		FPTGameAccess::InstallProductionHook(); // Session statistics: items produced
		PTSessionStats::InstallDeathHook(); // Session statistics and Iris: deaths of the local player
		PTPlayerList::InstallLoginHook(); // Player list: online time of every player (server)
		PTActivity::InstallHooks(); // Activity log: join / leave and deaths (server)
		FPTGameAccess::InstallDismantleHook(); // Activity log: who dismantled what (server)
	}

	virtual void ShutdownModule() override
	{
		PTErrorReport::Uninstall();
	}
};

IMPLEMENT_GAME_MODULE(FPioneerToolkitModule, PioneerToolkit);
