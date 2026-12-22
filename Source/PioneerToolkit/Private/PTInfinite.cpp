// Fill / trash buttons: a slot (or a whole container) is kept full or kept empty every tick.
// The buttons themselves are drawn by SPTInfButtons on top of the machine / container window.

#include "PTPerf.h"
#include "PTSubsystem.h"
#include "PTGameAccess.h"
#include "PTRemoteCallObject.h"
#include "Buildables/FGBuildableDockingStation.h"
#include "Buildables/FGBuildableTrainPlatform.h"
#include "PTLog.h"

#include "Buildables/FGBuildable.h"
#include "Buildables/FGBuildableFactory.h"
#include "Buildables/FGBuildableGeneratorFuel.h"
#include "Buildables/FGBuildableGeneratorNuclear.h"
#include "Buildables/FGBuildableResourceExtractorBase.h"
#include "FGBuildablePowerBooster.h"
#include "Buildables/FGBuildableManufacturer.h"
#include "Buildables/FGBuildableStorage.h"
#include "Dom/JsonObject.h"
#include "FGGameState.h"
#include "FGVehicle.h"
#include "FGInventoryComponent.h"
#include "FGRecipe.h"
#include "Misc/App.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Resources/FGItemDescriptor.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "FGFactoryConnectionComponent.h"
#include "Misc/ScopeRWLock.h"
#include <atomic>
#include "Patching/NativeHookManager.h"
#include "PTSafeFile.h"
#include "Engine/World.h"

// Trash on an output: belts pull a finished item out of the machine in the factory tick, before the game thread
// can delete it (nuclear waste leaves the plant at once). A hook on the pull drops items that are set to trash.
// Read from the factory threads, written on the game thread: guarded by a lock.
namespace PTTrashOutputs
{
	FRWLock Lock;
	/** (building, item class); item class nullptr = everything of that building (containers) */
	TSet<TPair<const AActor*, const UClass*>> Entries;
	std::atomic<bool> bAny{ false };

	bool IsTrashed(const AActor* Building, const UClass* Item)
	{
		if (!bAny.load(std::memory_order_relaxed) || !Building) return false;
		FReadScopeLock ReadLock(Lock);
		return Entries.Contains(TPair<const AActor*, const UClass*>(Building, Item)) || Entries.Contains(TPair<const AActor*, const UClass*>(Building, nullptr));
	}
}

/** world end: the list holds that world's buildings (raw pointers), the next world builds its own in TickInf */
void PT_ClearTrashOutputs()
{
	FWriteScopeLock WriteLock(PTTrashOutputs::Lock);
	PTTrashOutputs::Entries.Reset();
	PTTrashOutputs::bAny.store(false, std::memory_order_relaxed);
}

void PT_InstallTrashOutputHook()
{
#if !WITH_EDITOR
	SUBSCRIBE_METHOD(UFGFactoryConnectionComponent::Factory_GrabOutput, [](auto& Scope, UFGFactoryConnectionComponent* Self, FInventoryItem& OutItem, float& OutOffsetBeyond, TSubclassOf<UFGItemDescriptor> Type)
	{
		if (!PTTrashOutputs::bAny.load(std::memory_order_relaxed) || !Self) return;
		const bool bGrabbed = Scope(Self, OutItem, OutOffsetBeyond, Type);
		PTPerf::FScope PerfScope(PTPerf::HookTrash); // only our part, not the game's grab
		// the item left the machine: if it is set to trash, it is gone instead of on the belt
		const bool bTrash = bGrabbed && PTTrashOutputs::IsTrashed(Self->GetOwner(), OutItem.GetItemClass());
		Scope.Override(bGrabbed && !bTrash);
	});
#endif
}

namespace
{
	// wheeled vehicles by reflection: their header pulls in the Chaos vehicle plugin
	UClass* WheeledVehicleClass()
	{
		static TWeakObjectPtr<UClass> Class = FindObject<UClass>(nullptr, TEXT("/Script/FactoryGame.FGWheeledVehicle"));
		return Class.Get();
	}

	UFGInventoryComponent* VehicleFuelInventory(const AActor* Vehicle)
	{
		UClass* Class = WheeledVehicleClass();
		if (!Vehicle || !Class || !Vehicle->IsA(Class)) return nullptr;
		static const FObjectPropertyBase* Prop = FindFProperty<FObjectPropertyBase>(Class, TEXT("mFuelInventory"));
		return Prop ? Cast<UFGInventoryComponent>(Prop->GetObjectPropertyValue_InContainer(Vehicle)) : nullptr;
	}

