// Creature kinds for the health bar filter: names and icons from the game's creature descriptors.

#include "PTSubsystem.h"
#include "PTLog.h"

#include "Creature/FGCreature.h"
#include "Creature/Enemy/FGCrabHatcher.h"
#include "Creature/FGCreatureDescriptor.h"
#include "EngineUtils.h"
#include "FGGameState.h"
#include "FGGameUserSettings.h"
#include "Settings/FGAdvancedGameSettings.h"
#include "UObject/UObjectIterator.h"

namespace
{
	/** ids of the game's own settings (from its setting assets US_CreatureHostilityMode and US_DisableArachnidCreatures) */
	const TCHAR* const CreatureHostilityId = TEXT("FG.PlayerRules.CreatureHostilityMode");
	const TCHAR* const DisableArachnidsId = TEXT("FG.GameRules.DisableArachnidCreatures");

	/** "Char_SpaceGiraffe_C" -> "Space Giraffe" when the game has no name for it */
	FText NameFromClass(const UClass* Class)
	{
		FString Name = Class->GetName();
		Name.RemoveFromEnd(TEXT("_C"));
		for (const TCHAR* Prefix : { TEXT("Char_"), TEXT("BP_"), TEXT("Character_") }) Name.RemoveFromStart(Prefix);
		Name.ReplaceInline(TEXT("_"), TEXT(" "));
		FString Spaced;
		for (int32 i = 0; i < Name.Len(); ++i)
		{
			if (i > 0 && FChar::IsUpper(Name[i]) && FChar::IsLower(Name[i - 1])) Spaced.AppendChar(TEXT(' '));
			Spaced.AppendChar(Name[i]);
		}
		return FText::FromString(Spaced);
	}

	bool IsUsableCreatureClass(const UClass* Class)
	{
		if (!Class || !Class->IsChildOf(AFGCreature::StaticClass()) || Class->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists)) return false;
		const FString Name = Class->GetName();
		return !Name.StartsWith(TEXT("SKEL_")) && !Name.StartsWith(TEXT("REINST_")) && !Name.StartsWith(TEXT("TRASHCLASS"));
	}
}

void APTSubsystem::ReadCreatureDescriptors()
{
	bCreatureDescriptorsRead = true;
	TArray<UClass*> DescriptorCreatures;
	for (TObjectIterator<UClass> It; It; ++It)
	{
		UClass* Class = *It;
		if (!Class->IsChildOf(UFGCreatureDescriptor::StaticClass()) || Class->HasAnyClassFlags(CLASS_Abstract)) continue;
		const UFGCreatureDescriptor* Descriptor = Class->GetDefaultObject<UFGCreatureDescriptor>();
		UClass* CreatureClass = Descriptor ? Descriptor->mCreatureClass.Get() : nullptr;
		const TSubclassOf<UFGItemDescriptor> Item(Class);
		const FText Name = UFGItemDescriptor::GetItemName(Item);
		CreatureDescriptorByName.Add(Class->GetName(), TPair<FText, UTexture2D*>(Name, UFGItemDescriptor::GetSmallIcon(Item)));
		if (!IsUsableCreatureClass(CreatureClass)) continue;
		CreatureDescriptorInfo.Add(CreatureClass->GetName(), TPair<FText, UTexture2D*>(Name, UFGItemDescriptor::GetSmallIcon(Item)));
		DescriptorCreatures.Add(CreatureClass);
	}
	// kinds seen before the descriptors were read get their name and icon now
	TArray<UClass*> Known;
	for (TObjectIterator<UClass> It; It; ++It)
	{
		if (CreatureTypes.Contains(It->GetName())) Known.Add(*It);
	}
	CreatureTypes.Reset();
	for (UClass* Class : Known) GetCreatureType(Class);
	for (UClass* Class : DescriptorCreatures) GetCreatureType(Class);
	UE_LOG(LogPioneerToolkit, Display, TEXT("Creatures: %d kinds from the game's descriptors"), CreatureDescriptorInfo.Num());
}

const FPTCreatureType& APTSubsystem::GetCreatureType(UClass* CreatureClass)
{
	static const FPTCreatureType None;
	if (!CreatureClass) return None;
	const FString ClassName = CreatureClass->GetName();
	if (const FPTCreatureType* Found = CreatureTypes.Find(ClassName)) return *Found;

	FPTCreatureType& Type = CreatureTypes.Add(ClassName);
	Type.ClassName = ClassName;
	const AFGCreature* Default = Cast<AFGCreature>(CreatureClass->GetDefaultObject()); // crab hatchers are no creatures
	Type.bPassive = Default && Default->IsPassiveCreature();
	// name and icon of the descriptor of this class or of a parent class (variants share one)
	for (const UClass* Class = CreatureClass; Class && Class != AFGCreature::StaticClass(); Class = Class->GetSuperClass())
	{
		if (const TPair<FText, UTexture2D*>* Info = CreatureDescriptorInfo.Find(Class->GetName()))
		{
			Type.Name = Info->Key;
			Type.Icon = Info->Value;
			break;
		}
	}
	// the game's codex calls the Space Giraffe "Unknown File Error #6265616e" (a joke, hex for "bean"): show "Bean"
	if (Type.Name.ToString().StartsWith(TEXT("Unknown File Error"))) Type.Name = FText::FromString(TEXT("Bean"));
	if (Type.Name.IsEmpty())
	{
		// no descriptor points at this class: a descriptor whose name contains the creature's (Desc_SpaceGiraffe_C for Char_SpaceGiraffe_C)
		FString Core = CreatureClass->GetName();
		Core.RemoveFromEnd(TEXT("_C"));
		for (const TCHAR* Prefix : { TEXT("Char_"), TEXT("BP_"), TEXT("Character_") }) Core.RemoveFromStart(Prefix);
		for (const TPair<FString, TPair<FText, UTexture2D*>>& Pair : CreatureDescriptorByName)
		{
			if (Core.Len() >= 3 && Pair.Key.Contains(Core))
			{
				Type.Name = Pair.Value.Key;
				Type.Icon = Pair.Value.Value;
				break;
			}
		}
		if (Type.Name.IsEmpty())
		{
			Type.Name = NameFromClass(CreatureClass);
		}
	}
	return Type;
}

