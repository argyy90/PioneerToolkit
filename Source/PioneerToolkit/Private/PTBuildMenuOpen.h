#pragma once

#include "CoreMinimal.h"

/** Faster build menu opening (see PTBuildMenuOpen.cpp). Client only, same settings switch as the faster search. */
namespace PTBuildMenuOpen
{
	/** once per game session, from PTBuildMenuSearch::Install (not while Snappy Build Menu is installed) */
	void Install(class UClass* BuildMenuClass);
	/** developer log: what was skipped since the last call */
	FString TakeDevCounters();
}
