// Loading and saving the toolkit's own files in Saved/ (settings, fill / trash, node purity, node prices, teleports, chat)
// without losing them:
// - a missing file and a file that can not be read right now (locked by a virus scanner or cloud sync) are told apart,
// - a file that is no valid JSON is copied to <name>.broken-<date> before anything writes over it,
// - saving writes <name>.tmp first and only then replaces the file: a crash while writing leaves the old file
//   (or, between removing the old one and moving the new one in, the complete .tmp, which the next load picks up).

#pragma once

#include "CoreMinimal.h"
#include "Misc/FileHelper.h"

class FJsonObject;

namespace PTSafeFile
{
	enum class EResult : uint8
	{
		Ok,
		Missing,    // no file yet
		Unreadable, // the file is there but could not be read: never write over it
		Broken      // read, but no valid JSON: a copy was kept (KeepBroken)
	};

	EResult LoadText(const FString& Path, FString& OutText);

	/** a JSON object file; Broken = not a JSON object (the file was copied before anyone writes over it) */
	EResult LoadJsonObject(const FString& Path, TSharedPtr<FJsonObject>& OutRoot);

	/** copies the file to <name>.broken-<date> (never overwrites an older copy) */
	void KeepBroken(const FString& Path);

	/** writes <name>.tmp, then replaces the file; false (and a warning in the log) when it did not work */
	bool SaveText(const FString& Path, const FString& Text, FFileHelper::EEncodingOptions Encoding = FFileHelper::EEncodingOptions::AutoDetect);
}
