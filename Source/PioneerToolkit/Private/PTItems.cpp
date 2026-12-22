// Items: the item list, give items, inventory slots and item favorites.
// Part of APTSubsystem (PTSubsystem.h); the actor itself, tick, menu, HUD and settings are in PTSubsystem.cpp.

#include "PTSubsystem.h"
#include "FGUnlockSubsystem.h"
#include "Engine/World.h"
#include "FGCharacterPlayer.h"
#include "FGInventoryComponent.h"
#include "PTLog.h"
#include "Resources/FGItemDescriptor.h"
#include "Resources/FGBuildDescriptor.h"
#include "Resources/FGAnyUndefinedDescriptor.h"
#include "Resources/FGNoneDescriptor.h"
#include "Resources/FGOverflowDescriptor.h"
#include "Resources/FGWildCardDescriptor.h"
#include "Resources/FGVisualizationModeDescriptor.h"
#include "FGResourceSinkCreditDescriptor.h"
#include "Creature/FGCreatureDescriptor.h"
#include "UObject/UObjectIterator.h"
#include "PTRemoteCallObject.h"
#include "PTPerf.h"
#include "Misc/Paths.h"
#include "PTMassUpgrade.h"

static bool PT_IsGivableItem(UClass* Class)
{
	if (!Class || !Class->IsChildOf(UFGItemDescriptor::StaticClass())) return false;
	if (Class->IsChildOf(UPTUpgradeToolDescriptor::StaticClass())) return false; // added by GetItemList when "Mass upgrade tool" is on
	if (Class->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists)) return false;
	const FString ClassName = Class->GetName();
	if (ClassName.StartsWith(TEXT("SKEL_")) || ClassName.StartsWith(TEXT("REINST_")) || ClassName.StartsWith(TEXT("TRASHCLASS"))) return false;
	if (Class->IsChildOf(UFGBuildDescriptor::StaticClass())
		|| Class->IsChildOf(UFGFactoryCustomizationDescriptor::StaticClass())
		|| Class->IsChildOf(UFGResourceSinkCreditDescriptor::StaticClass())
		|| Class->IsChildOf(UFGAnyUndefinedDescriptor::StaticClass())
		|| Class->IsChildOf(UFGNoneDescriptor::StaticClass())
		|| Class->IsChildOf(UFGOverflowDescriptor::StaticClass())
		|| Class->IsChildOf(UFGWildCardDescriptor::StaticClass())
		|| Class->IsChildOf(UFGVisualizationModeDescriptor::StaticClass())
		|| Class->IsChildOf(UFGCreatureDescriptor::StaticClass()))
	{
		return false;
	}
	const TSubclassOf<UFGItemDescriptor> Item(Class);
	if (UFGItemDescriptor::GetForm(Item) != EResourceForm::RF_SOLID) return false;
	if (UFGItemDescriptor::GetStackSize(Item) <= 0) return false;
	return true;
}

void APTSubsystem::CollectGivableItemPaths(TArray<FString>& OutPaths)
{
	for (TObjectIterator<UClass> It; It; ++It) if (PT_IsGivableItem(*It)) OutPaths.Add(It->GetPathName());
}

void APTSubsystem::ReceiveItemPaths(const TArray<FString>& Paths, bool bLast)
{
	int32 Loaded = 0;
	for (const FString& Path : Paths)
	{
		if (Path.IsEmpty() || FindObject<UClass>(nullptr, *Path)) continue;
		if (UClass* Class = LoadObject<UClass>(nullptr, *Path)) { ItemClasses.Add(Class); ++Loaded; }
	}
	if (Loaded > 0 || bLast) ItemList.Reset(); // built again with them
	UE_LOG(LogPioneerToolkit, Display, TEXT("Multiplayer: item list from the host: %d paths, %d loaded here"), Paths.Num(), Loaded);
}

const TArray<FPTItemEntry>& APTSubsystem::GetItemList()
{
	if (!bItemPathsRequested && IsJoinedClient())
	{
		// the host has every item loaded; here only what was seen so far: ask for its list once
		if (UPTRemoteCallObject* Rco = GetServerRco()) { Rco->Server_RequestItemList(); bItemPathsRequested = true; }
	}
	if (ItemList.Num() > 0) return ItemList;

	ItemIcons.Reset(); // only the list keeps these alive: filled again below
	TSet<FString> SeenNames;
	for (TObjectIterator<UClass> It; It; ++It)
	{
		UClass* Class = *It;
		if (!PT_IsGivableItem(Class)) continue;

		const TSubclassOf<UFGItemDescriptor> Item(Class);
		const FText Name = UFGItemDescriptor::GetItemName(Item);
		UTexture2D* Icon = UFGItemDescriptor::GetSmallIcon(Item);
		if (Name.IsEmpty() || !Icon) continue;

		const FString NameString = Name.ToString();
		if (SeenNames.Contains(NameString)) continue;
		SeenNames.Add(NameString);

		FPTItemEntry Entry;
		Entry.Class = Item;
		Entry.Name = Name;
		Entry.SearchName = NameString.ToLower();
		Entry.ClassName = Class->GetName();
		Entry.Icon = Icon;
		ItemList.Add(Entry);
		ItemIcons.Add(Icon);
		ItemClasses.AddUnique(Class); // also holds classes loaded for the host's list and the research browser
	}
	if (Settings.bMassUpgradeTool)
	{
		const TSubclassOf<UFGItemDescriptor> Tool = UPTUpgradeToolDescriptor::StaticClass();
		FPTItemEntry Entry;
		Entry.Class = Tool;
		Entry.Name = UFGItemDescriptor::GetItemName(Tool);
		Entry.SearchName = Entry.Name.ToString().ToLower();
		Entry.ClassName = UPTUpgradeToolDescriptor::StaticClass()->GetName();
		Entry.Icon = UFGItemDescriptor::GetSmallIcon(Tool);
		if (Entry.Icon) ItemList.Add(Entry);
	}
	ItemList.Sort([](const FPTItemEntry& A, const FPTItemEntry& B) { return A.SearchName < B.SearchName; });
	return ItemList;
}

