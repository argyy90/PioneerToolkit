#include "PTGameWorldModule.h"
#include "PTSubsystem.h"
#include "PTNodeUpgrade.h"

UPTGameWorldModule::UPTGameWorldModule()
{
	bRootModule = true;
	ModSubsystems.Add(APTSubsystem::StaticClass());

	// node purity upgrades (saved with the game)
	ModSubsystems.Add(APTNodeUpgradeSubsystem::StaticClass());
}