	FString InfFile()
	{
		return FPaths::ProjectSavedDir() / TEXT("PioneerToolkit_FillTrash.json");
	}

	/** what a manufacturer slot is meant for: recipe ingredient (input) or product (output) */
	TSubclassOf<UFGItemDescriptor> RecipeItemForSlot(const UFGInventoryComponent* Inventory, int32 Slot)
	{
		const AFGBuildableManufacturer* Manufacturer = Inventory ? Cast<AFGBuildableManufacturer>(Inventory->GetOwner()) : nullptr;
		if (!Manufacturer || !Manufacturer->GetCurrentRecipe()) return nullptr;
		TArray<FItemAmount> Items;
		if (Inventory == Manufacturer->GetInputInventory()) Items = UFGRecipe::GetIngredients(Manufacturer, Manufacturer->GetCurrentRecipe());
		else if (Inventory == Manufacturer->GetOutputInventory()) Items = UFGRecipe::GetProducts(Manufacturer->GetCurrentRecipe());
		return Items.IsValidIndex(Slot) ? Items[Slot].ItemClass : nullptr;
	}

	void FillIndex(UFGInventoryComponent* Inventory, int32 Index, TSubclassOf<UFGItemDescriptor> Item)
	{
		if (!Inventory || !Item || !Inventory->IsValidIndex(Index)) return;
		FInventoryStack Stack;
		Inventory->GetStackFromIndex(Index, Stack);
		if (Stack.HasItems() && Stack.Item.GetItemClass() != Item) return;
		if (!Stack.HasItems() && !Inventory->IsItemAllowed(Item, Index)) return;
		const int32 Max = Inventory->GetSlotSize(Index, Item);
		const int32 Have = Stack.HasItems() ? Stack.NumItems : 0;
		if (Max > Have) Inventory->AddStackToIndex(Index, FInventoryStack(Max - Have, Item), true);
	}
}

bool APTSubsystem::CanUseInf(AActor* Building) const
{
	if (!Building) return false;
	// wheeled vehicles: fuel only. Trains run on power, extractors (miners, water, oil, wells) get nothing.
	if (!Building->IsA<AFGBuildable>() && !IsInfVehicle(Building)) return false;
	if (Building->IsA<AFGBuildableResourceExtractorBase>()) return false;
	// train stations and freight platforms: no buttons (loaded and unloaded by trains)
	if (Building->IsA<AFGBuildableTrainPlatform>()) return false;
	const FString ClassName = Building->GetClass()->GetName();
	for (const TCHAR* Skip : { TEXT("TradingPost"), TEXT("SpaceElevator"), TEXT("MAM"), TEXT("BlueprintDesigner"), TEXT("ResourceSink") })
	{
		if (ClassName.Contains(Skip)) return false;
	}
	TArray<UFGInventoryComponent*> Inventories;
	GetInfInventories(Building, Inventories);
	return Inventories.Num() > 0;
}

bool APTSubsystem::IsInfVehicle(const AActor* Building) const
{
	UClass* Class = WheeledVehicleClass();
	return Building && Class && Building->IsA(Class);
}

bool APTSubsystem::IsInfWholeInventory(AActor* Building) const
{
	return Building && Building->IsA<AFGBuildableStorage>();
}

void APTSubsystem::GetInfInventories(AActor* Building, TArray<UFGInventoryComponent*>& Out) const
{
	Out.Reset();
	if (!Building) return;
	if (IsInfVehicle(Building))
	{
		if (UFGInventoryComponent* Fuel = VehicleFuelInventory(Building)) Out.Add(Fuel);
		return;
	}
	if (const AFGBuildableGeneratorFuel* Generator = Cast<AFGBuildableGeneratorFuel>(Building))
	{
		if (Generator->GetFuelInventory()) Out.Add(Generator->GetFuelInventory());
		if (const AFGBuildableGeneratorNuclear* Nuclear = Cast<AFGBuildableGeneratorNuclear>(Building))
		{
			if (Nuclear->GetWasteInventory()) Out.Add(Nuclear->GetWasteInventory());
		}
		return;
	}
	if (const AFGBuildablePowerBooster* Booster = Cast<AFGBuildablePowerBooster>(Building))
	{
		if (Booster->GetFuelInventory()) Out.Add(Booster->GetFuelInventory());
		return;
	}
	// truck / drone station: only the fuel slot (the storage is loaded and unloaded by vehicles)
	if (const AFGBuildableDockingStation* Dock = Cast<AFGBuildableDockingStation>(Building))
	{
		if (Dock->GetFuelInventory()) Out.Add(Dock->GetFuelInventory());
		return;
	}
	const AFGBuildableFactory* Factory = Cast<AFGBuildableFactory>(Building);
	const UFGInventoryComponent* Potential = Factory ? Factory->GetPotentialInventory() : nullptr;
	TArray<UFGInventoryComponent*> Components;
	Building->GetComponents<UFGInventoryComponent>(Components);
	for (UFGInventoryComponent* Inventory : Components)
	{
		if (Inventory && Inventory != Potential && Inventory->GetSizeLinear() > 0) Out.Add(Inventory);
	}
}