FText APTSubsystem::GiveItem(TSubclassOf<UFGItemDescriptor> ItemClass, int32 Amount)
{
	if (IsJoinedClient())
	{
		if (!ItemClass || Amount <= 0) return NSLOCTEXT("PioneerToolkit", "T_Not_available", "Not available");
		return SendAction(EPTAction::GiveItem, ItemClass, Amount, FText::Format(NSLOCTEXT("PioneerToolkit", "T_Nx_N_added", "{0}x {1} added"), FText::AsNumber(Amount), UFGItemDescriptor::GetItemName(ItemClass)));
	}
	AFGCharacterPlayer* Player = GetActingPlayer();
	UFGInventoryComponent* Inventory = Player ? Player->GetInventory() : nullptr;
	if (!Inventory || !ItemClass || Amount <= 0) return NSLOCTEXT("PioneerToolkit", "T_Not_available", "Not available");

	const int32 Added = Inventory->AddStack(FInventoryStack(Amount, ItemClass), true);
	ActionDone = Added;
	const FText Name = UFGItemDescriptor::GetItemName(ItemClass);
	if (Added < Amount)
	{
		return FText::Format(NSLOCTEXT("PioneerToolkit", "T_Nx_N_added_inventory_full_N_did_not_fit", "{0}x {1} added (inventory full, {2} did not fit)"),
			FText::AsNumber(Added), Name, FText::AsNumber(Amount - Added));
	}
	return FText::Format(NSLOCTEXT("PioneerToolkit", "T_Nx_N_added", "{0}x {1} added"), FText::AsNumber(Added), Name);
}

FText APTSubsystem::AddInventorySlots(int32 Amount)
{
	if (IsJoinedClient())
	{
		if (Amount <= 0) return NSLOCTEXT("PioneerToolkit", "T_Not_available", "Not available");
		return SendAction(EPTAction::AddInventorySlots, nullptr, Amount, FText::Format(NSLOCTEXT("PioneerToolkit", "T_N_inventory_slots", "+{0} inventory slots"), FText::AsNumber(Amount)));
	}
	AFGUnlockSubsystem* Unlocks = AFGUnlockSubsystem::Get(GetWorld());
	if (!Unlocks || Amount <= 0) return NSLOCTEXT("PioneerToolkit", "T_Not_available", "Not available");
	Unlocks->UnlockInventorySlots(Amount);
	ActionDone = Amount;
	return FText::Format(NSLOCTEXT("PioneerToolkit", "T_N_inventory_slots", "+{0} inventory slots"), FText::AsNumber(Amount));
}

int32 APTSubsystem::GetInventorySlotCount() const
{
	const AFGCharacterPlayer* Player = GetPlayer();
	const UFGInventoryComponent* Inventory = Player ? Player->GetInventory() : nullptr;
	return Inventory ? Inventory->GetSizeLinear() : 0;
}

void APTSubsystem::ToggleFavoriteItem(const FString& ClassName)
{
	if (ClassName.IsEmpty()) return;
	if (Settings.FavoriteItems.Remove(ClassName) == 0) Settings.FavoriteItems.Add(ClassName);
	++FavoritesRevision;
	Settings.Save();
	SyncListWidgets();
}

bool APTSubsystem::SetFavoriteItemOrder(const TArray<FString>& Order)
{
	// only favorites, each once; any not in Order stay at the end
	TArray<FString> Sorted;
	for (const FString& ClassName : Order)
	{
		if (Settings.FavoriteItems.Contains(ClassName)) Sorted.AddUnique(ClassName);
	}
	for (const FString& ClassName : Settings.FavoriteItems) Sorted.AddUnique(ClassName);
	if (Sorted == Settings.FavoriteItems) return false;
	Settings.FavoriteItems = MoveTemp(Sorted);
	++FavoritesRevision;
	Settings.Save();
	SyncListWidgets();
	return true;
}

