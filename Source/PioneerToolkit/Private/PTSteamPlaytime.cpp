// Steam playtime of Satisfactory for the playtime popup (time bar, 1.1.6).
// The Steam client API has no call for an app's playtime; Steam keeps it (in minutes) in its local config file
// userdata/<account>/config/localconfig.vdf under apps/526870/Playtime. Read once, only on Windows; Epic and
// servers have none (the popup then hides the value). Steam writes it when the game quits, so the current run is
// not in it yet (the popup adds the time since the game started).

#include "CoreMinimal.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "PTLog.h"

#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
#include "Windows/WindowsHWrapper.h"
#include "Windows/HideWindowsPlatformTypes.h"
#endif

namespace
{
	/** "Playtime" of app 526870 in the text of a localconfig.vdf, -1 if not there */
	int32 FindPlaytimeMinutes(const FString& Text)
	{
		const FString AppKey = TEXT("\"526870\"");
		int32 From = 0;
		while (true)
		{
			const int32 At = Text.Find(AppKey, ESearchCase::CaseSensitive, ESearchDir::FromStart, From);
			if (At == INDEX_NONE) return -1;
			From = At + AppKey.Len();
			// the app's block: the next non-blank character must open it
			int32 i = From;
			while (i < Text.Len() && FChar::IsWhitespace(Text[i])) ++i;
			if (i >= Text.Len() || Text[i] != TEXT('{')) continue;
			// to its closing brace (blocks nest)
			int32 Depth = 0, End = i;
			for (; End < Text.Len(); ++End)
			{
				if (Text[End] == TEXT('{')) ++Depth;
				else if (Text[End] == TEXT('}') && --Depth == 0) break;
			}
			const FString Block = Text.Mid(i, End - i);
			const int32 Key = Block.Find(TEXT("\"Playtime\""), ESearchCase::IgnoreCase);
			if (Key == INDEX_NONE) continue;
			// "Playtime"<blanks>"1234"
			const int32 Open = Block.Find(TEXT("\""), ESearchCase::CaseSensitive, ESearchDir::FromStart, Key + 10);
			const int32 Close = Open == INDEX_NONE ? INDEX_NONE : Block.Find(TEXT("\""), ESearchCase::CaseSensitive, ESearchDir::FromStart, Open + 1);
			if (Close == INDEX_NONE) continue;
			const FString Value = Block.Mid(Open + 1, Close - Open - 1);
			if (Value.IsNumeric()) return FCString::Atoi(*Value);
		}
	}
}

int32 PT_ReadSteamPlayMinutes()
{
#if PLATFORM_WINDOWS
	TArray<FString> SteamDirs;
	FString FromRegistry;
	if (FPlatformMisc::QueryRegKey(HKEY_CURRENT_USER, TEXT("Software\\Valve\\Steam"), TEXT("SteamPath"), FromRegistry) && !FromRegistry.IsEmpty())
		SteamDirs.Add(FromRegistry);
	SteamDirs.Add(TEXT("C:/Program Files (x86)/Steam"));
	SteamDirs.Add(TEXT("C:/Program Files/Steam"));

	for (const FString& Dir : SteamDirs)
	{
		const FString UserData = FPaths::Combine(Dir, TEXT("userdata"));
		TArray<FString> Accounts;
		IFileManager::Get().FindFiles(Accounts, *FPaths::Combine(UserData, TEXT("*")), false, true);
		// several Steam accounts on this PC: the config written last belongs to the one playing now
		FString Best;
		FDateTime BestTime = FDateTime::MinValue();
		for (const FString& Account : Accounts)
		{
			const FString File = FPaths::Combine(UserData, Account, TEXT("config"), TEXT("localconfig.vdf"));
			const FDateTime Time = IFileManager::Get().GetTimeStamp(*File);
			if (Time != FDateTime::MinValue() && Time > BestTime) { BestTime = Time; Best = File; }
		}
		if (Best.IsEmpty()) continue;
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *Best)) continue;
		const int32 Minutes = FindPlaytimeMinutes(Text);
		UE_LOG(LogPioneerToolkit, Display, TEXT("Steam playtime: %d min (%s)"), Minutes, *Best);
		return Minutes;
	}
#endif
	return -1;
}
