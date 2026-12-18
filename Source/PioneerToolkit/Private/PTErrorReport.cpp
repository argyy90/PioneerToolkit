#include "PTErrorReport.h"

#include "Async/Async.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformOutputDevices.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/App.h"
#include "Misc/DateTime.h"
#include "Misc/EngineVersion.h"
#include "Misc/FileHelper.h"
#include "Misc/OutputDevice.h"
#include "Misc/OutputDeviceRedirector.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"
#include "Serialization/Archive.h"

#include "PTLog.h"

namespace PTErrorReportPrivate
{
	constexpr int32 MaxRecentLines = 30;   // toolkit log lines in the report (the lead-up to the error)
	constexpr int32 MaxErrorLines = 25;    // error lines kept per session
	constexpr int32 MaxPopupsPerSession = 3;
	constexpr int64 CrashLogTailBytes = 512 * 1024; // the crash block is at the end of the log
	constexpr int32 MaxCrashLines = 60;
	constexpr double MaxCrashAgeDays = 3.0; // an old crash (mod just updated after weeks) is not news any more

	FCriticalSection Lock;
	TArray<FString> RecentLines; // ring of the last toolkit lines
	TArray<FString> ErrorLines;  // errors of this session (shown in the report)
	TSet<FString> ShownErrors;   // signatures that already popped up
	int32 PopupCount = 0;
	int32 NewErrorStart = -1;    // first error not consumed yet (index into ErrorLines), -1 = none
	bool bNotifyQueued = false;
	bool bInstalled = false;

	// crash of the previous session (read at start, game thread only)
	FString CrashBlock;
	FString CrashToolkitLines;
	FString CrashLogName;
	bool bCrashPending = false;

	FSimpleMulticastDelegate PendingDelegate;

	/** "C:\Users\<name>\..." -> "C:\Users\<user>\..." (the report is meant to be posted publicly) */
	FString Anonymize(const FString& In)
	{
		FString Out = In;
		static const TCHAR* const Markers[] = { TEXT("Users\\"), TEXT("Users/"), TEXT("users\\"), TEXT("users/") };
		for (const TCHAR* Marker : Markers)
		{
			int32 From = 0;
			const int32 MarkerLen = FCString::Strlen(Marker);
			while (true)
			{
				const int32 At = Out.Find(Marker, ESearchCase::CaseSensitive, ESearchDir::FromStart, From);
				if (At == INDEX_NONE) break;
				const int32 NameStart = At + MarkerLen;
				int32 NameEnd = NameStart;
				while (NameEnd < Out.Len() && Out[NameEnd] != TEXT('\\') && Out[NameEnd] != TEXT('/') && Out[NameEnd] != TEXT('\n') && Out[NameEnd] != TEXT(' ')) ++NameEnd;
				const FString Name = Out.Mid(NameStart, NameEnd - NameStart);
				if (!Name.IsEmpty() && Name != TEXT("<user>") && Name != TEXT("Public"))
				{
					Out = Out.Left(NameStart) + TEXT("<user>") + Out.Mid(NameEnd);
					NameEnd = NameStart + 6;
				}
				From = NameEnd;
			}
		}
		return Out;
	}

	/** what makes two errors "the same": the text without time stamps and numbers (counts, addresses) */
	FString Signature(const FString& Line)
	{
		FString Out;
		Out.Reserve(Line.Len());
		int32 Start = 0;
		// drop the leading "hh:mm:ss " stamp
		if (Line.Len() > 9 && Line[2] == TEXT(':') && Line[5] == TEXT(':')) Start = 9;
		for (int32 i = Start; i < Line.Len(); ++i)
		{
			if (!FChar::IsDigit(Line[i])) Out.AppendChar(Line[i]);
		}
		return Out;
	}

