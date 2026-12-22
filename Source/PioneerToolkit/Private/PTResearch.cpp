// Research: unlock milestones / research / shop / alternates, research and hard drive times, the research browser lists, unresearch and the alternate recipes window.
// Part of APTSubsystem (PTSubsystem.h); the actor itself, tick, menu, HUD and settings are in PTSubsystem.cpp.

#include "PTSubsystem.h"
#include "PTCompat.h"
#include "FGGamePhaseManager.h"
#include "FGUnlockSubsystem.h"
#include "Unlocks/FGUnlockRecipe.h"
#include "Resources/FGBuildingDescriptor.h"
#include "Buildables/FGBuildableBlueprintDesigner.h"
#include "Engine/World.h"
#include "FGCharacterPlayer.h"
#include "FGSchematicManager.h"
#include "FGGamePhase.h"
#include "PTGameAccess.h"
#include "FGSchematic.h"
#include "FGRecipeManager.h"
#include "FGMapManager.h"
#include "FGResearchManager.h"
#include "FGResearchTree.h"
#include "FGResearchTreeNode.h"
#include "PTLog.h"
#include "FGRecipe.h"
#include "PTPerf.h"
#include "UI/SPTAltRecipes.h"

static bool PT_IsHardDriveResearch(const UClass* Class)
{
	return Class && Class->GetName().Contains(TEXT("Research_HardDrive"));
}

void APTSubsystem::ApplyResearchTimes()
{
	if (PTCompat::IsOff(EPTCompat::ResearchTime)) return; // game update protection
	AFGSchematicManager* Manager = AFGSchematicManager::Get(GetWorld());
	if (!Manager) return;

	TArray<TSubclassOf<UFGSchematic>> All;
	Manager->GetAllSchematics(All);
	if (All.Num() == 0) return;

	for (const TSubclassOf<UFGSchematic>& Class : All)
	{
		UFGSchematic* CDO = Class ? Class->GetDefaultObject<UFGSchematic>() : nullptr;
		if (!CDO) continue;

		float* Original = OriginalResearchTimes.Find(Class.Get());
		if (!Original)
		{
			Original = &OriginalResearchTimes.Add(Class.Get(), FPTGameAccess::GetTimeToComplete(CDO));
		}

		float Time = GetNoResearchTime() ? 0.f : *Original;
		if (PT_IsHardDriveResearch(Class.Get()))
		{
			// hard drives always use the slider (min 3 s, the alternate choice needs a moment)
			HardDriveDefaultTime = *Original;
			const float Raw = GetRawHardDriveTime();
			Time = Raw >= 0.f ? FMath::Max(3.f, Raw) : *Original;
		}

		FPTGameAccess::SetTimeToComplete(CDO, Time);
	}
	bResearchTimesApplied = true;
}

void APTSubsystem::SetNoResearchTime(bool bEnable)
{
	if (ForwardGlobal(EPTGlobal::NoResearchTime, bEnable)) return;
	Settings.bNoResearchTime = bEnable;
	Settings.Save();
	ApplyResearchTimes();
	PushServerState();
}

float APTSubsystem::GetHardDriveTime() const
{
	const float Raw = GetRawHardDriveTime();
	return Raw >= 0.f ? Raw : HardDriveDefaultTime;
}

void APTSubsystem::SetHardDriveTime(float Seconds)
{
	if (!FMath::IsFinite(Seconds)) return; // a broken value (e.g. from a modified client) is ignored
	if (ForwardGlobal(EPTGlobal::HardDriveTime, Seconds)) return;
	Settings.HardDriveTime = FMath::RoundToFloat(FMath::Max(3.f, Seconds));
	Settings.Save();
	ApplyResearchTimes();
	PushServerState();
}

FText APTSubsystem::CompleteCurrentMilestone()
{
	AFGSchematicManager* Manager = AFGSchematicManager::Get(GetWorld());
	AFGCharacterPlayer* Player = GetActingPlayer();
	if (!Manager || !Player) return NSLOCTEXT("PioneerToolkit", "T_Not_available", "Not available");

	const TSubclassOf<UFGSchematic> Active = Manager->GetActiveSchematic();
	if (!Active) return NSLOCTEXT("PioneerToolkit", "T_No_milestone_selected_in_the_HUB", "No milestone selected in the HUB");
	if (Manager->IsSchematicPurchased(Active)) return NSLOCTEXT("PioneerToolkit", "T_Milestone_already_completed", "Milestone already completed");

	const FText Done = FText::Format(NSLOCTEXT("PioneerToolkit", "T_Completed_N", "Completed: {0}"), UFGSchematic::GetSchematicDisplayName(Active));
	if (IsJoinedClient()) return SendAction(EPTAction::CompleteMilestone, nullptr, 0, Done);
	Manager->GiveAccessToSchematic(Active, Player);
	ActionDone = 1;
	return Done;
}

