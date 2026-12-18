#include "PTGameWorldModule.h"
#include "PTSubsystem.h"
#include "PTNodeUpgrade.h"
#include "PTServerState.h"

UPTGameWorldModule::UPTGameWorldModule()
{
	bRootModule = true;
	ModSubsystems.Add(APTSubsystem::StaticClass());

	// node purity upgrades (saved with the game)
	ModSubsystems.Add(APTNodeUpgradeSubsystem::StaticClass());

	// multiplayer: world-wide toolkit settings of the server, replicated to the clients
	ModSubsystems.Add(APTServerState::StaticClass());
}