	class FErrorCatcher : public FOutputDevice
	{
	public:
		virtual void Serialize(const TCHAR* V, ELogVerbosity::Type Verbosity, const FName& Category) override
		{
			if (!V) return;
			const ELogVerbosity::Type Level = (ELogVerbosity::Type)(Verbosity & ELogVerbosity::VerbosityMask);
			const bool bOurs = Category == LogPioneerToolkit.GetCategoryName();
			const bool bError = Level != ELogVerbosity::NoLogging && Level <= ELogVerbosity::Error;
			// someone else's error that names the toolkit: an asset or the DLL of the mod (ensure callstacks)
			const bool bAboutUs = bError && !bOurs && FCString::Stristr(V, TEXT("PioneerToolkit")) != nullptr;
			if (!bOurs && !bAboutUs) return;

			const FString Line = FString::Printf(TEXT("%s %s%s: %s"), *FDateTime::Now().ToString(TEXT("%H:%M:%S")), *Category.ToString(),
				Level == ELogVerbosity::Warning ? TEXT(" (warning)") : bError ? TEXT(" (error)") : TEXT(""), V);

			bool bNotify = false;
			{
				FScopeLock Guard(&Lock);
				if (bOurs)
				{
					if (RecentLines.Num() >= MaxRecentLines) RecentLines.RemoveAt(0, 1, EAllowShrinking::No);
					RecentLines.Add(Line);
				}
				if (bError && ErrorLines.Num() < MaxErrorLines)
				{
					if (NewErrorStart < 0) NewErrorStart = ErrorLines.Num();
					ErrorLines.Add(Line);
					if (!bNotifyQueued) { bNotifyQueued = true; bNotify = true; }
				}
			}
			// shown from the game thread, a moment later (never from inside whatever code just logged)
			if (bNotify && Level != ELogVerbosity::Fatal && !GIsCriticalError && FTaskGraphInterface::IsRunning()) // Fatal: the game is going down
			{
				AsyncTask(ENamedThreads::GameThread, []()
				{
					{
						FScopeLock Guard(&Lock);
						bNotifyQueued = false;
					}
					PendingDelegate.Broadcast();
				});
			}
		}

		virtual bool CanBeUsedOnAnyThread() const override { return true; }
		virtual bool CanBeUsedOnMultipleThreads() const override { return true; }
	};

	TUniquePtr<FErrorCatcher> Catcher;

	/** the end of a file as text (the crash block is the last thing in the log) */
	FString ReadTail(const FString& Path, int64 MaxBytes)
	{
		TUniquePtr<FArchive> Reader(IFileManager::Get().CreateFileReader(*Path, FILEREAD_AllowWrite));
		if (!Reader) return FString();
		const int64 Size = Reader->TotalSize();
		const int64 Start = FMath::Max<int64>(0, Size - MaxBytes);
		const int64 Len = Size - Start;
		if (Len <= 0) return FString();
		TArray<uint8> Bytes;
		Bytes.SetNumUninitialized(Len);
		Reader->Seek(Start);
		Reader->Serialize(Bytes.GetData(), Len);
		FString Text;
		FFileHelper::BufferToString(Text, Bytes.GetData(), (int32)Len); // UTF-8 (a cut first character does no harm)
		return Text;
	}

	/** the newest FactoryGame-backup-*.log: the session before this one (the engine renamed it at start) */
	FString FindPreviousLog()
	{
		const FString Current = FPlatformOutputDevices::GetAbsoluteLogFilename();
		const FString Dir = FPaths::GetPath(Current);
		const FString Base = FPaths::GetBaseFilename(Current);
		TArray<FString> Files;
		IFileManager::Get().FindFiles(Files, *(Dir / (Base + TEXT("-backup-*.log"))), true, false);
		FString Best;
		FDateTime BestTime = FDateTime::MinValue();
		for (const FString& Name : Files)
		{
			const FString Full = Dir / Name;
			const FDateTime Time = IFileManager::Get().GetTimeStamp(*Full);
			if (Time > BestTime) { BestTime = Time; Best = Full; }
		}
		if (Best.IsEmpty() || (FDateTime::UtcNow() - BestTime).GetTotalDays() > MaxCrashAgeDays) return FString();
		return Best;
	}

