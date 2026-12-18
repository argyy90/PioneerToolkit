#pragma once

#include "CoreMinimal.h"

/** Faster build menu search (see PTBuildMenuSearch.cpp). Client only. */
namespace PTBuildMenuSearch
{
	/** once per game session, after the first world is loaded; does nothing while Snappy Build Menu is installed */
	void Install();
	/** the settings switch; the patches stay, they pass everything on to the game while off */
	void SetEnabled(bool bEnable);
	/** the settings switch (also used by the faster opening) */
	bool IsEnabled();
	/** the build menu's browser closes: its search results leave the list (kept for the next search) */
	void OnBrowserClosing(class UObject* Browser);
	/** drops a waiting search of the world that ends */
	void OnWorldEnd();
	/** Snappy Build Menu does the same: then the toolkit leaves the build menu alone */
	bool IsSnappyInstalled();
}
