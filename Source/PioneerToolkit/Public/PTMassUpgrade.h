#pragma once

#include "CoreMinimal.h"
#include "Equipment/FGEquipment.h"
#include "Resources/FGEquipmentDescriptor.h"
#include "PTMassUpgrade.generated.h"

class AFGBuildable;
class AFGCharacterPlayer;
class UFGRecipe;
class UTexture2D;

/** Item of the mass upgrade tool (hands slot). Only offered while "Mass upgrade tool" is on. */
UCLASS()
class PIONEERTOOLKIT_API UPTUpgradeToolDescriptor : public UFGEquipmentDescriptor
{
	GENERATED_BODY()

public:
	UPTUpgradeToolDescriptor();
	/**
	 * Once the game runs: icon, stack size, and the hand tool it uses. The tool is the game's own object scanner
	 * (model and animations come with it); the toolkit watches the left click while this item is in the hands.
	 */
	static void Setup(UTexture2D* Texture);
	/** false if no game equipment could be borrowed (then the item is not handed out) */
	static bool IsUsable();
};

/** One group of parts that change together (belts, lifts, pipes, pumps, one kind of power pole) */
struct FPTMassGroup
{
	FString Key;
	FText Label;
	TArray<TWeakObjectPtr<AFGBuildable>> Parts;
	/** recipes this group can be changed to (unlocked) */
	TArray<TSubclassOf<UFGRecipe>> Targets;
	/** index in Targets, INDEX_NONE = keep as it is */
	int32 Target = INDEX_NONE;
	bool bInclude = true;
};

/** Everything connected to the part that was clicked */
struct FPTMassScan
{
	TWeakObjectPtr<AFGBuildable> Start;
	/** 0 conveyors, 1 pipes, 2 power */
	int32 Network = 0;
	/** go through splitters, mergers, junctions and storages */
	bool bCross = false;
	TArray<FPTMassGroup> Groups;
	int32 NumParts = 0;
	bool bLimitReached = false;
};

/** Item totals of a planned change: positive = to pay, negative = given back */
struct FPTMassCost
{
	TMap<TSubclassOf<class UFGItemDescriptor>, int32> Net;
	int32 NumChanges = 0;
	bool bFree = false;
};

namespace PTMassUpgrade
{
	/** belt, lift, pipe, pump, power pole or a wire (its pole is used) under the crosshair, or null */
	AFGBuildable* FindTarget(AFGCharacterPlayer* Player, FVector* OutHitLocation = nullptr);
	bool IsSupported(const AActor* Actor);
	/** for the log: what the crosshair hits (when nothing supported is found) */
	FString DescribeHits(AFGCharacterPlayer* Player);
	void Scan(AFGBuildable* Start, bool bCross, FPTMassScan& Out);
	FPTMassCost ComputeCost(const FPTMassScan& Scan, AFGCharacterPlayer* Player);
	/** items the player can use: inventory plus the dimensional depot */
	int32 CountItems(AFGCharacterPlayer* Player, TSubclassOf<class UFGItemDescriptor> Item);
	/** does the change; returns a line for the window */
	FText Execute(FPTMassScan& Scan, AFGCharacterPlayer* Player, bool& bOutError);
	void AddToShoppingList(const FPTMassScan& Scan, AFGCharacterPlayer* Player);
	FText PartName(const AFGBuildable* Part);
	FText TargetName(TSubclassOf<UFGRecipe> Recipe);
	/**
	 * Finds belt chains whose belts point to another chain (a broken state the game only repairs on worker threads,
	 * where it crashes) and rebuilds them here on the game thread. Returns how many chains were rebuilt.
	 */
	int32 RepairConveyorChains(UWorld* World);
	/** belt chains the game wanted to destroy on a worker thread (crash) are destroyed here instead, on the game thread */
	void ProcessDeferredChainDestroys(UWorld* World);
}