	/** file that remembers which crash log was already shown (one name, next to the settings) */
	FString CheckedFile() { return FPaths::ProjectSavedDir() / TEXT("PioneerToolkit_CrashChecked.txt"); }

	void CheckPreviousCrash()
	{
		const FString Log = FindPreviousLog();
		if (Log.IsEmpty()) return;
		const FString LogName = FPaths::GetCleanFilename(Log);
		FString Checked;
		FFileHelper::LoadFileToString(Checked, *CheckedFile());
		if (Checked.TrimStartAndEnd() == LogName) return;
		FFileHelper::SaveStringToFile(LogName, *CheckedFile()); // looked at once, shown at most once

		const FString Tail = ReadTail(Log, CrashLogTailBytes);
		const int32 CrashAt = Tail.Find(TEXT("=== Critical error: ==="), ESearchCase::CaseSensitive, ESearchDir::FromEnd);
		if (CrashAt == INDEX_NONE) return; // ended normally
		const FString Block = Tail.Mid(CrashAt);
		if (!Block.Contains(TEXT("PioneerToolkit"))) return; // a crash, but nothing points at the toolkit

		TArray<FString> Lines;
		Block.ParseIntoArrayLines(Lines, true);
		if (Lines.Num() > MaxCrashLines) Lines.SetNum(MaxCrashLines);
		CrashBlock = FString::Join(Lines, TEXT("\n"));

		// the toolkit's last lines before the crash: what it was doing
		TArray<FString> Before;
		Tail.Left(CrashAt).ParseIntoArrayLines(Before, true);
		TArray<FString> Ours;
		for (int32 i = Before.Num() - 1; i >= 0 && Ours.Num() < MaxRecentLines; --i)
		{
			if (Before[i].Contains(TEXT("LogPioneerToolkit:"))) Ours.Insert(Before[i], 0);
		}
		CrashToolkitLines = FString::Join(Ours, TEXT("\n"));
		CrashLogName = LogName;
		bCrashPending = true;
	}

	FString PluginVersion(const TCHAR* Name)
	{
		const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(Name);
		return Plugin.IsValid() ? Plugin->GetDescriptor().VersionName : FString(TEXT("?"));
	}

	/** the other mods (plugins under a Mods folder): conflicts are a common cause */
	FString OtherMods()
	{
		TArray<FString> Names;
		for (const TSharedRef<IPlugin>& Plugin : IPluginManager::Get().GetEnabledPlugins())
		{
			const FString Dir = Plugin->GetBaseDir().Replace(TEXT("\\"), TEXT("/"));
			if (!Dir.Contains(TEXT("/Mods/"))) continue;
			const FString Name = Plugin->GetName();
			if (Name == TEXT("PioneerToolkit") || Name == TEXT("SML")) continue;
			Names.Add(FString::Printf(TEXT("%s %s"), *Name, *Plugin->GetDescriptor().VersionName));
		}
		Names.Sort();
		return Names.Num() ? FString::Join(Names, TEXT(", ")) : FString(TEXT("none"));
	}
}

namespace PTErrorReport
{
	using namespace PTErrorReportPrivate;

	void Install()
	{
		if (bInstalled || IsRunningDedicatedServer() || !GLog) return;
		bInstalled = true;
		Catcher = MakeUnique<FErrorCatcher>();
		GLog->AddOutputDevice(Catcher.Get());
		if (!GIsEditor) CheckPreviousCrash();
		if (bCrashPending) UE_LOG(LogPioneerToolkit, Display, TEXT("Error report: the last session crashed in the toolkit (%s), shown when the world is loaded"), *CrashLogName);
	}

	void Uninstall()
	{
		if (!bInstalled) return;
		bInstalled = false;
		if (GLog && Catcher) GLog->RemoveOutputDevice(Catcher.Get());
		Catcher.Reset();
	}

	FSimpleMulticastDelegate& OnPending() { return PendingDelegate; }

	bool HasPending()
	{
		FScopeLock Guard(&Lock);
		return bCrashPending || NewErrorStart >= 0;
	}