int32 APTSubsystem::FindInf(const UFGInventoryComponent* Inventory, int32 Slot) const
{
	for (int32 i = 0; i < InfEntries.Num(); ++i)
	{
		if (InfEntries[i].Inventory.Get() == Inventory && InfEntries[i].Slot == Slot) return i;
	}
	return INDEX_NONE;
}

EPTInfMode APTSubsystem::GetInfMode(UFGInventoryComponent* Inventory, int32 Slot) const
{
	const int32 Index = FindInf(Inventory, Slot);
	return Index == INDEX_NONE ? EPTInfMode::None : InfEntries[Index].Mode;
}

TSubclassOf<UFGItemDescriptor> APTSubsystem::GetInfItem(UFGInventoryComponent* Inventory, int32 Slot) const
{
	if (!Inventory) return nullptr;
	const TPair<TWeakObjectPtr<UFGInventoryComponent>, int32> Key(Inventory, Slot);
	if (const TSubclassOf<UFGItemDescriptor>* Chosen = InfChosen.Find(Key))
	{
		if (*Chosen) return *Chosen;
	}

	// what is in it right now: remembered until something else shows up
	TSubclassOf<UFGItemDescriptor> Current = nullptr;
	if (Slot < 0)
	{
		const int32 First = Inventory->GetFirstIndexWithItem();
		if (First != INDEX_NONE) Current = Inventory->GetItemClassAtIndex(First);
	}
	else if (Inventory->IsValidIndex(Slot))
	{
		Current = Inventory->GetItemClassAtIndex(Slot);
	}
	if (Current)
	{
		InfSeen.Add(Key, Current);
		return Current;
	}

	// empty: what the slot is meant for (machine filter / recipe)
	if (Slot >= 0 && Inventory->IsValidIndex(Slot))
	{
		if (TSubclassOf<UFGItemDescriptor> Allowed = Inventory->GetAllowedItemOnIndex(Slot)) return Allowed;
		if (TSubclassOf<UFGItemDescriptor> FromRecipe = RecipeItemForSlot(Inventory, Slot)) return FromRecipe;
		// generator water slot
		if (const AFGBuildableGeneratorFuel* Generator = Cast<AFGBuildableGeneratorFuel>(Inventory->GetOwner()))
		{
			if (Inventory == Generator->GetFuelInventory() && Slot == Generator->GetSupplementalResourceInventoryIndex() && Generator->GetSupplementalResourceClass())
			{
				return Generator->GetSupplementalResourceClass();
			}
		}
	}
	if (const TSubclassOf<UFGItemDescriptor>* Seen = InfSeen.Find(Key))
	{
		if (*Seen) return *Seen;
	}
	const int32 Index = FindInf(Inventory, Slot);
	if (Index != INDEX_NONE && InfEntries[Index].Item) return InfEntries[Index].Item;
	// only one possible item (e.g. Alien Power Augmenter): suggest it
	if (const TArray<TSubclassOf<UFGItemDescriptor>>* Cached = InfCandidateCache.Find(Key))
	{
		if (Cached->Num() == 1) return (*Cached)[0];
	}
	return nullptr;
}

