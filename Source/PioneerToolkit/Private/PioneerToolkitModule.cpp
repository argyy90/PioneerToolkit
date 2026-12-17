#include "Modules/ModuleManager.h"

#include "PTLog.h"
#include "PTGameAccess.h"

DEFINE_LOG_CATEGORY(LogPioneerToolkit);

void PT_InstallNoAmmoHooks();
void PT_InstallTrashOutputHook();
void PT_InstallChainGuardHook();

class FPioneerToolkitModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		UE_LOG(LogPioneerToolkit, Display, TEXT("Pioneer Toolkit loaded"));
		PT_InstallNoAmmoHooks();
		PT_InstallTrashOutputHook();
		PT_InstallChainGuardHook();
		FPTGameAccess::InstallOneHitKillHook();
		FPTGameAccess::InstallJetpackFuelHook();
		FPTGameAccess::InstallGameChatHook();
		FPTGameAccess::InstallLiftHologramMeshHook();
		FPTGameAccess::InstallLongPathHologramHook();
		FPTGameAccess::InstallSaveTimeHook();
		FPTGameAccess::InstallFuseHook();
		FPTGameAccess::InstallDepotUploadHook();
	}

	virtual void ShutdownModule() override
	{
	}
};

IMPLEMENT_GAME_MODULE(FPioneerToolkitModule, PioneerToolkit);