TArray<FPTCreatureType> APTSubsystem::GetCreatureTypes(bool bPassive)
{
	if (!bCreatureDescriptorsRead) ReadCreatureDescriptors();
	// plus every kind that lives in the world right now
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<AFGCreature> It(World); It; ++It)
		{
			if (IsValid(*It) && IsUsableCreatureClass(It->GetClass())) GetCreatureType(It->GetClass());
		}
		// crab hatchers are no creatures, but get a health bar too
		for (TActorIterator<AFGCrabHatcher> It(World); It; ++It)
		{
			if (IsValid(*It)) GetCreatureType(It->GetClass());
		}
	}
	TArray<FPTCreatureType> Out;
	for (const TPair<FString, FPTCreatureType>& Pair : CreatureTypes)
	{
		if (Pair.Value.bPassive != bPassive) continue;
		Out.Add(Pair.Value);
	}
	Out.Sort([](const FPTCreatureType& A, const FPTCreatureType& B) { return A.Name.ToString() < B.Name.ToString(); });
	return Out;
}

void APTSubsystem::SetCreatureTypeShown(const FString& ClassName, bool bShown)
{
	if (bShown) Settings.HiddenCreatures.Remove(ClassName);
	else Settings.HiddenCreatures.AddUnique(ClassName);
	Settings.Save();
}

void APTSubsystem::SetAllCreatureTypesShown(bool bPassive, bool bShown)
{
	for (const FPTCreatureType& Type : GetCreatureTypes(bPassive)) SetCreatureTypeShown(Type.ClassName, bShown);
}

// ---------------------------------------------------------------- The game's creature settings
// Read from and written to the game's own settings every time (nothing kept here), so the toolkit and the game's menus
// always show the same value; the game applies them itself (as if changed in its own menu).

int32 APTSubsystem::GetCreatureHostility() const
{
	const UFGGameUserSettings* UserSettings = UFGGameUserSettings::GetFGGameUserSettings();
	return UserSettings ? FMath::Clamp(UserSettings->GetIntOptionValue(CreatureHostilityId), 0, 2) : 0;
}

void APTSubsystem::SetCreatureHostility(int32 Mode)
{
	UFGGameUserSettings* UserSettings = UFGGameUserSettings::GetFGGameUserSettings();
	if (!UserSettings) return;
	Mode = FMath::Clamp(Mode, 0, 2);
	if (UserSettings->GetIntOptionValue(CreatureHostilityId) == Mode) return;
	// like the options menu: set, apply (the player state passes it on, also to the host), save the game's settings
	UserSettings->SetIntOptionValue(CreatureHostilityId, Mode);
	UserSettings->ApplyChanges();
	UserSettings->SaveSettings();
	UE_LOG(LogPioneerToolkit, Display, TEXT("Creature hostility (game option) set to %d"), Mode);
}

bool APTSubsystem::IsCreativeModeOn() const
{
	const UWorld* World = GetWorld();
	const AFGGameState* GameState = World ? World->GetGameState<AFGGameState>() : nullptr;
	return GameState && GameState->IsCreativeModeEnabled();
}

bool APTSubsystem::GetArachnidsDisabled() const
{
	const UWorld* World = GetWorld();
	const UFGAdvancedGameSettings* Ags = World ? World->GetSubsystem<UFGAdvancedGameSettings>() : nullptr;
	return Ags && Ags->GetBoolOptionValue(DisableArachnidsId);
}

void APTSubsystem::SetArachnidsDisabled(bool bDisabled)
{
	// a Creative Mode setting: only when the save has Creative Mode on (turning that on is the player's choice in the
	// game's own menu, it is one way and turns achievements off), and only the host
	if (!CanChangeArachnids()) return;
	UWorld* World = GetWorld();
	UFGAdvancedGameSettings* Ags = World ? World->GetSubsystem<UFGAdvancedGameSettings>() : nullptr;
	if (!Ags || Ags->GetBoolOptionValue(DisableArachnidsId) == bDisabled) return;
	Ags->SetBoolOptionValue(DisableArachnidsId, bDisabled);
	Ags->ApplyChanges();
	UE_LOG(LogPioneerToolkit, Display, TEXT("Arachnid creatures (Creative Mode setting): %s"), bDisabled ? TEXT("off") : TEXT("on"));
}
