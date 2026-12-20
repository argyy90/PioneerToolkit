// Settings profiles (Settings page, 2.0.1): named sets of settings the player switches between.
// PioneerToolkit.json stays as it was and keeps the settings in use; the profiles are in Saved/PioneerToolkit_Profiles.json.
// A profile holds the same JSON as PioneerToolkit.json (FPTSettings::ToJson) without the fields that belong to this PC
// (IsMachineKey: language, key bindings, saved colors, ...), so new settings end up in the profiles without changes here.
// A profile is only written when the player clicks Save (alex, 20.12.2026): switching applies the other profile, changes
// that were not saved are dropped (APTSubsystem::SwitchSettingsProfile, PTProfiles.cpp). IsModified shows "*" for them.

#pragma once

#include "CoreMinimal.h"

struct FPTSettings;

namespace PTProfiles
{
	constexpr int32 MaxProfiles = 10;
	constexpr int32 MaxNameLength = 24;

	enum class EResult : uint8
	{
		Ok,
		NameEmpty,
		NameUsed,
		TooMany,
		LastOne,    // the last profile can not be deleted
		FileLocked, // the profile file could not be read: nothing is written this session
		NotFound
	};

	/** reads the file on first use; without profiles, "Default" is made from the settings in use (Own = FPTSettings::GetOwn) */
	void EnsureLoaded(const FPTSettings& Own);
	int32 Num();
	FString GetName(int32 Index);
	/** -1 = none */
	int32 GetActive();
	bool IsFileLocked();

	/** a field of PioneerToolkit.json that is not part of a profile (it stays as it is when switching) */
	bool IsMachineKey(const FString& Key);

	/** Save button: stores the settings in use in the active profile */
	EResult StoreActive(const FPTSettings& Own);
	/** the settings in use differ from the saved active profile (checked again only after a settings Save or a profile change) */
	bool IsModified(const FPTSettings& Settings);
	/** the settings the profile gives: Own with the profile's fields; a field the profile does not have (older profile) = default */
	bool Build(int32 Index, const FPTSettings& Own, FPTSettings& Out);
	void SetActive(int32 Index);

	/** new profile from the settings in use; it becomes the active one (the one active before keeps what it had saved) */
	EResult Add(const FString& Name, const FPTSettings& Own);
	EResult Rename(int32 Index, const FString& Name);
	/** removes the profile (not the last one); the active one: no profile is active afterwards */
	EResult Remove(int32 Index);

	/** cleaned name: trimmed, at most MaxNameLength characters */
	FString CleanName(const FString& Name);
}