void APTSubsystem::GetInfCandidates(UFGInventoryComponent* Inventory, int32 Slot, TArray<TSubclassOf<UFGItemDescriptor>>& Out)
{
	Out.Reset();
	if (!Inventory || !Inventory->IsValidIndex(Slot)) return;
	const TPair<TWeakObjectPtr<UFGInventoryComponent>, int32> Key(Inventory, Slot);
	if (const TArray<TSubclassOf<UFGItemDescriptor>>* Cached = InfCandidateCache.Find(Key))
	{
		Out = *Cached;
		return;
	}
	TArray<TPair<FString, TSubclassOf<UFGItemDescriptor>>> Sorted;
	auto AddItem = [&Sorted](TSubclassOf<UFGItemDescriptor> Item)
	{
		if (!Item) return;
		for (const TPair<FString, TSubclassOf<UFGItemDescriptor>>& Pair : Sorted) if (Pair.Value == Item) return;
		Sorted.Emplace(UFGItemDescriptor::GetItemName(Item).ToString(), Item);
	};

	AActor* SlotOwner = Inventory->GetOwner();
	if (AFGBuildableGeneratorFuel* Generator = Cast<AFGBuildableGeneratorFuel>(SlotOwner))
	{
		// the generator's own fuel list (solid and liquid fuels, rods, ...)
		for (const TSubclassOf<UFGItemDescriptor>& Item : Generator->GetAvailableFuelClasses(nullptr)) AddItem(Item);
		for (const TSoftClassPtr<UFGItemDescriptor>& Soft : Generator->GetDefaultFuelClasses()) AddItem(Soft.LoadSynchronous());
	}
	else
	{
		const bool bBooster = SlotOwner && SlotOwner->IsA<AFGBuildablePowerBooster>();
		for (const FPTItemEntry& Entry : GetItemList())
		{
			if (!Entry.Class || !Inventory->IsItemAllowed(Entry.Class, Slot)) continue;
			if (!bBooster && UFGItemDescriptor::GetEnergyValue(Entry.Class) <= 0.f) continue; // fuels only
			AddItem(Entry.Class);
		}
	}
	Sorted.Sort([](const TPair<FString, TSubclassOf<UFGItemDescriptor>>& A, const TPair<FString, TSubclassOf<UFGItemDescriptor>>& B) { return A.Key < B.Key; });
	for (const TPair<FString, TSubclassOf<UFGItemDescriptor>>& Pair : Sorted) Out.Add(Pair.Value);
	InfCandidateCache.Add(Key, Out);
}

TSubclassOf<UFGItemDescriptor> APTSubsystem::GetInfChosen(UFGInventoryComponent* Inventory, int32 Slot) const
{
	const TSubclassOf<UFGItemDescriptor>* Chosen = InfChosen.Find(TPair<TWeakObjectPtr<UFGInventoryComponent>, int32>(Inventory, Slot));
	return Chosen ? *Chosen : nullptr;
}

void APTSubsystem::SetInfChosen(UFGInventoryComponent* Inventory, int32 Slot, TSubclassOf<UFGItemDescriptor> Item)
{
	if (!Inventory) return;
	if (Item && BlockedByHost(EPTPerm::FillTrash)) return;
	if (IsJoinedClient())
	{
		// the host keeps the jobs; ours follow from the server (PullInfState)
		if (UPTRemoteCallObject* Rco = GetServerRco()) Rco->Server_SetInfChosen(Inventory, Slot, Item);
	}
	const TPair<TWeakObjectPtr<UFGInventoryComponent>, int32> Key(Inventory, Slot);
	if (Item) InfChosen.Add(Key, Item);
	else InfChosen.Remove(Key);
	const int32 Index = FindInf(Inventory, Slot);
	if (Index != INDEX_NONE)
	{
		InfEntries[Index].bChosen = Item != nullptr;
		if (Item) { InfEntries[Index].Item = Item; InfEntries[Index].ItemPath.Reset(); }
		SaveInf();
	}
}

