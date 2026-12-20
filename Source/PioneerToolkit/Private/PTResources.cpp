// Resource nodes on the map: show / hide by type and purity.
// Part of APTSubsystem (PTSubsystem.h); the actor itself, tick, menu, HUD and settings are in PTSubsystem.cpp.

#include "PTSubsystem.h"
#include "Engine/World.h"
#include "Resources/FGResourceNodeBase.h"
#include "Resources/FGResourceDescriptor.h"
#include "PTLog.h"
#include "Resources/FGItemDescriptor.h"
#include "EngineUtils.h"
#include "PTPerf.h"
#include "Resources/FGResourceNode.h"
#include "Buildables/FGBuildableResourceExtractor.h"
#include "Resources/FGResourceNodeFrackingSatellite.h"
#include "Resources/FGResourceDeposit.h"
#include "Resources/FGResourceNodeFrackingCore.h"
#include "Resources/FGResourceDescriptorGeyser.h"

void APTSubsystem::SetShowResourcesOnMap(bool bShow)
{
	Settings.bShowResourcesOnMap = bShow;
	Settings.Save();
	ApplyResourceReveal();
}

void APTSubsystem::ApplyResourceReveal()
{
	PTPerf::FScope PerfScope(PTPerf::ResReveal);
	UWorld* World = GetWorld();
	if (!World) return;
	int32 Added = 0, Removed = 0, Shown = 0, Deposits = 0, Satellites = 0, Cores = 0, Nodes = 0;
	for (TActorIterator<AFGResourceNodeBase> It(World); It; ++It)
	{
		AFGResourceNodeBase* Node = *It;
		if (!IsValid(Node)) continue;
		// resource deposits (the small rock piles) are not shown, like with radar towers: hundreds of extra map icons
		// that the game builds every time the map opens
		const bool bDeposit = Node->IsA<AFGResourceDeposit>();
		if (bDeposit) ++Deposits;
		else if (Node->IsA<AFGResourceNodeFrackingSatellite>()) ++Satellites;
		else if (Node->IsA<AFGResourceNodeFrackingCore>()) ++Cores;
		else ++Nodes;
		const UClass* Resource = Node->GetResourceClass();
		bool bPurityOk = true;
		if (const AFGResourceNode* WithPurity = Cast<AFGResourceNode>(Node))
		{
			const int32 Purity = (int32)WithPurity->GetResourcePurity(); // RP_Inpure, RP_Normal, RP_Pure
			bPurityOk = Purity < 0 || Purity > 2 || Settings.bResPurity[Purity];
		}
		const bool bWanted = Settings.bShowResourcesOnMap && !bDeposit && Resource && bPurityOk && !Settings.HiddenResources.Contains(Resource->GetName());
		if (bWanted) ++Shown;
		const bool bRevealed = RevealedNodes.Contains(Node);
		if (bWanted && !bRevealed)
		{
			Node->ScanResourceNodeScan_Server(); // same reveal a radar tower does
			RevealedNodes.Add(Node);
			++Added;
		}
		else if (!bWanted && bRevealed)
		{
			Node->RemoveResourceNodeScan_Server();
			RevealedNodes.Remove(Node);
			++Removed;
		}
	}
	for (auto It = RevealedNodes.CreateIterator(); It; ++It)
	{
		if (!It->IsValid()) It.RemoveCurrent();
	}
	if (Added > 0 || Removed > 0)
	{
		UE_LOG(LogPioneerToolkit, Display, TEXT("Resources on map: %d shown (+%d -%d) | in the world: %d nodes, %d wells, %d well cores, %d deposits (never shown)"),
			Shown, Added, Removed, Nodes, Satellites, Cores, Deposits);
	}
}

TArray<FPTResourceType> APTSubsystem::GetResourceTypes()
{
	// best possible extraction at 100 %, normal purity, per minute; x2.5 overclock, x0.5 / x1 / x2 by purity
	constexpr float SolidBase = 240.f;     // Miner Mk.3
	constexpr float OilBase = 120.f;       // Oil Extractor (m³)
	constexpr float WellBase = 60.f;       // Resource Well Extractor (m³)
	constexpr float MaxClock = 2.5f;
	const float PurityMult[3] = { 0.5f, 1.f, 2.f };

	TMap<FString, FPTResourceType> Found;
	UWorld* World = GetWorld();
	if (World)
	{
		for (TActorIterator<AFGResourceNodeBase> It(World); It; ++It)
		{
			TSubclassOf<UFGResourceDescriptor> Resource = IsValid(*It) ? It->GetResourceClass() : nullptr;
			if (!Resource) continue;
			FPTResourceType& Type = Found.FindOrAdd(Resource->GetName());
			if (Type.Count == 0)
			{
				Type.ClassName = Resource->GetName();
				Type.Name = UFGItemDescriptor::GetItemName(Resource);
				Type.Icon = UFGItemDescriptor::GetSmallIcon(Resource);
				Type.bFluid = UFGItemDescriptor::GetForm(Resource) != EResourceForm::RF_SOLID;
				if (Type.Icon) ResourceIcons.AddUnique(Type.Icon); // keep alive for the filter window
			}
			++Type.Count;
			if (It->IsOccupied()) ++Type.Used;

			// geysers give power, not items: no rate
			if (Resource->IsChildOf(UFGResourceDescriptorGeyser::StaticClass())) continue;
			const AFGResourceNode* Node = Cast<AFGResourceNode>(*It);
			if (!Node) continue; // fracking cores: their satellites count
			const int32 Purity = FMath::Clamp((int32)Node->GetResourcePurity(), 0, 2);
			const float Base = It->IsA<AFGResourceNodeFrackingSatellite>() ? WellBase : (Type.bFluid ? OilBase : SolidBase);
			Type.MaxRate += Base * PurityMult[Purity] * MaxClock;
		}

		// what is mined right now (extractors standing on a node; water pumps on lakes have no node)
		for (TActorIterator<AFGBuildableResourceExtractor> It(World); It; ++It)
		{
			const AFGResourceNodeBase* Node = IsValid(*It) ? Cast<AFGResourceNodeBase>(It->GetExtractableResource().GetObject()) : nullptr;
			const UClass* Resource = Node ? Node->GetResourceClass().Get() : nullptr;
			if (FPTResourceType* Type = Resource ? Found.Find(Resource->GetName()) : nullptr)
			{
				Type->CurrentRate += It->GetExtractionPerMinute(); // already m³ for fluids
			}
		}
	}
	TArray<FPTResourceType> Result;
	Found.GenerateValueArray(Result);
	Result.Sort([](const FPTResourceType& A, const FPTResourceType& B) { return A.Name.ToString() < B.Name.ToString(); });
	return Result;
}

void APTSubsystem::SetResourceTypeShown(const FString& ClassName, bool bShown)
{
	if (bShown) Settings.HiddenResources.Remove(ClassName);
	else Settings.HiddenResources.AddUnique(ClassName);
	Settings.Save();
	ApplyResourceReveal();
}

void APTSubsystem::SetResourcePurityShown(int32 Purity, bool bShown)
{
	Settings.bResPurity[FMath::Clamp(Purity, 0, 2)] = bShown;
	Settings.Save();
	ApplyResourceReveal();
}

void APTSubsystem::SetAllResourceTypesShown(bool bShown)
{
	Settings.HiddenResources.Reset();
	if (!bShown)
	{
		for (const FPTResourceType& Type : GetResourceTypes()) Settings.HiddenResources.Add(Type.ClassName);
	}
	Settings.Save();
	ApplyResourceReveal();
}

