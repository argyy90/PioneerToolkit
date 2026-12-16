// "Reload blueprints": the game reads the blueprint folder only when a world is loaded, so a .sbp file copied into
// the folder while playing shows up only after reloading the save. This loads every .sbp in the world's blueprint
// folder that the game does not know yet, with the game's own calls (the same order as the mods SBS and
// FactoryArchiveLive use): ReadBlueprintFromDisc per file, then RefreshBlueprintsAndDescriptors, MarkRecordDataDirty,
// GenerateManifest. Host / single player only: clients get blueprints from the host. Files are never written or deleted.

#include "PTSubsystem.h"
#include "PTLog.h"

#include "FGBlueprintSubsystem.h"
#include "FGFactoryBlueprintTypes.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"

FText APTSubsystem::ReloadBlueprints()
{
	AFGBlueprintSubsystem* Blueprints = AFGBlueprintSubsystem::Get(GetWorld());
	if (!Blueprints) return NSLOCTEXT("PioneerToolkit", "BpNoSubsystem", "Blueprints are not ready yet");
	if (!Blueprints->HasAuthority()) return NSLOCTEXT("PioneerToolkit", "BpHostOnly", "Only the host can load blueprints");

	const FString Dir = Blueprints->GetSessionBlueprintPath();
	TArray<FString> Files;
	// "*" and own check: on Windows "*.sbp" would also match .sbpcfg
	IFileManager::Get().FindFiles(Files, *FPaths::Combine(Dir, TEXT("*")), true, false);

	TArray<FString> LoadedNames;
	int32 Failed = 0;
	for (const FString& File : Files)
	{
		if (!FPaths::GetExtension(File).Equals(TEXT("sbp"), ESearchCase::IgnoreCase)) continue;
		const FString Name = FPaths::GetBaseFilename(File);
		if (Name.IsEmpty() || Blueprints->GetBlueprintDescriptorByNameString(Name)) continue;
		if (Blueprints->ReadBlueprintFromDisc(Name))
		{
			LoadedNames.Add(Name);
			UE_LOG(LogPioneerToolkit, Display, TEXT("Blueprints: loaded '%s'"), *Name);
		}
		else
		{
			++Failed;
			UE_LOG(LogPioneerToolkit, Warning, TEXT("Blueprints: could not read '%s' in %s"), *Name, *Dir);
		}
	}

	const int32 Loaded = LoadedNames.Num();
	if (Loaded > 0)
	{
		Blueprints->RefreshBlueprintsAndDescriptors();
		Blueprints->MarkRecordDataDirty();
		Blueprints->GenerateManifest();
		// tell an open build menu (Blueprints page) about them, the same call the game makes after saving in a designer
		for (const FString& Name : LoadedNames)
		{
			if (UFGBlueprintDescriptor* Desc = Blueprints->GetBlueprintDescriptorByNameString(Name))
			{
				Blueprints->NotifyBlueprintDescriptorUpdated(Desc);
			}
		}
	}

	if (Failed > 0)
	{
		return FText::Format(NSLOCTEXT("PioneerToolkit", "BpLoadedFailed", "{0} new loaded, {1} could not be read"), Loaded, Failed);
	}
	if (Loaded > 0)
	{
		return FText::Format(NSLOCTEXT("PioneerToolkit", "BpLoaded", "New blueprints loaded: {0}"), Loaded);
	}
	return NSLOCTEXT("PioneerToolkit", "BpNoneNew", "No new blueprints in the folder");
}
