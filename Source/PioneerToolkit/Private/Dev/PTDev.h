// Developer / test tools of the mod.
// Everything that is only there for testing lives in Dev/ (logic) and UI/SPTMenu_Dev.cpp (menu buttons) and is gated by
// PTDev::IsDeveloper(): it ships with the release, but only the mod author's Steam account sees or runs it.
#pragma once

#include "CoreMinimal.h"

namespace PTDev
{
	/** true when the Steam account signed in on this PC is a developer account (Windows registry, read until Steam answers) */
	bool IsDeveloper();
	/** developer only, once per game session: build menu blueprints (variables, functions, what they call) to Saved/Logs/PioneerToolkit_BuildMenuDump.txt */
	void DumpBuildMenu(class UClass* BuildMenuClass);
	/** developer only: logs when the build menu opens or closes and the times of the frames after it */
	void WatchBuildMenu(class UClass* BuildMenuClass);
	/** developer only: times the blueprint functions of the build menu, reported by WatchBuildMenu */
	void ProfileBuildMenu();
	/** developer only (PTErrorReportTest.cpp): a fake toolkit error / the crash popup with a fake crash */
	void RaiseTestError();
	void RaiseTestCrash();
	/** developer only (PTDevCamera.cpp): local pioneer first person <-> third person */
	void ToggleThirdPerson(class UWorld* World);
}