FText APTSubsystem::UnlockSchematicsOfTypes(const TArray<uint8>& Types, const FText& What)
{
	AFGSchematicManager* Manager = AFGSchematicManager::Get(GetWorld());
	AFGCharacterPlayer* Player = GetActingPlayer();
	if (!Manager || !Player) return NSLOCTEXT("PioneerToolkit", "T_Not_available", "Not available");

	TArray<TSubclassOf<UFGSchematic>> ToGive;
	for (const uint8 Type : Types)
	{
		TArray<TSubclassOf<UFGSchematic>> OfType;
		Manager->GetAllSchematicsOfType((ESchematicType)Type, OfType);
		for (const TSubclassOf<UFGSchematic>& Class : OfType)
		{
			if (Class && !Manager->IsSchematicPurchased(Class)) ToGive.AddUnique(Class);
		}
	}
	if (ToGive.Num() > 0) Manager->GiveAccessToSchematics(ToGive, Player);
	ActionDone = ToGive.Num();
	return FText::Format(NSLOCTEXT("PioneerToolkit", "T_N_N_unlocked", "{0}: {1} unlocked"), What, FText::AsNumber(ToGive.Num()));
}

FText APTSubsystem::UnlockAllMilestones()
{
	if (IsJoinedClient())
	{
		const int32 N = CountLockedOfTypes({ (uint8)ESchematicType::EST_Tutorial, (uint8)ESchematicType::EST_Milestone });
		return SendAction(EPTAction::AllMilestones, nullptr, 0, FText::Format(NSLOCTEXT("PioneerToolkit", "T_N_N_unlocked", "{0}: {1} unlocked"), NSLOCTEXT("PioneerToolkit", "T_Milestones", "Milestones"), FText::AsNumber(N)));
	}
	// tiers 3+ stay locked in the HUB until the Space Elevator reaches their phase: unlock the phases too
	if (AFGGamePhaseManager* Phases = AFGGamePhaseManager::Get(GetWorld())) Phases->UnlockAllGamePhases();
	return UnlockSchematicsOfTypes({ (uint8)ESchematicType::EST_Tutorial, (uint8)ESchematicType::EST_Milestone }, NSLOCTEXT("PioneerToolkit", "T_Milestones", "Milestones"));
}

FText APTSubsystem::UnlockBlueprintDesigners()
{
	if (IsJoinedClient()) return SendAction(EPTAction::BlueprintDesigners, nullptr, 0, FText::FromString(TEXT("Blueprint Designer unlocked")));
	// only the Blueprint Designer recipes (Mk.1 - Mk.3) and the blueprint feature, not the milestones they are in
	AFGRecipeManager* Recipes = AFGRecipeManager::Get(GetWorld());
	if (!Recipes) return NSLOCTEXT("PioneerToolkit", "T_Recipe_manager_not_available", "Recipe manager not available");
	if (AFGUnlockSubsystem* Unlocks = AFGUnlockSubsystem::Get(GetWorld())) Unlocks->UnlockBlueprints();

	TSet<UClass*> Done;
	for (const FPTSchematicEntry& Entry : GetSchematicList())
	{
		for (UFGUnlock* Unlock : UFGSchematic::GetUnlocks(Entry.Class))
		{
			const UFGUnlockRecipe* RecipeUnlock = Cast<UFGUnlockRecipe>(Unlock);
			if (!RecipeUnlock) continue;
			for (const TSubclassOf<UFGRecipe>& Recipe : RecipeUnlock->GetRecipesToUnlock())
			{
				if (!Recipe || Done.Contains(Recipe.Get())) continue;
				for (const FItemAmount& Product : UFGRecipe::GetProducts(Recipe))
				{
					const TSubclassOf<UFGBuildingDescriptor> Building(Product.ItemClass.Get());
					if (!Building || !Product.ItemClass->IsChildOf(UFGBuildingDescriptor::StaticClass())) continue;
					const TSubclassOf<AFGBuildable> Buildable = UFGBuildingDescriptor::GetBuildableClass(Building);
					if (Buildable && Buildable->IsChildOf(AFGBuildableBlueprintDesigner::StaticClass()))
					{
						Recipes->AddAvailableRecipe(Recipe);
						Done.Add(Recipe.Get());
					}
				}
			}
		}
	}
	ActionDone = Done.Num();
	UE_LOG(LogPioneerToolkit, Display, TEXT("Blueprint Designer: %d recipes unlocked"), Done.Num());
	return FText::FromString(Done.Num() > 0 ? FString::Printf(TEXT("Blueprint Designer unlocked (%d)"), Done.Num()) : TEXT("No Blueprint Designer recipe found"));
}

