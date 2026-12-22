// Favorite switches and the quick bar (2.0.1): menu switches can get a star, the Quick page lists them, the quick bar
// shows favorites and / or the most used ones on screen. The switches themselves stay in the menu: SPTMenu::MakeToggle
// registers each one here (by the LOCTEXT key of its label), the Quick page and the bar call its Get / Set.
#include "PTSubsystem.h"
#include "PTCompat.h"

namespace
{
	// each click: all scores fade a little, the clicked one gets +1 (about the last 50 clicks count)
	constexpr float UsageFade = 0.98f;
	constexpr float UsageDrop = 0.05f;
}

void APTSubsystem::RegisterToggle(const FString& Key, FPTToggleEntry&& Entry)
{
	if (Key.IsEmpty() || !Entry.Get || !Entry.Set) return;
	if (const FPTToggleEntry* Existing = ToggleRegistry.Find(Key))
	{
		// the same switch twice in one menu (e.g. a page and a side panel): the first one wins
		if (Existing->Owner.IsValid() && Existing->Owner == Entry.Owner) return;
	}
	ToggleRegistry.Add(Key, MoveTemp(Entry));
	++ToggleRevision;
}

const FPTToggleEntry* APTSubsystem::FindToggle(const FString& Key) const
{
	const FPTToggleEntry* Entry = ToggleRegistry.Find(Key);
	return Entry && Entry->Owner.IsValid() ? Entry : nullptr;
}

void APTSubsystem::ToggleFavoriteToggle(const FString& Key)
{
	if (Key.IsEmpty()) return;
	if (Settings.FavoriteToggles.Remove(Key) == 0)
	{
		if (Settings.FavoriteToggles.Num() >= FPTSettings::MaxFavoriteToggles) return;
		Settings.FavoriteToggles.Add(Key);
	}
	++ToggleRevision;
	Settings.Save();
	SyncListWidgets();
}

bool APTSubsystem::SetFavoriteToggleOrder(const TArray<FString>& Order)
{
	// only favorites, each once; any not in Order stay at the end
	TArray<FString> Sorted;
	for (const FString& Key : Order)
	{
		if (Settings.FavoriteToggles.Contains(Key)) Sorted.AddUnique(Key);
	}
	for (const FString& Key : Settings.FavoriteToggles) Sorted.AddUnique(Key);
	if (Sorted == Settings.FavoriteToggles) return false;
	Settings.FavoriteToggles = MoveTemp(Sorted);
	++ToggleRevision;
	Settings.Save();
	SyncListWidgets();
	return true;
}

void APTSubsystem::CountToggleUse(const FString& Key)
{
	if (Key.IsEmpty() || !ToggleRegistry.Contains(Key)) return;
	for (auto It = Settings.ToggleUsage.CreateIterator(); It; ++It)
	{
		It->Value *= UsageFade;
		if (It->Value < UsageDrop) It.RemoveCurrent();
	}
	Settings.ToggleUsage.FindOrAdd(Key) += 1.f;
	bToggleUsageDirty = true; // saved when the menu closes (or right away from the bar)
}

TArray<FString> APTSubsystem::GetMostUsedToggles(int32 Max, bool bSkipFavorites) const
{
	TArray<TPair<FString, float>> Scores;
	for (const TPair<FString, float>& Pair : Settings.ToggleUsage)
	{
		if (bSkipFavorites && Settings.FavoriteToggles.Contains(Pair.Key)) continue;
		if (!FindToggle(Pair.Key)) continue; // not (or no longer) a switch of this menu
		Scores.Add(Pair);
	}
	Scores.Sort([](const TPair<FString, float>& A, const TPair<FString, float>& B) { return A.Value != B.Value ? A.Value > B.Value : A.Key < B.Key; });
	TArray<FString> Out;
	for (const TPair<FString, float>& Pair : Scores)
	{
		if (Out.Num() >= Max) break;
		Out.Add(Pair.Key);
	}
	return Out;
}

TArray<FString> APTSubsystem::GetQuickBarToggles() const
{
	const int32 Max = FMath::Clamp(Settings.ToggleBarMax, 1, 10);
	TArray<FString> Out;
	if (Settings.ToggleBarSource != 1)
	{
		for (const FString& Key : Settings.FavoriteToggles)
		{
			if (Out.Num() >= Max) break;
			if (FindToggle(Key)) Out.Add(Key);
		}
	}
	if (Settings.ToggleBarSource != 0 && Out.Num() < Max)
	{
		for (const FString& Key : GetMostUsedToggles(Max, false))
		{
			if (Out.Num() >= Max) break;
			Out.AddUnique(Key);
		}
	}
	return Out;
}

bool APTSubsystem::IsToggleLocked(const FString& Key)
{
	EPTCompat Feature = EPTCompat::Count;
	return PTCompat::ForMenuKey(Key, Feature) && PTCompat::IsOff(Feature);
}

void APTSubsystem::UseToggleFromBar(const FString& Key)
{
	if (IsToggleLocked(Key)) return; // game update protection: locked like in the menu, the saved setting stays
	const FPTToggleEntry* Entry = FindToggle(Key);
	if (!Entry) return;
	const TFunction<bool()> Get = Entry->Get; // copies: a setter may rebuild the menu
	const TFunction<void(bool)> Set = Entry->Set;
	CountToggleUse(Key);
	Set(!Get());
	SaveToggleUsageIfDirty(); // an open menu shows the new state within a quarter second (RefreshStateVisuals)
}

void APTSubsystem::SaveToggleUsageIfDirty()
{
	if (!bToggleUsageDirty) return;
	bToggleUsageDirty = false;
	Settings.Save();
}