void APTSubsystem::SetInfMode(UFGInventoryComponent* Inventory, int32 Slot, EPTInfMode Mode)
{
	if (!Inventory) return;
	if (Mode != EPTInfMode::None && BlockedByHost(EPTPerm::FillTrash)) return; // stopping always works
	if (IsJoinedClient())
	{
		// the host fills / empties; the list here is updated right away and then follows the server (PullInfState)
		if (UPTRemoteCallObject* Rco = GetServerRco()) Rco->Server_SetInfMode(Inventory, Slot, (uint8)Mode);
		else return;
	}
	const int32 Index = FindInf(Inventory, Slot);
	if (Mode == EPTInfMode::None)
	{
		if (Index != INDEX_NONE) InfEntries.RemoveAt(Index);
	}
	else
	{
		FPTInfEntry& Entry = Index != INDEX_NONE ? InfEntries[Index] : InfEntries.AddDefaulted_GetRef();
		Entry.Building = Inventory->GetOwner();
		Entry.Inventory = Inventory;
		Entry.Path = Inventory->GetOwner() ? Inventory->GetOwner()->GetPathName() : FString();
		Entry.InventoryName = Inventory->GetFName();
		Entry.Slot = Slot;
		Entry.Mode = Mode;
		if (TSubclassOf<UFGItemDescriptor> Item = GetInfItem(Inventory, Slot)) Entry.Item = Item;
		Entry.bChosen = GetInfChosen(Inventory, Slot) != nullptr;
		if (Entry.Mode == EPTInfMode::Fill && !IsJoinedClient()) FillInf(Entry);
	}
	UE_LOG(LogPioneerToolkit, Display, TEXT("Fill/trash: %s %s slot %d -> %d"), *GetNameSafe(Inventory->GetOwner()), *Inventory->GetName(), Slot, (int32)Mode);
	if (!bInfBatch) SaveInf();
}

void APTSubsystem::StopInfJobs(const TArray<TPair<TWeakObjectPtr<UFGInventoryComponent>, int32>>& Jobs)
{
	bInfBatch = true;
	for (const TPair<TWeakObjectPtr<UFGInventoryComponent>, int32>& Job : Jobs)
	{
		if (UFGInventoryComponent* Inventory = Job.Key.Get()) SetInfMode(Inventory, Job.Value, EPTInfMode::None);
	}
	bInfBatch = false;
	SaveInf(); // once for all of them
}

int32 APTSubsystem::GetInfCount(EPTInfMode Mode) const
{
	int32 Count = 0;
	for (const FPTInfEntry& Entry : InfEntries) if (Entry.Mode == Mode) ++Count;
	for (const FPTInfEntry& Entry : InfPending) if (Entry.Mode == Mode) ++Count;
	return Count;
}

void APTSubsystem::ClearInfAll()
{
	if (IsJoinedClient())
	{
		if (UPTRemoteCallObject* Rco = GetServerRco()) Rco->Server_Action((uint8)EPTAction::ClearFillTrash, nullptr, 0);
		else return;
	}
	InfEntries.Reset();
	InfPending.Reset();
	SaveInf();
}

FText APTSubsystem::GetInfBuildingName(const AActor* Building) const
{
	if (!Building) return FText::GetEmpty();
	TSubclassOf<UFGItemDescriptor> Descriptor;
	if (const AFGBuildable* Buildable = Cast<AFGBuildable>(Building)) Descriptor = Buildable->GetBuiltWithDescriptor();
	else if (const AFGVehicle* Vehicle = Cast<AFGVehicle>(Building)) Descriptor = Vehicle->GetBuiltWithDescriptor();
	if (Descriptor)
	{
		const FText Name = UFGItemDescriptor::GetItemName(Descriptor);
		if (!Name.IsEmpty()) return Name;
	}
	return FText::AsCultureInvariant(Building->GetClass()->GetName()); // no descriptor: class name as a last resort
}

void APTSubsystem::FillInf(FPTInfEntry& Entry)
{
	UFGInventoryComponent* Inventory = Entry.Inventory.Get();
	if (!Inventory) return;
	if (TSubclassOf<UFGItemDescriptor> Item = GetInfItem(Inventory, Entry.Slot))
	{
		if (Item != Entry.Item) { Entry.Item = Item; Entry.ItemPath.Reset(); ++InfRevision; }
	}
	if (!Entry.Item) return;

	if (Entry.Slot < 0)
	{
		// container: every slot a full stack of that item
		for (int32 i = 0; i < Inventory->GetSizeLinear(); ++i) FillIndex(Inventory, i, Entry.Item);
	}
	else
	{
		if (Entry.bChosen && Inventory->IsValidIndex(Entry.Slot))
		{
			const TSubclassOf<UFGItemDescriptor> Current = Inventory->GetItemClassAtIndex(Entry.Slot);
			if (Current && Current != Entry.Item) Inventory->RemoveAllFromIndex(Entry.Slot);
		}
		FillIndex(Inventory, Entry.Slot, Entry.Item);
	}
}

