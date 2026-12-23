#include "PTCompat.h"

#include "PTLog.h"
#include "Misc/EngineVersion.h"
#include <atomic>

#define LOCTEXT_NAMESPACE "PioneerToolkit"

namespace
{
	std::atomic<bool> GOff[(int32)EPTCompat::Count];
	std::atomic<int32> GRevision{ 0 };
	bool GSimulated = false;
}

int32 PTCompat::GameBuild()
{
	return (int32)FEngineVersion::Current().GetChangelist();
}

bool PTCompat::IsGameUpdated()
{
	const int32 Build = GameBuild();
	return GSimulated || (Build > 0 && Build != BuiltForGameBuild);
}

bool PTCompat::IsOff(EPTCompat Feature)
{
	const int32 Index = (int32)Feature;
	return Index >= 0 && Index < (int32)EPTCompat::Count && GOff[Index].load(std::memory_order_relaxed);
}

bool PTCompat::AnyOff()
{
	for (int32 i = 0; i < (int32)EPTCompat::Count; ++i) if (GOff[i].load(std::memory_order_relaxed)) return true;
	return false;
}

void PTCompat::Disable(EPTCompat Feature, const FString& Why)
{
	const int32 Index = (int32)Feature;
	if (Index < 0 || Index >= (int32)EPTCompat::Count || GOff[Index].exchange(true)) return;
	++GRevision;
	// a warning, not an error: errors open the toolkit's error report popup, this is handled
	UE_LOG(LogPioneerToolkit, Warning, TEXT("Game update protection: %s turned off (%s; game build %d, toolkit built for %d)"),
		*Name(Feature).ToString(), *Why, GameBuild(), BuiltForGameBuild);
}

FText PTCompat::Name(EPTCompat Feature)
{
	switch (Feature)
	{
	case EPTCompat::Fly: return LOCTEXT("Fly", "Fly");
	case EPTCompat::ResearchTime: return LOCTEXT("NoResearchTime", "No research time (MAM + HUB)");
	case EPTCompat::NodePurity: return LOCTEXT("NodeUpgradeToggle", "Node Upgrade");
	case EPTCompat::BuildLength: return LOCTEXT("BeltUnlimited", "Unlimited length");
	case EPTCompat::MassUpgrade: return LOCTEXT("MassUpgradeTool", "Mass upgrade tool");
	case EPTCompat::DepotUpload: return LOCTEXT("DepotUploadPrefix", "Depot upload:");
	case EPTCompat::FallDamage: return LOCTEXT("NoFallDamage", "No fall damage");
	case EPTCompat::Weather: return LOCTEXT("GrpWeather", "Weather");
	case EPTCompat::Sink: return LOCTEXT("SinkEverything", "Sink everything (AWESOME Sink)");
	case EPTCompat::Collectibles: return LOCTEXT("ShowCollectibles", "Show collectibles on map");
	case EPTCompat::VehicleSpeed: return LOCTEXT("GrpVehicles", "Vehicles");
	case EPTCompat::JetpackFuel: return LOCTEXT("CompatJetpack", "Jetpack fuel with No cost");
	case EPTCompat::PlayTime: return LOCTEXT("CompatPlayTime", "Play time and autosave countdown");
	case EPTCompat::Creatures: return LOCTEXT("CompatCreatures", "Creature names and health bars");
	case EPTCompat::Notices: return LOCTEXT("CompatNotices", "Autosave countdown (toolkit notifications)");
	case EPTCompat::PhotoMode: return LOCTEXT("CompatPhotoMode", "Hiding the toolkit in photo mode");
	case EPTCompat::IrisPhases: return LOCTEXT("CompatIrisPhases", "Iris: space elevator moments");
	case EPTCompat::ActivityBuild: return LOCTEXT("CompatActivityBuild", "Activity log: building");
	case EPTCompat::Unlocks: return LOCTEXT("CompatUnlocks", "Unlock events (Iris moments, activity log)");
	case EPTCompat::Blueprints: return LOCTEXT("CompatBlueprints", "Blueprint sorting");
	case EPTCompat::TrainStations: return LOCTEXT("TrainStationsRun", "Train stations keep running");
	case EPTCompat::Inspect: return LOCTEXT("Inspect", "Machine inspect");
	case EPTCompat::Hoverpack: return LOCTEXT("Hoverpack", "Hoverpack");
	default: return FText::GetEmpty();
	}
}

FText PTCompat::OffList()
{
	TArray<FText> Names;
	for (int32 i = 0; i < (int32)EPTCompat::Count; ++i)
	{
		if (!GOff[i].load(std::memory_order_relaxed)) continue;
		FString Line = Name((EPTCompat)i).ToString();
		Line.RemoveFromEnd(TEXT(":")); // "Depot upload:" in the list
		Names.Add(FText::FromString(FString(TEXT("- ")) + Line));
	}
	return FText::Join(FText::FromString(TEXT("\n")), Names);
}

bool PTCompat::ForMenuKey(const FString& TextKey, EPTCompat& Out)
{
	static TMap<FString, EPTCompat> Keys;
	if (Keys.Num() == 0)
	{
		Keys.Add(TEXT("Fly"), EPTCompat::Fly);
		Keys.Add(TEXT("NoResearchTime"), EPTCompat::ResearchTime);
		Keys.Add(TEXT("HddTime"), EPTCompat::ResearchTime);
		Keys.Add(TEXT("AllNodesPrefix"), EPTCompat::NodePurity);
		Keys.Add(TEXT("NodeUpgradeToggle"), EPTCompat::NodePurity);
		Keys.Add(TEXT("BeltUnlimited"), EPTCompat::BuildLength);
		Keys.Add(TEXT("StubbyLifts"), EPTCompat::BuildLength);
		Keys.Add(TEXT("MassUpgradeTool"), EPTCompat::MassUpgrade);
		Keys.Add(TEXT("MassUpgradeGive"), EPTCompat::MassUpgrade);
		Keys.Add(TEXT("DepotUploadPrefix"), EPTCompat::DepotUpload);
		Keys.Add(TEXT("NoFallDamage"), EPTCompat::FallDamage);
		Keys.Add(TEXT("GrpWeather"), EPTCompat::Weather);
		Keys.Add(TEXT("SinkEverything"), EPTCompat::Sink);
		Keys.Add(TEXT("ShowCollectibles"), EPTCompat::Collectibles);
		Keys.Add(TEXT("GrpVehicles"), EPTCompat::VehicleSpeed);
		Keys.Add(TEXT("TrainStationsRun"), EPTCompat::TrainStations);
		Keys.Add(TEXT("Inspect"), EPTCompat::Inspect);
		Keys.Add(TEXT("Hoverpack"), EPTCompat::Hoverpack);
	}
	if (const EPTCompat* Found = Keys.Find(TextKey)) { Out = *Found; return true; }
	return false;
}

int32 PTCompat::Revision()
{
	return GRevision.load(std::memory_order_relaxed);
}

void PTCompat::DevSimulateUpdate()
{
	GSimulated = true;
	Disable(EPTCompat::DepotUpload, TEXT("simulated by the developer test button"));
	Disable(EPTCompat::Sink, TEXT("simulated by the developer test button"));
}

#undef LOCTEXT_NAMESPACE