FText APTSubsystem::UnlockAllResearch()
{
	if (IsJoinedClient())
	{
		const int32 N = CountLockedOfTypes({ (uint8)ESchematicType::EST_MAM });
		return SendAction(EPTAction::AllResearch, nullptr, 0, FText::Format(NSLOCTEXT("PioneerToolkit", "T_N_N_unlocked", "{0}: {1} unlocked"), NSLOCTEXT("PioneerToolkit", "T_MAM_research", "MAM research"), FText::AsNumber(N)));
	}
	if (AFGResearchManager* Research = AFGResearchManager::Get(GetWorld())) Research->UnlockAllResearchTrees();
	return UnlockSchematicsOfTypes({ (uint8)ESchematicType::EST_MAM }, NSLOCTEXT("PioneerToolkit", "T_MAM_research", "MAM research"));
}

FText APTSubsystem::UnlockAllAwesomeShop()
{
	if (IsJoinedClient())
	{
		const int32 N = CountLockedOfTypes({ (uint8)ESchematicType::EST_ResourceSink });
		return SendAction(EPTAction::AllAwesomeShop, nullptr, 0, FText::Format(NSLOCTEXT("PioneerToolkit", "T_N_N_unlocked", "{0}: {1} unlocked"), NSLOCTEXT("PioneerToolkit", "T_AWESOME_Shop_items", "AWESOME Shop items"), FText::AsNumber(N)));
	}
	return UnlockSchematicsOfTypes({ (uint8)ESchematicType::EST_ResourceSink }, NSLOCTEXT("PioneerToolkit", "T_AWESOME_Shop_items", "AWESOME Shop items"));
}

FText APTSubsystem::RevealMap()
{
	AFGMapManager* Map = AFGMapManager::Get(GetWorld());
	if (!Map) return NSLOCTEXT("PioneerToolkit", "T_Map_not_available", "Map not available");
	Map->ReplaceFogOfWarData(0xFF); // 0xFF = fully revealed
	return NSLOCTEXT("PioneerToolkit", "T_Map_revealed", "Map revealed");
}

FText APTSubsystem::UnlockAllAlternates()
{
	if (IsJoinedClient())
	{
		const int32 N = CountLockedOfTypes({ (uint8)ESchematicType::EST_Alternate });
		return SendAction(EPTAction::AllAlternates, nullptr, 0, FText::Format(NSLOCTEXT("PioneerToolkit", "T_N_N_unlocked", "{0}: {1} unlocked"), NSLOCTEXT("PioneerToolkit", "T_Alternate_recipes", "Alternate recipes"), FText::AsNumber(N)));
	}
	return UnlockSchematicsOfTypes({ (uint8)ESchematicType::EST_Alternate }, NSLOCTEXT("PioneerToolkit", "T_Alternate_recipes", "Alternate recipes"));
}

static FString PT_SchematicTypeName(ESchematicType Type)
{
	switch (Type)
	{
	case ESchematicType::EST_Milestone:     return TEXT("Milestone");
	case ESchematicType::EST_Tutorial:      return TEXT("HUB upgrade");
	case ESchematicType::EST_MAM:           return TEXT("MAM");
	case ESchematicType::EST_Alternate:     return TEXT("Alternate");
	case ESchematicType::EST_ResourceSink:  return TEXT("AWESOME Shop");
	case ESchematicType::EST_HardDrive:     return TEXT("Hard drive");
	case ESchematicType::EST_Story:         return TEXT("Story");
	case ESchematicType::EST_Customization: return TEXT("Customization");
	case ESchematicType::EST_Prototype:     return TEXT("Prototype");
	case ESchematicType::EST_Custom:        return TEXT("Custom");
	default:                                return TEXT("Other");
	}
}

