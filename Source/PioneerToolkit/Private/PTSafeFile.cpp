#include "PTSafeFile.h"
#include "PTLog.h"

#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/DateTime.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace PTSafeFile
{
	static FString TmpPath(const FString& Path) { return Path + TEXT(".tmp"); }

	EResult LoadText(const FString& Path, FString& OutText)
	{
		OutText.Reset();
		IFileManager& Files = IFileManager::Get();
		if (!Files.FileExists(*Path))
		{
			// the game stopped between removing the old file and moving the new one in: the .tmp is complete
			const FString Tmp = TmpPath(Path);
			if (Files.FileExists(*Tmp) && FFileHelper::LoadFileToString(OutText, *Tmp) && !OutText.IsEmpty())
			{
				UE_LOG(LogPioneerToolkit, Warning, TEXT("%s was missing, taken from %s"), *FPaths::GetCleanFilename(Path), *FPaths::GetCleanFilename(Tmp));
				Files.Move(*Path, *Tmp, true, false, false, true);
				return EResult::Ok;
			}
			OutText.Reset();
			return EResult::Missing;
		}
		// a virus scanner or cloud sync can hold the file for a moment
		for (int32 Try = 0; Try < 3; ++Try)
		{
			if (FFileHelper::LoadFileToString(OutText, *Path)) return EResult::Ok;
			FPlatformProcess::Sleep(0.05f);
		}
		OutText.Reset();
		UE_LOG(LogPioneerToolkit, Warning, TEXT("%s could not be read (in use by another program?): it is left as it is"), *FPaths::GetCleanFilename(Path));
		return EResult::Unreadable;
	}

	EResult LoadJsonObject(const FString& Path, TSharedPtr<FJsonObject>& OutRoot)
	{
		OutRoot.Reset();
		FString Text;
		const EResult Result = LoadText(Path, Text);
		if (Result != EResult::Ok) return Result;
		TSharedPtr<FJsonObject> Root;
		if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
		{
			KeepBroken(Path);
			return EResult::Broken;
		}
		OutRoot = Root;
		return EResult::Ok;
	}

	void KeepBroken(const FString& Path)
	{
		const FString Copy = Path + FDateTime::Now().ToString(TEXT(".broken-%Y%m%d-%H%M%S"));
		const bool bCopied = IFileManager::Get().Copy(*Copy, *Path, false) == COPY_OK;
		UE_LOG(LogPioneerToolkit, Warning, TEXT("%s is not valid JSON: %s"), *FPaths::GetCleanFilename(Path),
			bCopied ? *FString::Printf(TEXT("kept as %s"), *FPaths::GetCleanFilename(Copy)) : TEXT("the copy FAILED"));
	}

	bool SaveText(const FString& Path, const FString& Text, FFileHelper::EEncodingOptions Encoding)
	{
		IFileManager& Files = IFileManager::Get();
		const FString Tmp = TmpPath(Path);
		if (!FFileHelper::SaveStringToFile(Text, *Tmp, Encoding))
		{
			Files.Delete(*Tmp, false, false, true);
			UE_LOG(LogPioneerToolkit, Warning, TEXT("%s could not be saved (writing failed), the old file is kept"), *FPaths::GetCleanFilename(Path));
			return false;
		}
		if (!Files.Move(*Path, *Tmp, true, false, false, true))
		{
			// the .tmp stays: if the old file is gone already, the next load takes the .tmp
			UE_LOG(LogPioneerToolkit, Warning, TEXT("%s could not be replaced (in use by another program?), the new state is in %s"),
				*FPaths::GetCleanFilename(Path), *FPaths::GetCleanFilename(Tmp));
			return false;
		}
		return true;
	}
}
