// "Reload blueprints": the game reads the blueprint folder only when a world is loaded, so a .sbp file copied into
// the folder while playing shows up only after reloading the save. This loads every .sbp in the world's blueprint
// folder that the game does not know yet, with the game's own calls (the same order as the mods SBS and
// FactoryArchiveLive use): ReadBlueprintFromDisc per file, then RefreshBlueprintsAndDescriptors, MarkRecordDataDirty,
// GenerateManifest. Host / single player only: clients get blueprints from the host. Files are never written or deleted.
//
// Blueprints from another world (on request only, never automatic): the game keeps one blueprint folder per world
// (SaveGames/blueprints/<world>). "Take over" copies the files this world lacks (no overwrite) and loads them as above.
// Idea from looking at Aquila's CrossSaveBlueprints, which instead copies all folders into each other at every start.
// Sorting from another world: the game keeps its blueprint categories per world (save game), as "category records"
// (category -> sub category -> blueprint names). We remember them per world in Saved/PioneerToolkit_BlueprintCategories/
// (on start and when the pause menu opens; reading another .sav directly would mean decompressing and parsing the whole
// save). Applying: take this world's records (RebuildCategoryRecordsFromDescriptors), move names into the saved categories
// and hand them back the way the game's own Blueprints page does after editing: Server_SetCategoryRecordData on the
// player's remote call object, then put the blueprints into the category objects ourselves (the game only did part).
// Only names move; nothing is deleted. (Automatic sorting by name was tried and dropped, 16.12.2026: names are too varied.)

#include "PTSubsystem.h"
#include "PTCompat.h"
#include "PTGameAccess.h"
#include "PTLog.h"
#include "PTRemoteCallObject.h"