const TArray<FPTSchematicEntry>& APTSubsystem::GetSchematicList()
{
	if (SchematicList.Num() > 0) return SchematicList;

	AFGSchematicManager* Manager = AFGSchematicManager::Get(GetWorld());
	if (!Manager) return SchematicList;

	TArray<TSubclassOf<UFGSchematic>> All;
	Manager->GetAllSchematics(All);
	for (const TSubclassOf<UFGSchematic>& Class : All)
	{
		if (!Class) continue;
		const ESchematicType Type = UFGSchematic::GetType(Class);
		if (Type == ESchematicType::EST_Cheat) continue;

		const FText Name = UFGSchematic::GetSchematicDisplayName(Class);
		if (Name.IsEmpty()) continue;

		// rewards: names of the recipes it unlocks (so "Miner Mk.3" finds its milestone)
		FString Rewards;
		for (UFGUnlock* Unlock : UFGSchematic::GetUnlocks(Class))
		{
			if (const UFGUnlockRecipe* RecipeUnlock = Cast<UFGUnlockRecipe>(Unlock))
			{
				for (const TSubclassOf<UFGRecipe>& Recipe : RecipeUnlock->GetRecipesToUnlock())
				{
					if (!Recipe) continue;
					const FString RecipeName = UFGRecipe::GetRecipeName(Recipe).ToString();
					if (RecipeName.IsEmpty()) continue;
					Rewards += Rewards.IsEmpty() ? RecipeName : FString(TEXT(", ")) + RecipeName;
				}
			}
		}

		FPTSchematicEntry Entry;
		Entry.Class = Class;
		Entry.Name = Name;
		FString Info = FString::Printf(TEXT("%s  ·  Tier %d"), *PT_SchematicTypeName(Type), UFGSchematic::GetTechTier(Class));
		if (!Rewards.IsEmpty()) Info += TEXT("  ·  ") + Rewards;
		Entry.Info = FText::FromString(Info);
		Entry.SearchText = (Name.ToString() + TEXT(" ") + Rewards + TEXT(" ") + PT_SchematicTypeName(Type)).ToLower();

		UTexture2D* Icon = UFGSchematic::GetSmallIcon(Class);
		if (!Icon) Icon = Cast<UTexture2D>(UFGSchematic::GetItemIcon(Class).GetResourceObject());
		Entry.Icon = Icon;
		Entry.Type = (uint8)Type;
		if (Icon) SchematicIcons.Add(Icon);
		ItemClasses.Add(Class.Get()); // keep the class alive too

		SchematicList.Add(Entry);
	}
	SchematicList.Sort([](const FPTSchematicEntry& A, const FPTSchematicEntry& B) { return A.SearchText < B.SearchText; });
	return SchematicList;
}

void APTSubsystem::UnlockResearchTreeOf(TSubclassOf<UFGSchematic> Schematic)
{
	// MAM research: the game only shows the node icons of unlocked trees
	if (!Schematic || UFGSchematic::GetType(Schematic) != ESchematicType::EST_MAM) return;
	AFGResearchManager* Research = AFGResearchManager::Get(GetWorld());
	if (!Research) return;

	TArray<TSubclassOf<UFGResearchTree>> Trees;
	Research->GetAllResearchTrees(Trees);
	for (const TSubclassOf<UFGResearchTree>& Tree : Trees)
	{
		if (!Tree || Research->IsResesearchTreeUnlocked(Tree)) continue;
		for (UFGResearchTreeNode* Node : UFGResearchTree::GetNodes(Tree))
		{
			if (Node && Node->GetNodeSchematic() == Schematic)
			{
				Research->UnlockResearchTree(Tree);
				MamRefreshTimer = 0.15f;
				UE_LOG(LogPioneerToolkit, Display, TEXT("Research tree unlocked: %s"), *UFGResearchTree::GetDisplayName(Tree).ToString());
				break;
			}
		}
	}
}

bool APTSubsystem::IsSchematicUnlocked(TSubclassOf<UFGSchematic> Schematic) const
{
	// cached: the research browser asks this for every row every frame
	return Schematic && PurchasedCache.Contains(Schematic.Get());
}

void APTSubsystem::RefreshPurchasedCache()
{
	PTPerf::FScope PerfScope(PTPerf::PurchasedCache);
	TSet<const UClass*> Now;
	if (AFGSchematicManager* Manager = AFGSchematicManager::Get(GetWorld()))
	{
		TArray<TSubclassOf<UFGSchematic>> Purchased;
		Manager->GetAllPurchasedSchematics(Purchased);
		for (const TSubclassOf<UFGSchematic>& Class : Purchased)
		{
			if (Class) Now.Add(Class.Get());
		}
	}
	if (Now.Num() == PurchasedCache.Num() && Now.Includes(PurchasedCache)) return; // nothing changed
	PurchasedCache = MoveTemp(Now);
	++PurchasedRevision;
}

