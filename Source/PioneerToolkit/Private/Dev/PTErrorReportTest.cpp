// Developer tests of the error report popup (PTErrorReport.h), called from the dev tools (UI/SPTMenu_Dev.cpp).
#include "Dev/PTDev.h"
#include "PTErrorReport.h"
#include "PTLog.h"

void PTDev::RaiseTestError()
{
	if (!IsDeveloper()) return;
	// a test pops up every time (the same error normally pops up once per session)
	PTErrorReport::ResetPopupLimit();
	UE_LOG(LogPioneerToolkit, Error, TEXT("Error report test (developer tools): this is not a real error, #%d"), FMath::RandRange(1000, 9999));
}

void PTDev::RaiseTestCrash()
{
	if (!IsDeveloper()) return;
	PTErrorReport::ShowCrash(
		TEXT("LogWindows: Error: === Critical error: ===\nLogWindows: Error: (test from the developer tools, not a real crash)\n")
		TEXT("LogWindows: Error: [Callstack] 0x0000000000000000 FactoryGameSteam-PioneerToolkit-Win64-Shipping.dll!UnknownFunction []"),
		TEXT("FactoryGame-backup-test.log"));
}