#include "FGBlueprintSubsystem.h"
#include "FGFactoryBlueprintTypes.h"
#include "FGGameState.h"
#include "FGPlayerController.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace
{
	using FCatRecords = TArray<FBlueprintCategoryRecord>;

	FString SortingDir()
	{
		return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("PioneerToolkit_BlueprintCategories"));
	}

	/** file name for a world: its session name with only safe characters */
	FString SortingFileFor(const FString& Session)
	{
		FString Safe;
		for (TCHAR C : Session) Safe.AppendChar(FChar::IsAlnum(C) || C == TEXT('-') || C == TEXT('_') || C == TEXT(' ') ? C : TEXT('_'));
		Safe.TrimStartAndEndInline();
		if (Safe.IsEmpty()) Safe = TEXT("world");
		return FPaths::Combine(SortingDir(), Safe + TEXT(".json"));
	}

	FString CurrentSession(const UObject* Ctx)
	{
		const UWorld* World = Ctx ? Ctx->GetWorld() : nullptr;
		const AFGGameState* GS = World ? World->GetGameState<AFGGameState>() : nullptr;
		return FPTGameAccess::GetSessionName(GS);
	}

	/** categories of a world as JSON (without "Undefined"); counts what is in it */
	TSharedRef<FJsonObject> RecordsToJson(const FCatRecords& Records, const FString& Session, int32& OutCats, int32& OutBlueprints)
	{
		TArray<TSharedPtr<FJsonValue>> Cats;
		OutBlueprints = 0;
		for (const FBlueprintCategoryRecord& Cat : Records)
		{
			if (Cat.IsUndefined) continue;
			TSharedRef<FJsonObject> CatObj = MakeShared<FJsonObject>();
			CatObj->SetStringField(TEXT("name"), Cat.CategoryName);
			CatObj->SetNumberField(TEXT("icon"), Cat.IconID);
			CatObj->SetNumberField(TEXT("priority"), Cat.MenuPriority);
			TArray<TSharedPtr<FJsonValue>> Subs;
			for (const FBlueprintSubCategoryRecord& Sub : Cat.SubCategoryRecords)
			{
				if (Sub.IsUndefined) continue;
				TSharedRef<FJsonObject> SubObj = MakeShared<FJsonObject>();
				SubObj->SetStringField(TEXT("name"), Sub.SubCategoryName);
				SubObj->SetNumberField(TEXT("priority"), Sub.MenuPriority);
				TArray<TSharedPtr<FJsonValue>> Names;
				for (const FString& N : Sub.BlueprintNames) { Names.Add(MakeShared<FJsonValueString>(N)); ++OutBlueprints; }
				SubObj->SetArrayField(TEXT("blueprints"), Names);
				Subs.Add(MakeShared<FJsonValueObject>(SubObj));
			}
			CatObj->SetArrayField(TEXT("subcategories"), Subs);
			Cats.Add(MakeShared<FJsonValueObject>(CatObj));
		}
		OutCats = Cats.Num();
		TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
		Root->SetNumberField(TEXT("version"), 2);
		Root->SetStringField(TEXT("world"), Session);
		Root->SetArrayField(TEXT("categories"), Cats);
		return Root;
	}

	/** counts of a saved file's categories (for the list) */
	void CountJson(const TSharedPtr<FJsonObject>& Root, int32& OutCats, int32& OutBlueprints)
	{
		OutCats = OutBlueprints = 0;
		const TArray<TSharedPtr<FJsonValue>>* Cats = nullptr;
		if (!Root.IsValid() || !Root->TryGetArrayField(TEXT("categories"), Cats)) return;
		for (const TSharedPtr<FJsonValue>& CatVal : *Cats)
		{
			const TSharedPtr<FJsonObject> CatObj = CatVal.IsValid() ? CatVal->AsObject() : nullptr;
			const TArray<TSharedPtr<FJsonValue>>* Subs = nullptr;
			if (!CatObj.IsValid()) continue;
			++OutCats;
			if (!CatObj->TryGetArrayField(TEXT("subcategories"), Subs)) continue;
			for (const TSharedPtr<FJsonValue>& SubVal : *Subs)
			{
				const TSharedPtr<FJsonObject> SubObj = SubVal.IsValid() ? SubVal->AsObject() : nullptr;
				const TArray<TSharedPtr<FJsonValue>>* Names = nullptr;
				if (SubObj.IsValid() && SubObj->TryGetArrayField(TEXT("blueprints"), Names)) OutBlueprints += Names->Num();
			}
		}
	}

	bool SameName(const FString& A, const FString& B) { return A.Equals(B, ESearchCase::IgnoreCase); }

	float NextPriority(const FCatRecords& Records)
	{
		float Max = 0.f;
		for (const FBlueprintCategoryRecord& Cat : Records) if (!Cat.IsUndefined && Cat.MenuPriority < 1.0e6f) Max = FMath::Max(Max, Cat.MenuPriority);
		return Max + 1.f;
	}

	float NextPriority(const FBlueprintCategoryRecord& Cat)
	{
		float Max = 0.f;
		for (const FBlueprintSubCategoryRecord& Sub : Cat.SubCategoryRecords) if (!Sub.IsUndefined && Sub.MenuPriority < 1.0e6f) Max = FMath::Max(Max, Sub.MenuPriority);
		return Max + 1.f;
	}

	/** Prio / Icon < 0: next free priority, no icon */
	int32 FindOrAddCategory(FCatRecords& Records, const FString& Name, int32 Icon, float Prio)
	{
		for (int32 i = 0; i < Records.Num(); ++i) if (!Records[i].IsUndefined && SameName(Records[i].CategoryName, Name)) return i;
		FBlueprintCategoryRecord Cat;
		Cat.CategoryName = Name;
		Cat.IconID = Icon;
		Cat.MenuPriority = Prio >= 0.f ? Prio : NextPriority(Records);
		Cat.IsUndefined = 0;
		return Records.Add(Cat);
	}

	/** Name empty: the category's first sub category, or a new one named like the category */
	FBlueprintSubCategoryRecord& FindOrAddSubCategory(FBlueprintCategoryRecord& Cat, FString Name, float Prio)
	{
		if (Name.IsEmpty())
		{
			FBlueprintSubCategoryRecord* First = nullptr;
			for (FBlueprintSubCategoryRecord& Sub : Cat.SubCategoryRecords)
			{
				if (!Sub.IsUndefined && (!First || Sub.MenuPriority < First->MenuPriority)) First = &Sub;
			}
			if (First) return *First;
			Name = Cat.CategoryName;
		}
		for (FBlueprintSubCategoryRecord& Sub : Cat.SubCategoryRecords) if (!Sub.IsUndefined && SameName(Sub.SubCategoryName, Name)) return Sub;
		FBlueprintSubCategoryRecord Sub;
		Sub.SubCategoryName = Name;
		Sub.MenuPriority = Prio >= 0.f ? Prio : NextPriority(Cat);
		Sub.IsUndefined = 0;
		return Cat.SubCategoryRecords[Cat.SubCategoryRecords.Add(Sub)];
	}

	void RemoveBlueprintName(FCatRecords& Records, const FString& Name)
	{
		for (FBlueprintCategoryRecord& Cat : Records)
			for (FBlueprintSubCategoryRecord& Sub : Cat.SubCategoryRecords)
				Sub.BlueprintNames.RemoveAll([&](const FString& N) { return SameName(N, Name); });
	}

	/** names of all blueprints of this world */
	TArray<FString> AllBlueprintNames(AFGBlueprintSubsystem* Blueprints)
	{
		TArray<UFGBlueprintDescriptor*> Descs;
		Blueprints->GetBlueprintDescriptors_Internal(Descs);
		TArray<FString> Names;
		for (UFGBlueprintDescriptor* Desc : Descs) if (Desc) Names.Add(Desc->GetBlueprintNameAsString());
		return Names;
	}

	/** blueprint names that sit in a real (not "Undefined") category */
	TSet<FString> SortedBlueprintNames(const FCatRecords& Records)
	{
		TSet<FString> Names;
		for (const FBlueprintCategoryRecord& Cat : Records)
		{
			if (Cat.IsUndefined) continue;
			for (const FBlueprintSubCategoryRecord& Sub : Cat.SubCategoryRecords)
			{
				if (Sub.IsUndefined) continue;
				for (const FString& N : Sub.BlueprintNames) Names.Add(N.ToLower());
			}
		}
		return Names;
	}

	/** The game creates the categories from the records, but only some blueprints moved into them (tested 16.12.2026):
	 *  put every blueprint named in a real category into that sub category's list ourselves (once the categories exist) */
	void PlaceDescriptorsFromRecords(AFGBlueprintSubsystem* Blueprints, const FCatRecords& Records)
	{
		if (!Blueprints || PTCompat::IsOff(EPTCompat::Blueprints)) return; // game update protection
		TArray<UFGBlueprintCategory*> AllCats;
		Blueprints->GetAllBlueprintCategories(AllCats);
		// sub categories are looked up inside their own category: names like "LB x8" exist in several
		auto FindSub = [&](const FString& CatName, const FString& SubName) -> UFGBlueprintSubCategory*
		{
			for (UFGBlueprintCategory* Cat : AllCats)
			{
				if (!Cat || Cat->mIsUndefined || !SameName(Cat->GetCategoryNameFromInstanceAsString(), CatName)) continue;
				for (UFGBlueprintSubCategory* Sub : Cat->mSubCategories)
				{
					if (Sub && !Sub->mIsUndefined && SameName(Sub->GetCategoryNameFromInstanceAsString(), SubName)) return Sub;
				}
			}
			return nullptr;
		};

		int32 Placed = 0, Already = 0, NoTarget = 0, Removed = 0;
		for (const FBlueprintCategoryRecord& CatRec : Records)
		{
			for (const FBlueprintSubCategoryRecord& SubRec : CatRec.SubCategoryRecords)
			{
				if (!CatRec.IsUndefined && SubRec.IsUndefined) continue;
				if (CatRec.IsUndefined && !SubRec.IsUndefined) continue;
				UFGBlueprintSubCategory* Target = CatRec.IsUndefined ? Blueprints->GetSubCategoryForUndefined() : FindSub(CatRec.CategoryName, SubRec.SubCategoryName);
				for (const FString& Name : SubRec.BlueprintNames)
				{
					UFGBlueprintDescriptor* Desc = Blueprints->GetBlueprintDescriptorByNameString(Name);
					if (!Desc) continue;
					if (!Target) { ++NoTarget; continue; }
					// out of every other list (also "Undefined"): one blueprint, one place
					for (UFGBlueprintCategory* Cat : AllCats)
					{
						if (!Cat) continue;
						for (UFGBlueprintSubCategory* Sub : Cat->mSubCategories)
						{
							if (Sub && Sub != Target) Removed += Sub->mBlueprintDescriptors.Remove(Desc);
						}
					}
					if (Target->mBlueprintDescriptors.Contains(Desc)) { ++Already; continue; }
					Target->mBlueprintDescriptors.Add(Desc);
					Blueprints->NotifyBlueprintDescriptorUpdated(Desc);
					++Placed;
				}
			}
		}
		UE_LOG(LogPioneerToolkit, Display, TEXT("Blueprints: placed %d, already in place %d, taken out of other lists %d, category not found %d"), Placed, Already, Removed, NoTarget);
	}

	/** hands the records to the game, like its Blueprints page does after editing */
	bool ApplyCategoryRecords(APTSubsystem* /*Self*/, AFGBlueprintSubsystem* Blueprints, const FCatRecords& InRecords)
	{
		// a blueprint in a real category is not also "Undefined" (older versions left such doubles)
		FCatRecords Records = InRecords;
		const TSet<FString> InReal = SortedBlueprintNames(Records);
		for (FBlueprintCategoryRecord& Cat : Records)
		{
			if (!Cat.IsUndefined) continue;
			for (FBlueprintSubCategoryRecord& Sub : Cat.SubCategoryRecords)
				Sub.BlueprintNames.RemoveAll([&](const FString& N) { return InReal.Contains(N.ToLower()); });
		}

		// host / single player: the first player controller is the local one
		UWorld* World = Blueprints->GetWorld();
		AFGPlayerController* PC = World ? Cast<AFGPlayerController>(World->GetFirstPlayerController()) : nullptr;
		UFGBlueprintRemoteCallObject* Rco = PC ? PC->GetRemoteCallObjectOfClass<UFGBlueprintRemoteCallObject>() : nullptr;
		if (!Rco)
		{
			UE_LOG(LogPioneerToolkit, Warning, TEXT("Blueprints: no remote call object, sorting not applied"));
			return false;
		}
		Rco->Server_SetCategoryRecordData(Records);
		Blueprints->MarkRecordDataDirty();
		// the game may build the category objects a frame later: place the blueprints then
		TWeakObjectPtr<AFGBlueprintSubsystem> WeakBlueprints = Blueprints;
		Blueprints->GetWorldTimerManager().SetTimerForNextTick([WeakBlueprints, Records]()
		{
			if (AFGBlueprintSubsystem* B = WeakBlueprints.Get()) PlaceDescriptorsFromRecords(B, Records);
		});
		return true;
	}

}