static void PT_CollectRecipes(TSubclassOf<UFGSchematic> Schematic, TArray<TSubclassOf<UFGRecipe>>& Out)
{
	for (UFGUnlock* Unlock : UFGSchematic::GetUnlocks(Schematic))
	{
		if (const UFGUnlockRecipe* RecipeUnlock = Cast<UFGUnlockRecipe>(Unlock))
		{
			for (const TSubclassOf<UFGRecipe>& Recipe : RecipeUnlock->GetRecipesToUnlock())
			{
				if (Recipe) Out.AddUnique(Recipe);
			}
		}
	}
}

FText APTSubsystem::UnresearchSchematic(TSubclassOf<UFGSchematic> Schematic)
{
	AFGSchematicManager* Manager = AFGSchematicManager::Get(GetWorld());
	if (!Manager || !Schematic) return NSLOCTEXT("PioneerToolkit", "T_Not_available", "Not available");
	const FText Name = UFGSchematic::GetSchematicDisplayName(Schematic);
	if (!Manager->IsSchematicPurchased(Schematic)) return FText::Format(NSLOCTEXT("PioneerToolkit", "T_Not_unlocked_N", "Not unlocked: {0}"), Name);
	if (IsJoinedClient()) return SendAction(EPTAction::UnresearchSchematic, Schematic, 0, FText::Format(NSLOCTEXT("PioneerToolkit", "T_Unresearched_N", "Unresearched: {0}"), Name));

	TArray<TSubclassOf<UFGRecipe>> ToRemove;
	PT_CollectRecipes(Schematic, ToRemove);

	// the game resets the schematic but keeps what it unlocked
	Manager->ResetPurchasedSchematics({ Schematic });
	ActionDone = 1;

	if (ToRemove.Num() > 0)
	{
		TArray<TSubclassOf<UFGSchematic>> StillPurchased;
		Manager->GetAllPurchasedSchematics(StillPurchased);
		TArray<TSubclassOf<UFGRecipe>> StillGranted;
		for (const TSubclassOf<UFGSchematic>& Other : StillPurchased)
		{
			if (Other && Other != Schematic) PT_CollectRecipes(Other, StillGranted);
		}
		ToRemove.RemoveAll([&StillGranted](const TSubclassOf<UFGRecipe>& R) { return StillGranted.Contains(R); });
		if (AFGRecipeManager* Recipes = AFGRecipeManager::Get(GetWorld()))
		{
			if (ToRemove.Num() > 0) Recipes->RemoveAvailableRecipes(ToRemove);
		}
	}

	RefreshPurchasedCache();
	return FText::Format(NSLOCTEXT("PioneerToolkit", "T_Unresearched_N", "Unresearched: {0}"), Name);
}

void APTSubsystem::OpenAltRecipes()
{
	if (AltRecipes.IsValid()) AltRecipes->Open();
}

void APTSubsystem::CloseAltRecipes()
{
	if (AltRecipes.IsValid()) AltRecipes->Close();
	// the keyboard focus was in the window: back to the menu, else the focus check takes the menu for a game popup
	// and closes it without giving the game its input back (cursor stays)
	if (bMenuOpen) ApplyMenuInputMode(GetLocalPC());
}

bool APTSubsystem::IsAltRecipesOpen() const
{
	return AltRecipes.IsValid() && AltRecipes->IsOpen();
}

FText APTSubsystem::UnlockSchematic(TSubclassOf<UFGSchematic> Schematic)
{
	AFGSchematicManager* Manager = AFGSchematicManager::Get(GetWorld());
	AFGCharacterPlayer* Player = GetActingPlayer();
	if (!Manager || !Player || !Schematic) return NSLOCTEXT("PioneerToolkit", "T_Not_available", "Not available");
	const FText Name = UFGSchematic::GetSchematicDisplayName(Schematic);
	if (Manager->IsSchematicPurchased(Schematic)) return FText::Format(NSLOCTEXT("PioneerToolkit", "T_Already_unlocked_N", "Already unlocked: {0}"), Name);
	if (IsJoinedClient()) return SendAction(EPTAction::UnlockSchematic, Schematic, 0, FText::Format(NSLOCTEXT("PioneerToolkit", "T_Unlocked_N", "Unlocked: {0}"), Name));
	Manager->GiveAccessToSchematic(Schematic, Player);
	ActionDone = 1;
	UnlockResearchTreeOf(Schematic);
	RefreshPurchasedCache();
	return FText::Format(NSLOCTEXT("PioneerToolkit", "T_Unlocked_N", "Unlocked: {0}"), Name);
}