void APTSubsystem::TickInf()
{
	PTPerf::FScope PerfScope(PTPerf::Inf);
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_Client) return;

	// the saved list belongs to the session; the session name is known a bit after loading
	if (InfSession.IsEmpty())
	{
		const AFGGameState* GameState = World->GetGameState<AFGGameState>();
		const FString SessionName = FPTGameAccess::GetSessionName(GameState);
		if (!SessionName.IsEmpty())
		{
			InfSession = SessionName;
			LoadInf();
		}
	}

	// saved entries: find the buildings once they are loaded
	if (InfPending.Num() > 0)
	{
		InfResolveTimer -= FApp::GetDeltaTime();
		if (InfResolveTimer <= 0.f)
		{
			InfResolveTimer = 1.f;
			++InfResolveTries;
			for (int32 i = InfPending.Num() - 1; i >= 0; --i)
			{
				FPTInfEntry& Pending = InfPending[i];
				AActor* Building = FindObject<AActor>(nullptr, *Pending.Path);
				if (!Building) continue;
				TArray<UFGInventoryComponent*> Inventories;
				GetInfInventories(Building, Inventories);
				bool bFound = false;
				for (UFGInventoryComponent* Inventory : Inventories)
				{
					if (Inventory->GetFName() != Pending.InventoryName) continue;
					Pending.Building = Building;
					Pending.Inventory = Inventory;
					if (!Pending.ItemPath.IsEmpty()) Pending.Item = LoadClass<UFGItemDescriptor>(nullptr, *Pending.ItemPath);
					if (Pending.bChosen && Pending.Item) InfChosen.Add(TPair<TWeakObjectPtr<UFGInventoryComponent>, int32>(Inventory, Pending.Slot), Pending.Item);
					if (FindInf(Inventory, Pending.Slot) == INDEX_NONE) InfEntries.Add(Pending);
					bFound = true;
					break;
				}
				if (!bFound) continue; // building there, its inventory not (yet): stays waiting like a missing building
				InfPending.RemoveAt(i);
				++InfRevision;
			}
			if (InfResolveTries > 120 && InfPending.Num() > 0)
			{
				UE_LOG(LogPioneerToolkit, Display, TEXT("Fill/trash: %d saved entries not found (buildings removed?)"), InfPending.Num());
				InfPending.Reset();
				SaveInf();
			}
		}
	}

	if (InfSeen.Num() > 256)
	{
		for (auto It = InfSeen.CreateIterator(); It; ++It) if (!It->Key.Key.IsValid()) It.RemoveCurrent();
	}
	if (InfChosen.Num() > 256)
	{
		for (auto It = InfChosen.CreateIterator(); It; ++It) if (!It->Key.Key.IsValid()) It.RemoveCurrent(); // dismantled
	}

	bool bRemoved = false;
	for (int32 i = InfEntries.Num() - 1; i >= 0; --i)
	{
		FPTInfEntry& Entry = InfEntries[i];
		UFGInventoryComponent* Inventory = Entry.Inventory.Get();
		if (!Inventory || !Entry.Building.IsValid())
		{
			InfEntries.RemoveAt(i); // dismantled
			bRemoved = true;
			continue;
		}
		if (Entry.Mode == EPTInfMode::Fill)
		{
			FillInf(Entry);
		}
		else if (Entry.Mode == EPTInfMode::Trash)
		{
			if (Entry.Slot < 0)
			{
				if (!Inventory->IsEmpty()) Inventory->Empty();
			}
			else if (Inventory->IsValidIndex(Entry.Slot) && Inventory->IsSomethingOnIndex(Entry.Slot))
			{
				Inventory->RemoveAllFromIndex(Entry.Slot);
			}
		}
	}
	if (bRemoved) SaveInf();

	// what the belts may not pull out (see PTTrashOutputs)
	TSet<TPair<const AActor*, const UClass*>> Trash;
	for (const FPTInfEntry& Entry : InfEntries)
	{
		if (Entry.Mode != EPTInfMode::Trash || !Entry.Building.IsValid() || !Entry.Inventory.IsValid()) continue;
		const UClass* Item = Entry.Slot < 0 ? nullptr : GetInfItem(Entry.Inventory.Get(), Entry.Slot).Get();
		if (Entry.Slot >= 0 && !Item)
		{
			// item not known yet (nuclear waste never shows up in the window): an output inventory with a single slot
			// only ever holds one product, so everything of this building that leaves through a belt is meant
			const AFGBuildableGeneratorNuclear* Nuclear = Cast<AFGBuildableGeneratorNuclear>(Entry.Building.Get());
			if (!Nuclear || Entry.Inventory.Get() != Nuclear->GetWasteInventory()) continue;
		}
		Trash.Add(TPair<const AActor*, const UClass*>(Entry.Building.Get(), Item));
	}
	{
		FWriteScopeLock WriteLock(PTTrashOutputs::Lock);
		PTTrashOutputs::Entries = MoveTemp(Trash);
		PTTrashOutputs::bAny.store(PTTrashOutputs::Entries.Num() > 0, std::memory_order_relaxed);
	}
}

