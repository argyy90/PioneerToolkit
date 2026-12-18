// Developer tool: switch the local pioneer between first and third person (to look at the player model).
#include "Dev/PTDev.h"
#include "PTLog.h"
#include "FGCharacterPlayer.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

void PTDev::ToggleThirdPerson(UWorld* World)
{
	if (!IsDeveloper() || !World) return;
	APlayerController* PC = World->GetFirstPlayerController();
	AFGCharacterPlayer* Player = PC ? Cast<AFGCharacterPlayer>(PC->GetPawn()) : nullptr;
	if (!Player) return;
	const ECameraMode Next = Player->GetCameraMode() == ECameraMode::ECM_ThirdPerson ? ECameraMode::ECM_FirstPerson : ECameraMode::ECM_ThirdPerson;
	Player->SetCameraMode(Next);
	UE_LOG(LogPioneerToolkit, Display, TEXT("Developer: camera %s"), Next == ECameraMode::ECM_ThirdPerson ? TEXT("third person") : TEXT("first person"));
}
