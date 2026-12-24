// Settings profiles: the file Saved/PioneerToolkit_Profiles.json and switching (see PTProfiles.h).
#include "PTProfiles.h"
#include "PTSettings.h"
#include "PTSafeFile.h"
#include "PTSubsystem.h"
#include "PTPerf.h"
#include "PTLog.h"
#include "UI/SPTIrisBuddy.h"

#include "Dom/JsonObject.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Policies/CondensedJsonPrintPolicy.h"

namespace PTProfiles
{
	struct FProfile
	{
		FString Name;
		TSharedPtr<FJsonObject> Data; // FPTSettings::ToJson without the machine fields
		FProfile() = default;
		FProfile(const FString& InName, const TSharedPtr<FJsonObject>& InData) : Name(InName), Data(InData) {}
	};

	static TArray<FProfile> GProfiles;
	static int32 GActive = -1;
	static bool GLoaded = false;
	static bool GFileLocked = false;
	static uint32 GProfilesRevision = 0; // counts up with every change of the profiles (IsModified)

	static FString FilePath()
	{
		return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("PioneerToolkit_Profiles.json"));
	}

	bool IsMachineKey(const FString& Key)
	{
		// key bindings (menuKey, flyKey, statsKey, ... also future ones): muscle memory, the same in every profile
		if (Key.EndsWith(TEXT("Key"), ESearchCase::CaseSensitive)) return true;
		static const TSet<FString> Keys = {
			TEXT("language"),          // menu language
			TEXT("customColors"),      // saved colors of the color picker (the menu color itself is part of a profile)
			TEXT("lastTab"),           // the page the menu opens with
			TEXT("menuLayout"),        // window, ring or edge bar: switching a profile must not turn the menu into another one
			TEXT("menuEdgeRight"),
			TEXT("menuEdgeCollapsed"),
			TEXT("menuTheme"),
			TEXT("flyEnabled"),        // flying right now: a state, switching must not drop the player out of the sky
			TEXT("irisUnlocked"),      // found the rose: once found, always found
			TEXT("roseOnStart"),
			TEXT("christmasOff"),
			TEXT("clientPermissions"), // admin panel of the host: not a personal choice
			TEXT("activityLog"),       // activity log of the host: not a personal choice
			TEXT("activityLogBuild"),
			TEXT("activityLogMax"),
			TEXT("allNodesPure"),      // only for older versions of the toolkit (allNodesPurity is the real one)
			TEXT("toggleUsage"),       // how often each switch was used (favorites): counted across all profiles
		};
		return Keys.Contains(Key);
	}

	static TSharedRef<FJsonObject> Capture(const FPTSettings& Own)
	{
		const TSharedRef<FJsonObject> All = Own.ToJson();
		TSharedRef<FJsonObject> Data = MakeShared<FJsonObject>();
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Field : All->Values)
		{
			if (!IsMachineKey(Field.Key)) Data->SetField(Field.Key, Field.Value);
		}
		return Data;
	}

	static void SaveFile()
	{
		++GProfilesRevision;
		if (GFileLocked) return;
		TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
		Root->SetNumberField(TEXT("version"), 1);
		Root->SetStringField(TEXT("active"), GProfiles.IsValidIndex(GActive) ? GProfiles[GActive].Name : FString());
		TArray<TSharedPtr<FJsonValue>> List;
		for (const FProfile& P : GProfiles)
		{
			TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetStringField(TEXT("name"), P.Name);
			O->SetObjectField(TEXT("settings"), P.Data.IsValid() ? P.Data : TSharedPtr<FJsonObject>(MakeShared<FJsonObject>()));
			List.Add(MakeShared<FJsonValueObject>(O));
		}
		Root->SetArrayField(TEXT("profiles"), List);
		FString Out;
		const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Out);
		FJsonSerializer::Serialize(Root, Writer);
		PTSafeFile::SaveText(FilePath(), Out);
	}

	static int32 FindName(const FString& Name)
	{
		for (int32 i = 0; i < GProfiles.Num(); ++i) if (GProfiles[i].Name.Equals(Name, ESearchCase::IgnoreCase)) return i;
		return INDEX_NONE;
	}

	FString CleanName(const FString& Name)
	{
		FString Clean = Name.TrimStartAndEnd().Replace(TEXT("\n"), TEXT(" ")).Replace(TEXT("\r"), TEXT(" ")).Replace(TEXT("\t"), TEXT(" "));
		if (Clean.Len() > MaxNameLength) Clean = Clean.Left(MaxNameLength).TrimEnd();
		return Clean;
	}

	void EnsureLoaded(const FPTSettings& Own)
	{
		if (GLoaded) return;
		GLoaded = true;
		GProfiles.Reset();
		GActive = -1;
		TSharedPtr<FJsonObject> Root;
		const PTSafeFile::EResult Loaded = PTSafeFile::LoadJsonObject(FilePath(), Root);
		if (Loaded == PTSafeFile::EResult::Unreadable)
		{
			GFileLocked = true;
			UE_LOG(LogPioneerToolkit, Warning, TEXT("Profiles: PioneerToolkit_Profiles.json could not be read, profiles are off until the next start"));
			return;
		}
		if (Loaded == PTSafeFile::EResult::Ok && Root.IsValid())
		{
			const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
			if (Root->TryGetArrayField(TEXT("profiles"), List) && List)
			{
				for (const TSharedPtr<FJsonValue>& V : *List)
				{
					const TSharedPtr<FJsonObject> O = V.IsValid() ? V->AsObject() : nullptr;
					if (!O.IsValid()) continue;
					FString Name;
					O->TryGetStringField(TEXT("name"), Name);
					FProfile P;
					P.Name = CleanName(Name);
					const TSharedPtr<FJsonObject>* Data = nullptr;
					if (P.Name.IsEmpty() || FindName(P.Name) != INDEX_NONE || !O->TryGetObjectField(TEXT("settings"), Data) || !Data || !Data->IsValid()) continue;
					P.Data = *Data;
					GProfiles.Add(P);
					if (GProfiles.Num() >= MaxProfiles) break;
				}
			}
			FString ActiveName;
			if (Root->TryGetStringField(TEXT("active"), ActiveName)) GActive = FindName(ActiveName);
		}
		if (GProfiles.Num() == 0)
		{
			// first start with profiles (or a broken file, kept as .broken copy): the settings in use become "Default"
			GProfiles.Add(FProfile(TEXT("Default"), Capture(Own)));
			GActive = 0;
			SaveFile();
		}
		UE_LOG(LogPioneerToolkit, Display, TEXT("Profiles: %d, active \"%s\""), GProfiles.Num(), GProfiles.IsValidIndex(GActive) ? *GProfiles[GActive].Name : TEXT("-"));
	}

	int32 Num() { return GProfiles.Num(); }
	FString GetName(int32 Index) { return GProfiles.IsValidIndex(Index) ? GProfiles[Index].Name : FString(); }
	int32 GetActive() { return GActive; }
	bool IsFileLocked() { return GFileLocked; }

	EResult StoreActive(const FPTSettings& Own)
	{
		if (GFileLocked) return EResult::FileLocked;
		if (!GProfiles.IsValidIndex(GActive)) return EResult::NotFound;
		GProfiles[GActive].Data = Capture(Own);
		SaveFile();
		return EResult::Ok;
	}

	static FString ToText(const TSharedRef<FJsonObject>& Object)
	{
		FString Out;
		const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out);
		FJsonSerializer::Serialize(Object, Writer);
		return Out;
	}

	bool IsModified(const FPTSettings& Settings)
	{
		static uint32 CheckedSettings = MAX_uint32;
		static uint32 CheckedProfiles = MAX_uint32;
		static bool bModified = false;
		if (CheckedSettings == FPTSettings::GetRevision() && CheckedProfiles == GProfilesRevision) return bModified;
		CheckedSettings = FPTSettings::GetRevision();
		CheckedProfiles = GProfilesRevision;
		// both through the same steps (profile -> settings -> JSON), so fields an older profile does not have count as default
		const FPTSettings Own = Settings.GetOwn();
		FPTSettings Saved;
		bModified = Build(GActive, Own, Saved) && ToText(Capture(Saved)) != ToText(Capture(Own));
		return bModified;
	}

	bool Build(int32 Index, const FPTSettings& Own, FPTSettings& Out)
	{
		if (!GProfiles.IsValidIndex(Index) || !GProfiles[Index].Data.IsValid()) return false;
		// every field: the default, the machine fields from the settings in use, the rest from the profile
		FPTSettings Defaults;
		Defaults.SetDefaults();
		const TSharedRef<FJsonObject> Merged = Defaults.ToJson();
		const TSharedRef<FJsonObject> Current = Own.ToJson();
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Field : Current->Values)
		{
			if (IsMachineKey(Field.Key)) Merged->SetField(Field.Key, Field.Value);
		}
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Field : GProfiles[Index].Data->Values)
		{
			if (!IsMachineKey(Field.Key)) Merged->SetField(Field.Key, Field.Value);
		}
		// a profile from before the one "Hoverpack" switch: without the default FromJson moves its two old switches over
		const TSharedPtr<FJsonObject>& Data = GProfiles[Index].Data;
		if (!Data->HasField(TEXT("hoverpack")) && (Data->HasField(TEXT("hoverpackRange")) || Data->HasField(TEXT("hoverpackNoDrift")))) Merged->RemoveField(TEXT("hoverpack"));
		Out = Own; // what is not in the JSON (session values) stays
		Out.FromJson(Merged);
		return true;
	}

	void SetActive(int32 Index)
	{
		GActive = GProfiles.IsValidIndex(Index) ? Index : -1;
		SaveFile();
	}

	EResult Add(const FString& Name, const FPTSettings& Own)
	{
		if (GFileLocked) return EResult::FileLocked;
		const FString Clean = CleanName(Name);
		if (Clean.IsEmpty()) return EResult::NameEmpty;
		if (FindName(Clean) != INDEX_NONE) return EResult::NameUsed;
		if (GProfiles.Num() >= MaxProfiles) return EResult::TooMany;
		GActive = GProfiles.Add(FProfile(Clean, Capture(Own)));
		SaveFile();
		return EResult::Ok;
	}

	EResult Rename(int32 Index, const FString& Name)
	{
		if (GFileLocked) return EResult::FileLocked;
		if (!GProfiles.IsValidIndex(Index)) return EResult::NotFound;
		const FString Clean = CleanName(Name);
		if (Clean.IsEmpty()) return EResult::NameEmpty;
		const int32 Same = FindName(Clean);
		if (Same != INDEX_NONE && Same != Index) return EResult::NameUsed;
		GProfiles[Index].Name = Clean;
		SaveFile();
		return EResult::Ok;
	}

	EResult Remove(int32 Index)
	{
		if (GFileLocked) return EResult::FileLocked;
		if (!GProfiles.IsValidIndex(Index)) return EResult::NotFound;
		if (GProfiles.Num() <= 1) return EResult::LastOne;
		GProfiles.RemoveAt(Index);
		++GProfilesRevision;
		if (GActive == Index) GActive = -1;
		else if (GActive > Index) --GActive;
		SaveFile();
		return EResult::Ok;
	}
}

