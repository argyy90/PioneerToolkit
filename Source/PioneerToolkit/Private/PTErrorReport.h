#pragma once

#include "CoreMinimal.h"
#include "Delegates/Delegate.h"

/**
 * Error report for players (1.1.7): nothing is sent anywhere. Errors of the toolkit are caught from the log and shown in
 * a popup (UI/SPTErrorReport) with a "Copy report" button, so the player can paste it into a GitHub issue.
 * - while playing: Error lines of LogPioneerToolkit, and Error lines of any category that name the toolkit
 *   (e.g. an asset of the mod that fails to load). Warnings are not errors (the toolkit logs many harmless ones).
 * - after a crash: at the next start the previous game log (FactoryGame-backup-*.log) is read; when its crash block
 *   names the toolkit (its DLL in the callstack), the popup shows it once the world is loaded.
 * Caught on any thread (own FOutputDevice), handed to the game thread with AsyncTask, shown by APTSubsystem.
 */
namespace PTErrorReport
{
	/** module start: catch log lines from now on and look at the previous session's log for a toolkit crash */
	void Install();
	void Uninstall();

	/** game thread, broadcast when something new could be shown (the subsystem calls ConsumeNew then) */
	FSimpleMulticastDelegate& OnPending();

	/**
	 * Something new worth a popup? Marks it as shown. bOutCrash: it is the crash of the last session.
	 * The same error pops up once per session, at most 3 popups per session; later errors still go into the report.
	 */
	bool ConsumeNew(bool& bOutCrash);
	/** anything waiting (not yet consumed)? */
	bool HasPending();

	/** the text the player copies (Markdown for a GitHub issue); Context = e.g. "Single player" */
	FString BuildReport(bool bCrash, const FString& Context);
	/** also kept as a file next to the game log; returns the full path ("" when it could not be written) */
	FString SaveToFile(const FString& Report);

	/** where players report it */
	const TCHAR* IssuesUrl();

	/** for the developer tests (Dev/PTErrorReportTest.cpp): the same error may pop up again / show a crash block now */
	void ResetPopupLimit();
	void ShowCrash(const FString& Block, const FString& LogName);
}