	bool ConsumeNew(bool& bOutCrash)
	{
		FScopeLock Guard(&Lock);
		bOutCrash = false;
		if (bCrashPending)
		{
			bCrashPending = false;
			bOutCrash = true;
			return true;
		}
		if (NewErrorStart < 0) return false;
		bool bNews = false;
		for (int32 i = NewErrorStart; i < ErrorLines.Num(); ++i)
		{
			bool bAlready = false;
			ShownErrors.Add(Signature(ErrorLines[i]), &bAlready);
			if (!bAlready) bNews = true;
		}
		NewErrorStart = -1;
		if (!bNews || PopupCount >= MaxPopupsPerSession) return false;
		++PopupCount;
		return true;
	}

	FString BuildReport(bool bCrash, const FString& Context)
	{
		FString What;
		FString Recent;
		if (bCrash)
		{
			What = CrashBlock;
			Recent = CrashToolkitLines;
		}
		else
		{
			FScopeLock Guard(&Lock);
			What = FString::Join(ErrorLines, TEXT("\n"));
			Recent = FString::Join(RecentLines, TEXT("\n"));
		}

		FString R;
		R += bCrash ? TEXT("**Pioneer Toolkit crash report**\n\n") : TEXT("**Pioneer Toolkit error report**\n\n");
		R += FString::Printf(TEXT("- Mod version: %s\n"), *PluginVersion(TEXT("PioneerToolkit")));
		R += FString::Printf(TEXT("- SML: %s\n"), *PluginVersion(TEXT("SML")));
		R += FString::Printf(TEXT("- Game: %s (CL %u)\n"), FApp::GetBuildVersion(), FEngineVersion::Current().GetChangelist());
		if (!Context.IsEmpty()) R += FString::Printf(TEXT("- Mode: %s\n"), *Context);
		R += FString::Printf(TEXT("- Other mods: %s\n"), *OtherMods());
		if (bCrash) R += FString::Printf(TEXT("- Crash log: %s\n"), *CrashLogName);
		R += FString::Printf(TEXT("- Time (UTC): %s\n"), *FDateTime::UtcNow().ToString(TEXT("%Y-%m-%d %H:%M")));
		R += TEXT("\n**What I was doing:** (please describe)\n\n");
		R += bCrash ? TEXT("**Crash:**\n```\n") : TEXT("**Errors:**\n```\n");
		R += What.IsEmpty() ? TEXT("(none)") : What;
		R += TEXT("\n```\n\n**Toolkit log (last lines):**\n```\n");
		R += Recent.IsEmpty() ? TEXT("(none)") : Recent;
		R += TEXT("\n```\n");
		return Anonymize(R);
	}

	FString SaveToFile(const FString& Report)
	{
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectLogDir() / TEXT("PioneerToolkit_ErrorReport.txt"));
		return FFileHelper::SaveStringToFile(Report, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) ? Path : FString();
	}

	const TCHAR* IssuesUrl() { return TEXT("https://github.com/argyy90/PioneerToolkit/issues/new"); }

	void RaiseTestError()
	{
		{
			// a test pops up every time (the same error normally pops up once per session)
			FScopeLock Guard(&Lock);
			ShownErrors.Reset();
			PopupCount = 0;
		}
		UE_LOG(LogPioneerToolkit, Error, TEXT("Error report test (developer tools): this is not a real error, #%d"), FMath::RandRange(1000, 9999));
	}

	void RaiseTestCrash()
	{
		CrashBlock = TEXT("LogWindows: Error: === Critical error: ===\nLogWindows: Error: (test from the developer tools, not a real crash)\n")
			TEXT("LogWindows: Error: [Callstack] 0x0000000000000000 FactoryGameSteam-PioneerToolkit-Win64-Shipping.dll!UnknownFunction []");
		{
			FScopeLock Guard(&Lock);
			CrashToolkitLines = FString::Join(RecentLines, TEXT("\n"));
		}
		CrashLogName = TEXT("FactoryGame-backup-test.log");
		bCrashPending = true;
		PendingDelegate.Broadcast();
	}
}