FText APTSubsystem::ReloadBlueprints()
{
	// joined client: the blueprint folder that counts is the host's; the game sends the loaded blueprints to everyone
	if (IsJoinedClient()) return SendAction(EPTAction::ReloadBlueprints, nullptr, 0, NSLOCTEXT("PioneerToolkit", "BpAskedHost", "The host loads the new blueprints from its blueprint folder"));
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
	ActionDone = Loaded;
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

void APTSubsystem::RememberBlueprintSorting()
{
	AFGBlueprintSubsystem* Blueprints = AFGBlueprintSubsystem::Get(GetWorld());
	const FString Session = CurrentSession(this);
	if (!Blueprints || Session.IsEmpty()) return;

	FCatRecords Records;
	Blueprints->RebuildCategoryRecordsFromDescriptors(Records);
	int32 Cats = 0, Count = 0;
	const TSharedRef<FJsonObject> Root = RecordsToJson(Records, Session, Cats, Count);
	if (Cats == 0) return; // nothing worth keeping; never overwrite a good file with an empty one

	FString Out;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Out);
	if (!FJsonSerializer::Serialize(Root, Writer)) return;
	const FString Path = SortingFileFor(Session);
	FString Old;
	if (FFileHelper::LoadFileToString(Old, *Path) && Old == Out) return; // unchanged
	IFileManager::Get().MakeDirectory(*SortingDir(), true);
	if (FFileHelper::SaveStringToFile(Out, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		UE_LOG(LogPioneerToolkit, Display, TEXT("Blueprints: categories of '%s' remembered (%d categories, %d blueprints)"), *Session, Cats, Count);
	}
}

TArray<FPTSavedSorting> APTSubsystem::ListSavedBlueprintSortings() const
{
	TArray<FPTSavedSorting> List;
	const FString Session = CurrentSession(this);
	auto FindWorld = [&List](const FString& World) -> FPTSavedSorting*
	{
		return List.FindByPredicate([&World](const FPTSavedSorting& E) { return E.World.Equals(World, ESearchCase::IgnoreCase); });
	};

	// 1) remembered categories
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *FPaths::Combine(SortingDir(), TEXT("*.json")), true, false);
	TArray<FString> Paths;
	for (const FString& F : Files) Paths.Add(FPaths::Combine(SortingDir(), F));
	for (const FString& Path : Paths)
	{
		FString Text;
		TSharedPtr<FJsonObject> Root;
		if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid()) continue;
		FPTSavedSorting Entry;
		Entry.File = Path;
		if (!Root->TryGetStringField(TEXT("world"), Entry.World) || Entry.World.IsEmpty()) Entry.World = FPaths::GetBaseFilename(Path);
		if (!Session.IsEmpty() && Entry.World.Equals(Session, ESearchCase::IgnoreCase)) continue; // this world itself
		Entry.Saved = IFileManager::Get().GetTimeStamp(*Path);
		CountJson(Root, Entry.Categories, Entry.Blueprints);
		if (Entry.Categories > 0 && !FindWorld(Entry.World)) List.Add(Entry);
	}

	// 2) the blueprint folders of all worlds (SaveGames/blueprints/<world>), the game keeps one per world
	AFGBlueprintSubsystem* Blueprints = AFGBlueprintSubsystem::Get(GetWorld());
	if (Blueprints)
	{
		FString Here = Blueprints->GetSessionBlueprintPath();
		FPaths::NormalizeDirectoryName(Here);
		const FString Root = FPaths::GetPath(Here);
		TSet<FString> HereNames;
		TArray<FString> HereFiles;
		IFileManager::Get().FindFiles(HereFiles, *FPaths::Combine(Here, TEXT("*")), true, false);
		for (const FString& F : HereFiles) if (FPaths::GetExtension(F).Equals(TEXT("sbp"), ESearchCase::IgnoreCase)) HereNames.Add(FPaths::GetBaseFilename(F).ToLower());

		TArray<FString> Dirs;
		IFileManager::Get().FindFiles(Dirs, *FPaths::Combine(Root, TEXT("*")), false, true);
		for (const FString& D : Dirs)
		{
			const FString Folder = FPaths::Combine(Root, D);
			if (FPaths::IsSamePath(Folder, Here) || (!Session.IsEmpty() && D.Equals(Session, ESearchCase::IgnoreCase))) continue;
			TArray<FString> There;
			IFileManager::Get().FindFiles(There, *FPaths::Combine(Folder, TEXT("*")), true, false);
			int32 Count = 0, New = 0;
			for (const FString& F : There)
			{
				if (!FPaths::GetExtension(F).Equals(TEXT("sbp"), ESearchCase::IgnoreCase)) continue;
				++Count;
				if (!HereNames.Contains(FPaths::GetBaseFilename(F).ToLower())) ++New;
			}
			if (Count == 0) continue;
			FPTSavedSorting* Entry = FindWorld(D);
			if (!Entry)
			{
				Entry = &List.AddDefaulted_GetRef();
				Entry->World = D;
				Entry->Saved = IFileManager::Get().GetTimeStamp(*Folder);
			}
			Entry->Folder = Folder;
			Entry->NewBlueprints = New;
			if (Entry->Blueprints == 0) Entry->Blueprints = Count;
		}
	}

	List.Sort([](const FPTSavedSorting& A, const FPTSavedSorting& B) { return A.Saved > B.Saved; });
	return List;
}