// ---------------------------------------------------------------- APTSubsystem: switching

bool APTSubsystem::SwitchSettingsProfile(int32 Index)
{
	if (bDedicatedServer) return false;
	const FPTSettings Own = Settings.GetOwn();
	PTProfiles::EnsureLoaded(Own);
	if (PTProfiles::IsFileLocked() || Index == PTProfiles::GetActive()) return false;
	FPTSettings Target;
	if (!PTProfiles::Build(Index, Own, Target)) return false;
	PTProfiles::SetActive(Index); // changes that were not saved (Save button) are dropped
	UE_LOG(LogPioneerToolkit, Display, TEXT("Profiles: switching to \"%s\""), *PTProfiles::GetName(Index));
	ApplySettings(Target);
	return true;
}

uint8 APTSubsystem::AddSettingsProfile(const FString& Name)
{
	const FPTSettings Own = Settings.GetOwn();
	PTProfiles::EnsureLoaded(Own);
	return (uint8)PTProfiles::Add(Name, Own);
}

uint8 APTSubsystem::DeleteSettingsProfile()
{
	const FPTSettings Own = Settings.GetOwn();
	PTProfiles::EnsureLoaded(Own);
	const int32 Active = PTProfiles::GetActive();
	const PTProfiles::EResult Result = PTProfiles::Remove(Active);
	// the deleted profile was the active one: go on with the first one
	if (Result == PTProfiles::EResult::Ok && Active >= 0) SwitchSettingsProfile(0);
	return (uint8)Result;
}

