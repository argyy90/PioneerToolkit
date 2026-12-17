// Developer / test tools of the mod.
// Everything that is only there for testing lives in Dev/ (logic) and UI/SPTMenu_Dev.cpp (menu buttons) and is gated by
// PTDev::IsDeveloper(): it ships with the release, but only the mod author's Steam account sees or runs it.
#pragma once

#include "CoreMinimal.h"

namespace PTDev
{
	/** true when the Steam account signed in on this PC is a developer account (Windows registry, read until Steam answers) */
	bool IsDeveloper();
}