FText APTSubsystem::ImportFromWorld(const FPTSavedSorting& Source)
{
	AFGBlueprintSubsystem* Blueprints = AFGBlueprintSubsystem::Get(GetWorld());
	if (!Blueprints) return NSLOCTEXT("PioneerToolkit", "BpNoSubsystem", "Blueprints are not ready yet");
	if (!Blueprints->HasAuthority()) return NSLOCTEXT("PioneerToolkit", "BpHostOnlyImport", "Only the host can take over blueprints");

	// 1) copy the blueprint files this world does not have (.sbp and its .sbpcfg); existing names are never overwritten
	int32 Copied = 0;
	if (!Source.Folder.IsEmpty())
	{
		const FString Here = Blueprints->GetSessionBlueprintPath();
		IFileManager::Get().MakeDirectory(*Here, true);
		TArray<FString> There;
		IFileManager::Get().FindFiles(There, *FPaths::Combine(Source.Folder, TEXT("*")), true, false);
		for (const FString& F : There)
		{
			if (!FPaths::GetExtension(F).Equals(TEXT("sbp"), ESearchCase::IgnoreCase)) continue;
			const FString Name = FPaths::GetBaseFilename(F);
			const FString Dest = FPaths::Combine(Here, Name + TEXT(".sbp"));
			if (FPaths::FileExists(Dest) || Blueprints->GetBlueprintDescriptorByNameString(Name)) continue;
			if (IFileManager::Get().Copy(*Dest, *FPaths::Combine(Source.Folder, F), false) != COPY_OK)
			{
				UE_LOG(LogPioneerToolkit, Warning, TEXT("Blueprints: could not copy '%s' from %s"), *Name, *Source.Folder);
				continue;
			}
			const FString Cfg = FPaths::Combine(Source.Folder, Name + TEXT(".sbpcfg"));
			const FString CfgDest = FPaths::Combine(Here, Name + TEXT(".sbpcfg"));
			if (FPaths::FileExists(Cfg) && !FPaths::FileExists(CfgDest)) IFileManager::Get().Copy(*CfgDest, *Cfg, false);
			++Copied;
		}
		UE_LOG(LogPioneerToolkit, Display, TEXT("Blueprints: %d blueprint files copied from '%s'"), Copied, *Source.World);
	}

	// 2) load them
	if (Copied > 0) ReloadBlueprints();

	// 3) categories, if that world's were remembered
	int32 Moved = 0, NewCats = 0;
	if (!Source.File.IsEmpty())
	{
		const FText Error = ApplySavedBlueprintSorting(Source.File, Moved, NewCats);
		if (!Error.IsEmpty()) return Copied > 0 ? FText::Format(NSLOCTEXT("PioneerToolkit", "BpImportCatsFailed", "{0} blueprints taken over, categories: {1}"), Copied, Error) : Error;
	}
	if (Copied == 0 && Moved == 0 && NewCats == 0) return NSLOCTEXT("PioneerToolkit", "BpImportNothing", "Nothing to take over: this world already has all of them");
	return FText::Format(NSLOCTEXT("PioneerToolkit", "BpImported", "Taken over: {0} blueprints, {1} sorted, {2} new categories"), Copied, Moved, NewCats);
}