void APTSubsystem::ApplySettings(const FPTSettings& Target)
{
	FPTSettings::FBatchSave Batch(Settings); // the setters below save: the file is written once at the end
	const FPTSettings Old = Settings;
	const bool bClient = IsJoinedClient();

	// the target, but every field that needs more than its new value still at the old one: the setters below switch those
	// exactly like a click in the menu (they see the change, apply it, ask the server, respect the admin panel)
	FPTSettings Next = Target;
	Next.OwnWorldValues = Old.OwnWorldValues;
#define PT_KEEP(Field) Next.Field = Old.Field
	PT_KEEP(bNoCost); PT_KEEP(bNoPower); PT_KEEP(bNoFuel); PT_KEEP(bTimeOfDayPaused); PT_KEEP(GameSpeed); PT_KEEP(ForcedWeather);
	PT_KEEP(bNoResearchTime); PT_KEEP(HardDriveTime);
	PT_KEEP(bGod); PT_KEEP(bNoFallDamage); PT_KEEP(bNoRadiation); PT_KEEP(bNoAmmo); PT_KEEP(bOneHitKill); PT_KEEP(bHoverpack);
	PT_KEEP(bMassUpgradeTool); PT_KEEP(bNoFog); PT_KEEP(bFastBuildMenuSearch); PT_KEEP(bOwnChat); PT_KEEP(bOwnNotices);
	PT_KEEP(bBlockTeleportRequests); PT_KEEP(bIrisInGame);
#undef PT_KEEP
	// world settings (factory, build limits, vehicles, node purity): they change the world for everyone
	FPTWorldSettings::From(Old).To(Next);
	Settings = Next;

	if (bClient)
	{
		// joined a multiplayer game: the world belongs to the server. The profile's world values become the player's own
		// (kept in the file, used in single player), the server's stay in use; nothing is asked from the server
		Settings.bNoCost = Target.bNoCost;
		Settings.bNoPower = Target.bNoPower;
		Settings.bNoFuel = Target.bNoFuel;
		Settings.bTimeOfDayPaused = Target.bTimeOfDayPaused;
		Settings.GameSpeed = Target.GameSpeed;
		Settings.ForcedWeather = Target.ForcedWeather;
		Settings.bNoResearchTime = Target.bNoResearchTime;
		Settings.HardDriveTime = Target.HardDriveTime;
		Settings.OwnWorldValues = FPTWorldSettings::From(Target);
	}
	else
	{
		if (Target.bNoCost != Old.bNoCost) SetNoCost(Target.bNoCost);
		if (Target.bNoPower != Old.bNoPower) SetNoPower(Target.bNoPower);
		if (Target.bNoFuel != Old.bNoFuel) SetNoFuel(Target.bNoFuel);
		if (Target.bTimeOfDayPaused != Old.bTimeOfDayPaused) SetTimeOfDayPaused(Target.bTimeOfDayPaused);
		if (Target.GameSpeed != Old.GameSpeed) SetGameSpeed(Target.GameSpeed);
		if (Target.ForcedWeather != Old.ForcedWeather) SetForcedWeather(Target.ForcedWeather);
		if (Target.bNoResearchTime != Old.bNoResearchTime || Target.HardDriveTime != Old.HardDriveTime)
		{
			Settings.bNoResearchTime = Target.bNoResearchTime;
			Settings.HardDriveTime = Target.HardDriveTime; // also "game default" (< 0), which SetHardDriveTime can not set
			Settings.Save();
			ApplyResearchTimes();
		}
		if (Target.bSinkEverything != Old.bSinkEverything) SetSinkEverything(Target.bSinkEverything);
		if (Target.bTrashEverything != Old.bTrashEverything) SetTrashEverything(Target.bTrashEverything);
		bool bLengthChanged = Target.bBeltLengthUnlimited != Old.bBeltLengthUnlimited;
		for (int32 i = 0; i < (int32)UE_ARRAY_COUNT(Target.bLengthType); ++i) bLengthChanged |= Target.bLengthType[i] != Old.bLengthType[i];
		if (bLengthChanged)
		{
			Settings.bBeltLengthUnlimited = Target.bBeltLengthUnlimited;
			for (int32 i = 0; i < (int32)UE_ARRAY_COUNT(Target.bLengthType); ++i) Settings.bLengthType[i] = Target.bLengthType[i];
			Settings.Save();
			ApplyBeltLength();
			if (IsLengthTypeOn(4)) MarkCheck(PathSplitCheckFrame); // long vehicle paths that are already there
			if (IsLengthTypeOn(5)) MarkCheck(TrackSplitCheckFrame); // long railway pieces that are already there
		}
		if (Target.bStubbyLifts != Old.bStubbyLifts) SetStubbyLifts(Target.bStubbyLifts);
		const bool bTierChanged = Target.DepotUploadTier != Old.DepotUploadTier;
		Settings.DepotUploadTier = Target.DepotUploadTier;
		if (Target.bDepotUploadFast != Old.bDepotUploadFast) SetDepotUploadFast(Target.bDepotUploadFast);
		else if (bTierChanged && Settings.bDepotUploadFast) ApplyDepotUpload();
		if (Target.bVehicleCurveFullSpeed != Old.bVehicleCurveFullSpeed || Target.bVehicleSlopeFullSpeed != Old.bVehicleSlopeFullSpeed
			|| Target.bTrainCurveFullSpeed != Old.bTrainCurveFullSpeed || Target.bTrainSlopeFullSpeed != Old.bTrainSlopeFullSpeed)
		{
			Settings.bVehicleCurveFullSpeed = Target.bVehicleCurveFullSpeed;
			Settings.bVehicleSlopeFullSpeed = Target.bVehicleSlopeFullSpeed;
			Settings.bTrainCurveFullSpeed = Target.bTrainCurveFullSpeed;
			Settings.bTrainSlopeFullSpeed = Target.bTrainSlopeFullSpeed;
			Settings.Save();
			ApplyVehicleSpeed();
		}
		if (Target.AllNodesPurity != Old.AllNodesPurity)
		{
			if (Target.AllNodesPurity >= 0) SetAllNodesPurity(Target.AllNodesPurity, true);
			else SetAllNodesPurity(Old.AllNodesPurity, false);
		}
		if (Target.bNodeUpgradeEnabled != Old.bNodeUpgradeEnabled) SetNodeUpgradeEnabled(Target.bNodeUpgradeEnabled);
		if (Target.bInfButtons != Old.bInfButtons) SetInfButtons(Target.bInfButtons);
		if (Target.bUnlockButtons != Old.bUnlockButtons) SetUnlockButtons(Target.bUnlockButtons);
		if (Target.bTrainStationsRun != Old.bTrainStationsRun) SetTrainStationsRun(Target.bTrainStationsRun);
		PushServerState();
	}

	// the player's own cheats (as a client the setters ask the server, the admin panel can block them)
	if (Target.bGod != Old.bGod) SetGod(Target.bGod);
	if (Target.bNoFallDamage != Old.bNoFallDamage) SetNoFallDamage(Target.bNoFallDamage);
	if (Target.bNoRadiation != Old.bNoRadiation) SetNoRadiation(Target.bNoRadiation);
	if (Target.bNoAmmo != Old.bNoAmmo) SetNoAmmo(Target.bNoAmmo);
	if (Target.bOneHitKill != Old.bOneHitKill) SetOneHitKill(Target.bOneHitKill);
	if (Target.bHoverpack != Old.bHoverpack) SetHoverpack(Target.bHoverpack);
	else if (Target.Hoverpack != Old.Hoverpack) ApplyHoverpack();
	if (Target.bMassUpgradeTool != Old.bMassUpgradeTool) SetMassUpgradeTool(Target.bMassUpgradeTool);
	// blocked right now (admin panel of the host, game update protection): off, but the profile keeps them on
	for (bool FPTSettings::* Field : PTHeld::Fields)
	{
		if (Target.*Field && !(Settings.*Field)) PTHeld::Set(Settings, Field, true);
	}
	if (IsFlying()) ApplyFlySpeed(); // fly speeds and the active one came with the profile

	// screen and menu
	if (Target.bNoFog != Old.bNoFog) SetNoFog(Target.bNoFog);
	if (Target.bFastBuildMenuSearch != Old.bFastBuildMenuSearch) SetFastBuildMenuSearch(Target.bFastBuildMenuSearch);
	if (Target.bOwnChat != Old.bOwnChat) SetOwnChat(Target.bOwnChat);
	if (Target.bOwnNotices != Old.bOwnNotices) SetOwnNotices(Target.bOwnNotices);
	if (Target.bBlockTeleportRequests != Old.bBlockTeleportRequests) SetBlockTeleportRequests(Target.bBlockTeleportRequests);
	if (Target.bPerfBarOn && !Old.bPerfBarOn) PTPerf::GResetRequested = true; // like the switch on the Settings page
	if (Target.bShowResourcesOnMap != Old.bShowResourcesOnMap || Target.HiddenResources != Old.HiddenResources
		|| Target.bResPurity[0] != Old.bResPurity[0] || Target.bResPurity[1] != Old.bResPurity[1] || Target.bResPurity[2] != Old.bResPurity[2])
	{
		ApplyResourceReveal();
	}
	if (Target.bShowCollectibles && !Old.bShowCollectibles) CollectibleTimer = 0.f; // scan right away

	// Iris: switching her on in a profile does not unlock her (that is the rose's job)
	if (Target.bIrisInGame != Old.bIrisInGame)
	{
		if (Settings.bIrisUnlocked) SetIrisInGame(Target.bIrisInGame);
		else Settings.bIrisInGame = Target.bIrisInGame;
	}
	if (Target.IrisPlayerModel != Old.IrisPlayerModel || Target.bIrisPioneerMask != Old.bIrisPioneerMask || Target.IrisWings != Old.IrisWings
		|| Target.bHideGasMask != Old.bHideGasMask || Target.bHideBackEquipment != Old.bHideBackEquipment || Target.bHideLegEquipment != Old.bHideLegEquipment)
	{
		ApplyPlayerModel();
	}
	if (Target.IrisPos != Old.IrisPos && IrisBuddy.IsValid()) IrisBuddy->SetSpot(Settings.IrisPos);
	if (Target.InspectPos != Old.InspectPos) SyncInspectPos();

	// favorites, bars, menu: the bars read their settings themselves; the menu is built again next frame (colors, sliders)
	SyncListWidgets();
	bMenuRebuildPending = true;
	Settings.Save();
}
