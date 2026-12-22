// "Train stations keep running" (Factory page, Vehicles card): freight platforms (items and fluids) keep taking in and
// giving out over their belts / pipes while a train is loaded or unloaded.
//
// The game (read from its DLL, build 588266): AFGBuildableTrainPlatformCargo::ShouldLockIncomingOutgoing() is true while
// the docking status is WaitingToStart, Loading, Unloading or WaitingForTransfer. It is inlined into the five functions
// that move items: Factory_CollectInput, Factory_PullPipeInput, Factory_PushPipeOutput, Factory_PeekOutput and
// Factory_GrabOutput, so it can not be hooked itself. The cargo changes hands in one go on the game thread at the end of
// the crane animation (TransferInventory), stack by stack, each only if it fits: it copes with what the belts did before.
// Vehicle stations (AFGBuildableDockingStation) have no such lock, their belts and pipes always run: nothing to do there.
//
// Only the server moves items. Nothing is saved with the game: off (or without the mod) the platforms lock again.

#include "PTGameAccess.h"
#include "PTSubsystem.h"
#include "PTCompat.h"
#include "PTRemoteCallObject.h"
#include "PTLog.h"
#include "Patching/NativeHookManager.h"
#include "Buildables/FGBuildableTrainPlatformCargo.h"
#include "FGFactoryConnectionComponent.h"
#include "FGInventoryComponent.h"
#include <atomic>

namespace
{
	/** set on the game thread, read on the factory threads */
	std::atomic<bool> GTrainStationsRun{ false };

	/** the switch is on and the game would lock this platform's belts and pipes right now */
	bool TrainStations_IsLocked(const AFGBuildableTrainPlatformCargo* Platform)
	{
		if (!GTrainStationsRun.load(std::memory_order_relaxed) || !Platform || PTCompat::IsOff(EPTCompat::TrainStations)) return false;
		switch (Platform->GetDockingStatus())
		{
		case ETrainPlatformDockingStatus::ETPDS_WaitingToStart:
		case ETrainPlatformDockingStatus::ETPDS_Loading:
		case ETrainPlatformDockingStatus::ETPDS_Unloading:
		case ETrainPlatformDockingStatus::ETPDS_WaitingForTransfer: return true;
		default: return false;
		}
	}

	/** the stack the game would give out next: the last slot with something in it */
	int32 TrainStations_FindOutput(const UFGInventoryComponent* Inventory, FInventoryStack& OutStack)
	{
		if (!IsValid(Inventory)) return INDEX_NONE;
		for (int32 i = Inventory->GetSizeLinear() - 1; i >= 0; --i)
		{
			if (Inventory->GetStackFromIndex(i, OutStack) && OutStack.HasItems()) return i;
		}
		return INDEX_NONE;
	}
}

void FPTGameAccess::InstallTrainStationHooks()
{
#if !WITH_EDITOR
	// Taking in items, taking in and giving out fluids: only called from the platform's own factory tick (the game thread
	// waits meanwhile), so the status can read "nothing docked" for the length of the game's function.
	SUBSCRIBE_METHOD_VIRTUAL(AFGBuildableTrainPlatformCargo::Factory_CollectInput_Implementation, GetMutableDefault<AFGBuildableTrainPlatformCargo>(), [](auto& Scope, AFGBuildableTrainPlatformCargo* Self)
	{
		if (!TrainStations_IsLocked(Self)) return;
		const ETrainPlatformDockingStatus Status = Self->mPlatformDockingStatus;
		Self->mPlatformDockingStatus = ETrainPlatformDockingStatus::ETPDS_None;
		Scope(Self);
		Self->mPlatformDockingStatus = Status;
	});
	SUBSCRIBE_METHOD_VIRTUAL(AFGBuildableTrainPlatformCargo::Factory_PullPipeInput_Implementation, GetMutableDefault<AFGBuildableTrainPlatformCargo>(), [](auto& Scope, AFGBuildableTrainPlatformCargo* Self, float DeltaTime)
	{
		if (!TrainStations_IsLocked(Self)) return;
		const ETrainPlatformDockingStatus Status = Self->mPlatformDockingStatus;
		Self->mPlatformDockingStatus = ETrainPlatformDockingStatus::ETPDS_None;
		Scope(Self, DeltaTime);
		Self->mPlatformDockingStatus = Status;
	});
	SUBSCRIBE_METHOD_VIRTUAL(AFGBuildableTrainPlatformCargo::Factory_PushPipeOutput_Implementation, GetMutableDefault<AFGBuildableTrainPlatformCargo>(), [](auto& Scope, AFGBuildableTrainPlatformCargo* Self, float DeltaTime)
	{
		if (!TrainStations_IsLocked(Self)) return;
		const ETrainPlatformDockingStatus Status = Self->mPlatformDockingStatus;
		Self->mPlatformDockingStatus = ETrainPlatformDockingStatus::ETPDS_None;
		Scope(Self, DeltaTime);
		Self->mPlatformDockingStatus = Status;
	});

	// Giving out items: called by the belts, two belts of one platform can be on two threads. The status must not be
	// touched here (one could put back the other's "nothing docked" for good), so the game's few steps are done directly.
	SUBSCRIBE_METHOD_VIRTUAL(AFGBuildableTrainPlatformCargo::Factory_PeekOutput_Implementation, GetMutableDefault<AFGBuildableTrainPlatformCargo>(), [](auto& Scope, const AFGBuildableTrainPlatformCargo* Self, const UFGFactoryConnectionComponent* Connection, TArray<FInventoryItem>& OutItems, TSubclassOf<UFGItemDescriptor> Type)
	{
		if (!Connection || !TrainStations_IsLocked(Self)) return;
		FInventoryStack Stack;
		const bool bFound = TrainStations_FindOutput(Self->GetInventory(), Stack) != INDEX_NONE;
		if (bFound) OutItems.Add(Stack.Item);
		Scope.Override(bFound);
	});
	SUBSCRIBE_METHOD_VIRTUAL(AFGBuildableTrainPlatformCargo::Factory_GrabOutput_Implementation, GetMutableDefault<AFGBuildableTrainPlatformCargo>(), [](auto& Scope, AFGBuildableTrainPlatformCargo* Self, UFGFactoryConnectionComponent* Connection, FInventoryItem& OutItem, float& OutOffsetBeyond, TSubclassOf<UFGItemDescriptor> Type)
	{
		if (!Connection || !TrainStations_IsLocked(Self)) return;
		FInventoryStack Stack;
		const int32 Index = TrainStations_FindOutput(Self->GetInventory(), Stack);
		if (Index != INDEX_NONE)
		{
			Self->GetInventory()->RemoveFromIndex(Index, 1);
			OutItem = Stack.Item;
			OutOffsetBeyond = 0.f;
		}
		Scope.Override(Index != INDEX_NONE);
	});
#endif
}

void APTSubsystem::SetTrainStationsRun(bool bEnable)
{
	if (Settings.bTrainStationsRun == bEnable) return;
	if (ForwardGlobal(EPTGlobal::TrainStationsRun, bEnable)) return;
	Settings.bTrainStationsRun = bEnable;
	Settings.Save();
	ApplyTrainStations();
}

void APTSubsystem::ApplyTrainStations()
{
	const bool bOn = !IsJoinedClient() && Settings.bTrainStationsRun; // the server moves the items
	if (GTrainStationsRun.exchange(bOn) == bOn) return;
	UE_LOG(LogPioneerToolkit, Display, TEXT("Train stations keep running while loading / unloading: %s"), bOn ? TEXT("on") : TEXT("off"));
}
