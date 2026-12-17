// Hard drive shop (Research page, side panel): spend a hard drive on any alternate recipe instead of the random choice.
// A drive analyzed in the MAM is claimed through the game itself: its offered recipes are swapped for the chosen one
// right before the claim, so notifications, save and unlock work exactly like the game's own choice screen.
#include "PTSubsystem.h"
#include "PTLog.h"
#include "PTGameAccess.h"
#include "FGResearchManager.h"
#include "FGHardDrive.h"
#include "FGSchematicManager.h"
#include "FGSchematic.h"
#include "FGCharacterPlayer.h"
#include "FGPlayerController.h"
#include "FGInventoryComponent.h"
#include "FGCentralStorageSubsystem.h"
#include "Resources/FGItemDescriptor.h"

static TSubclassOf<UFGItemDescriptor> PT_HardDriveItem()
{
	static TWeakObjectPtr<UClass> Cached;
	if (!Cached.IsValid())
	{
		UClass* Class = FSoftClassPath(TEXT("/Game/FactoryGame/Resource/Environment/CrashSites/Desc_HardDrive.Desc_HardDrive_C")).TryLoadClass<UFGItemDescriptor>();
		Cached = Class;
	}
	return Cached.Get();
}

int32 APTSubsystem::GetHardDriveCount() const
{
	int32 Count = FPTGameAccess::NumUnclaimedHardDrives(AFGResearchManager::Get(GetWorld()));
	if (!Settings.bHardDriveShopItems) return Count;
	const TSubclassOf<UFGItemDescriptor> Item = PT_HardDriveItem();
	if (!Item) return Count;
	if (const AFGCharacterPlayer* Player = GetPlayer())
	{
		if (const UFGInventoryComponent* Inventory = Player->GetInventory()) Count += Inventory->GetNumItems(Item);
	}
	if (const AFGCentralStorageSubsystem* Depot = AFGCentralStorageSubsystem::Get(GetWorld()))
	{
		Count += Depot->GetNumItemsFromCentralStorage(Item);
	}
	return Count;
}

FText APTSubsystem::BuyWithHardDrive(TSubclassOf<UFGSchematic> Schematic)
{
	if (IsJoinedClient()) return HostOnlyText();
	UWorld* World = GetWorld();
	AFGSchematicManager* Manager = AFGSchematicManager::Get(World);
	AFGResearchManager* Research = AFGResearchManager::Get(World);
	AFGCharacterPlayer* Player = GetPlayer();
	AFGPlayerController* PC = Player ? Cast<AFGPlayerController>(Player->GetController()) : nullptr;
	if (!Manager || !Research || !Player || !PC || !Schematic) return NSLOCTEXT("PioneerToolkit", "T_Not_available", "Not available");
	const FText Name = UFGSchematic::GetSchematicDisplayName(Schematic);
	if (Manager->IsSchematicPurchased(Schematic)) return FText::Format(NSLOCTEXT("PioneerToolkit", "T_Already_unlocked_N", "Already unlocked: {0}"), Name);

	// 1. a hard drive analyzed in the MAM: the game claims it, offering only the chosen recipe
	int32 DriveID = INDEX_NONE;
	TArray<TSubclassOf<UFGSchematic>> OldRewards;
	if (FPTGameAccess::SwapFirstHardDriveRewards(Research, { Schematic }, DriveID, OldRewards))
	{
		TArray<UFGHardDrive*> Drives;
		Research->GetUnclaimedHardDrives(Drives);
		UFGHardDrive* Drive = nullptr;
		for (UFGHardDrive* D : Drives)
		{
			if (FPTGameAccess::GetHardDriveID(D) == DriveID) { Drive = D; break; }
		}
		if (Drive) Research->ClaimHardDrive(PC, Drive, Schematic);
		if (Manager->IsSchematicPurchased(Schematic))
		{
			UE_LOG(LogPioneerToolkit, Display, TEXT("Hard drive shop: MAM hard drive %d spent on %s"), DriveID, *Name.ToString());
			RefreshPurchasedCache();
			return FText::Format(NSLOCTEXT("PioneerToolkit", "T_Hdd_bought_N", "Hard drive spent: {0}"), Name);
		}
		// the game did not take it: the drive keeps its own offer
		FPTGameAccess::SetHardDriveRewards(Research, DriveID, OldRewards);
		UE_LOG(LogPioneerToolkit, Warning, TEXT("Hard drive shop: claiming MAM hard drive %d for %s failed"), DriveID, *Name.ToString());
		if (!Settings.bHardDriveShopItems) return NSLOCTEXT("PioneerToolkit", "T_Hdd_failed", "The game did not accept it, nothing was spent.");
	}

	// 2. a hard drive item from the inventory, then the depot
	if (Settings.bHardDriveShopItems)
	{
		const TSubclassOf<UFGItemDescriptor> Item = PT_HardDriveItem();
		bool bPaid = false;
		if (Item)
		{
			UFGInventoryComponent* Inventory = Player->GetInventory();
			if (Inventory && Inventory->GetNumItems(Item) > 0)
			{
				Inventory->Remove(Item, 1);
				bPaid = true;
			}
			else if (AFGCentralStorageSubsystem* Depot = AFGCentralStorageSubsystem::Get(World))
			{
				bPaid = Depot->TryRemoveItemsFromCentralStorage(Item, 1) == 1;
			}
		}
		if (bPaid)
		{
			Manager->GiveAccessToSchematic(Schematic, Player);
			UE_LOG(LogPioneerToolkit, Display, TEXT("Hard drive shop: hard drive item spent on %s"), *Name.ToString());
			RefreshPurchasedCache();
			return FText::Format(NSLOCTEXT("PioneerToolkit", "T_Hdd_bought_N", "Hard drive spent: {0}"), Name);
		}
	}
	return NSLOCTEXT("PioneerToolkit", "T_Hdd_none", "No hard drive to spend.");
}