FText APTSubsystem::ApplySavedBlueprintSorting(const FString& File, int32& OutMoved, int32& OutNewCats)
{
	OutMoved = 0;
	OutNewCats = 0;
	AFGBlueprintSubsystem* Blueprints = AFGBlueprintSubsystem::Get(GetWorld());
	if (!Blueprints) return NSLOCTEXT("PioneerToolkit", "BpNoSubsystem", "Blueprints are not ready yet");
	if (!Blueprints->HasAuthority()) return NSLOCTEXT("PioneerToolkit", "BpHostOnlyImport", "Only the host can take over blueprints");

	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *File)) return NSLOCTEXT("PioneerToolkit", "BpSavedBroken", "The saved file could not be read");
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid()) return NSLOCTEXT("PioneerToolkit", "BpSavedBroken", "The saved file could not be read");

	RememberBlueprintSorting(); // this world as it was, in case the result is not wanted
	FCatRecords Records;
	Blueprints->RebuildCategoryRecordsFromDescriptors(Records);
	TSet<FString> Here;
	for (const FString& N : AllBlueprintNames(Blueprints)) Here.Add(N.ToLower());

	int32 Moved = 0;
	int32 NewCats = 0;
	const TArray<TSharedPtr<FJsonValue>>* Cats = nullptr;
	if (Root->TryGetArrayField(TEXT("categories"), Cats))
	{
		for (const TSharedPtr<FJsonValue>& CatVal : *Cats)
		{
			const TSharedPtr<FJsonObject> CatObj = CatVal.IsValid() ? CatVal->AsObject() : nullptr;
			FString CatName;
			if (!CatObj.IsValid() || !CatObj->TryGetStringField(TEXT("name"), CatName) || CatName.IsEmpty()) continue;
			double Icon = -1.0, Prio = -1.0;
			CatObj->TryGetNumberField(TEXT("icon"), Icon);
			CatObj->TryGetNumberField(TEXT("priority"), Prio);
			const int32 Before = Records.Num();
			const int32 CatIndex = FindOrAddCategory(Records, CatName, (int32)Icon, (float)Prio);
			if (Records.Num() > Before) ++NewCats;

			const TArray<TSharedPtr<FJsonValue>>* Subs = nullptr;
			if (!CatObj->TryGetArrayField(TEXT("subcategories"), Subs)) continue;
			for (const TSharedPtr<FJsonValue>& SubVal : *Subs)
			{
				const TSharedPtr<FJsonObject> SubObj = SubVal.IsValid() ? SubVal->AsObject() : nullptr;
				FString SubName;
				if (!SubObj.IsValid() || !SubObj->TryGetStringField(TEXT("name"), SubName) || SubName.IsEmpty()) continue;
				double SubPrio = -1.0;
				SubObj->TryGetNumberField(TEXT("priority"), SubPrio);
				FindOrAddSubCategory(Records[CatIndex], SubName, (float)SubPrio);

				const TArray<TSharedPtr<FJsonValue>>* Names = nullptr;
				if (!SubObj->TryGetArrayField(TEXT("blueprints"), Names)) continue;
				for (const TSharedPtr<FJsonValue>& NameVal : *Names)
				{
					const FString Name = NameVal.IsValid() ? NameVal->AsString() : FString();
					if (Name.IsEmpty() || !Here.Contains(Name.ToLower())) continue; // not in this world
					RemoveBlueprintName(Records, Name);
					// look the sub category up again: the array may have grown
					FindOrAddSubCategory(Records[CatIndex], SubName, (float)SubPrio).BlueprintNames.Add(Name);
					++Moved;
				}
			}
		}
	}

	if (Moved == 0 && NewCats == 0) return FText::GetEmpty();
	if (!ApplyCategoryRecords(this, Blueprints, Records)) return NSLOCTEXT("PioneerToolkit", "BpSortFailed", "Sorting failed, see FactoryGame.log");
	UE_LOG(LogPioneerToolkit, Display, TEXT("Blueprints: saved sorting applied (%d blueprints moved, %d new categories)"), Moved, NewCats);
	OutMoved = Moved;
	OutNewCats = NewCats;
	return FText::GetEmpty();
}