void APTSubsystem::LoadInf()
{
	InfPending.Reset();
	InfResolveTries = 0;
	++InfRevision;
	TSharedPtr<FJsonObject> Root;
	if (PTSafeFile::LoadJsonObject(InfFile(), Root) != PTSafeFile::EResult::Ok) return; // a broken file is kept as a copy
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (!Root->TryGetArrayField(InfSession, List)) return;
	for (const TSharedPtr<FJsonValue>& Value : *List)
	{
		const TSharedPtr<FJsonObject> Obj = Value.IsValid() ? Value->AsObject() : nullptr;
		if (!Obj.IsValid()) continue;
		FPTInfEntry Entry;
		Entry.Path = Obj->GetStringField(TEXT("building"));
		Entry.InventoryName = FName(*Obj->GetStringField(TEXT("inventory")));
		Entry.Slot = (int32)Obj->GetNumberField(TEXT("slot"));
		Entry.Mode = (EPTInfMode)FMath::Clamp((int32)Obj->GetNumberField(TEXT("mode")), 0, 2);
		Obj->TryGetStringField(TEXT("item"), Entry.ItemPath);
		Obj->TryGetBoolField(TEXT("chosen"), Entry.bChosen);
		if (Entry.Mode != EPTInfMode::None && !Entry.Path.IsEmpty()) InfPending.Add(Entry);
	}
	UE_LOG(LogPioneerToolkit, Display, TEXT("Fill/trash: %d saved entries for session '%s'"), InfPending.Num(), *InfSession);
}

void APTSubsystem::SaveInf()
{
	++InfRevision; // called after every change of the list (fill / trash panel follows it)
	PushInfState(); // multiplayer: the clients' buttons and list
	if (InfSession.IsEmpty()) return;
	// the file holds every session's jobs: only ours are replaced
	TSharedPtr<FJsonObject> Root;
	switch (PTSafeFile::LoadJsonObject(InfFile(), Root))
	{
	case PTSafeFile::EResult::Ok: break;
	case PTSafeFile::EResult::Unreadable: return; // would lose the other sessions: next change tries again
	default: Root = MakeShared<FJsonObject>(); break; // missing, or broken (a copy was kept)
	}
	TArray<TSharedPtr<FJsonValue>> List;
	auto Add = [&List](const FPTInfEntry& Entry)
	{
		TSharedPtr<FJsonObject> Obj = MakeShared<FJsonObject>();
		Obj->SetStringField(TEXT("building"), Entry.Path);
		Obj->SetStringField(TEXT("inventory"), Entry.InventoryName.ToString());
		Obj->SetNumberField(TEXT("slot"), Entry.Slot);
		Obj->SetNumberField(TEXT("mode"), (int32)Entry.Mode);
		const FString ItemPath = Entry.Item ? Entry.Item->GetPathName() : Entry.ItemPath;
		if (!ItemPath.IsEmpty()) Obj->SetStringField(TEXT("item"), ItemPath);
		if (Entry.bChosen) Obj->SetBoolField(TEXT("chosen"), true);
		List.Add(MakeShared<FJsonValueObject>(Obj));
	};
	for (const FPTInfEntry& Entry : InfEntries) Add(Entry);
	for (const FPTInfEntry& Entry : InfPending) Add(Entry);
	if (List.Num() > 0) Root->SetArrayField(InfSession, List);
	else Root->RemoveField(InfSession);

	FString Out;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Out);
	FJsonSerializer::Serialize(Root.ToSharedRef(), Writer);
	PTSafeFile::SaveText(InfFile(), Out);
}

void APTSubsystem::SetInfButtons(bool bEnable)
{
	if (ForwardGlobal(EPTGlobal::InfButtons, bEnable ? 1.f : 0.f)) return;
	Settings.bInfButtons = bEnable;
	Settings.Save();
	PushServerState();
}
