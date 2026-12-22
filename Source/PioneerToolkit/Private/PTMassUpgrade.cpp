#include "PTMassUpgrade.h"
#include "PTCompat.h"

#include "UObject/UObjectIterator.h"

#include "Buildables/FGBuildable.h"
#include "Buildables/FGBuildableConveyorAttachment.h"
#include "Buildables/FGBuildableConveyorBase.h"
#include "FGConveyorChainActor.h"
#include "Buildables/FGBuildableConveyorBelt.h"
#include "Buildables/FGBuildableConveyorLift.h"
#include "Buildables/FGBuildablePipeline.h"
#include "Buildables/FGBuildablePipelineAttachment.h"
#include "Buildables/FGBuildablePipelinePump.h"
#include "Buildables/FGBuildablePipeReservoir.h"
#include "Buildables/FGBuildablePowerPole.h"
#include "Buildables/FGBuildableStorage.h"
#include "Buildables/FGBuildableWire.h"
#include "AbstractInstanceManager.h"
#include "CollisionQueryParams.h"
#include "EngineUtils.h"
#include "Patching/NativeHookManager.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "Equipment/FGBuildGun.h"
#include "FGBuildableSubsystem.h"
#include "FGCentralStorageSubsystem.h"
#include "FGCharacterPlayer.h"
#include "FGCircuitConnectionComponent.h"
#include "FGFactoryConnectionComponent.h"
#include "FGInventoryComponent.h"
#include "FGInventoryLibrary.h"
#include "FGCrate.h"
#include "FGItemPickup_Spawnable.h"
#include "FGPipeConnectionComponent.h"
#include "FGPlayerController.h"
#include "FGPlayerState.h"
#include "FGPowerConnectionComponent.h"
#include "FGRecipe.h"
#include "Resources/FGBuildDescriptor.h"
#include "FGRecipeManager.h"
#include "Hologram/FGConveyorBeltHologram.h"
#include "Hologram/FGHologram.h"
#include "Hologram/FGPipelineHologram.h"
#include "ShoppingList/FGShoppingListComponent.h"
#include "ShoppingList/FGShoppingListObject.h"

#include "PTGameAccess.h"
#include "PTLog.h"
#include "PTSubsystem.h"
#include "GameFramework/PlayerController.h"
#include "Resources/FGItemDescriptor.h"
#include "Equipment/FGEquipment.h"
#include "FGInventoryComponentEquipment.h"
#include "PTPermissions.h"
#include "PTPerf.h"
#include "PTMassUpgradeUI.h"

#define LOCTEXT_NAMESPACE "PTMassUpgrade"

// ---------------------------------------------------------------- item and equipment

UPTUpgradeToolDescriptor::UPTUpgradeToolDescriptor()
{
	mUseDisplayNameAndDescription = true;
	mDisplayName = LOCTEXT("ToolName", "Mass Upgrade Tool");
	mDescription = LOCTEXT("ToolDesc", "Pioneer Toolkit. Hold it in your hands, aim at a belt, lift, pipe, pump or power pole and left click: everything connected can be changed to another tier at once.");
	mStackSize = EStackSize::SS_ONE;
	mForm = EResourceForm::RF_SOLID;
	mCanBeDiscarded = true;
	mEquipmentClass = nullptr; // borrowed from a game item in Setup
}

void UPTUpgradeToolDescriptor::Setup(UTexture2D* Texture)
{
	if (PTCompat::IsOff(EPTCompat::MassUpgrade)) return; // game update protection: the item fields may have changed
	UPTUpgradeToolDescriptor* Cdo = GetMutableDefault<UPTUpgradeToolDescriptor>();
	// the stack size is cached from a table when an item asset loads; a code-only item has to do it itself,
	// otherwise it counts as "stack size 0" and no inventory takes it
	Cdo->UpdateCachedStackSize();
	if (Cdo->mCachedStackSize <= 0) Cdo->mCachedStackSize = 1;
	if (Texture)
	{
		Cdo->mSmallIcon = Texture;
		Cdo->mPersistentBigIcon = Texture;
	}
	// hand tool with model and animations: the game's object scanner (else the coffee cup)
	if (!Cdo->mEquipmentClass)
	{
		const TCHAR* Donors[] = { TEXT("BP_EquipmentDescriptorObjectScanner_C"), TEXT("BP_EquipmentDescriptorCup_C") };
		for (const TCHAR* Donor : Donors)
		{
			for (TObjectIterator<UClass> It; It && !Cdo->mEquipmentClass; ++It)
			{
				if (It->GetName() != Donor || !It->IsChildOf(UFGEquipmentDescriptor::StaticClass()) || It->HasAnyClassFlags(CLASS_NewerVersionExists)) continue;
				Cdo->mEquipmentClass = UFGEquipmentDescriptor::GetEquipmentClass(TSubclassOf<UFGItemDescriptor>(*It));
			}
			if (Cdo->mEquipmentClass)
			{
				UE_LOG(LogPioneerToolkit, Display, TEXT("Mass upgrade tool uses %s (%s)"), Donor, *Cdo->mEquipmentClass->GetName());
				break;
			}
		}
		if (!Cdo->mEquipmentClass) UE_LOG(LogPioneerToolkit, Warning, TEXT("Mass upgrade tool: no game hand tool found to use"));
	}
}

bool UPTUpgradeToolDescriptor::IsUsable()
{
	return PTCompat::IsOn(EPTCompat::MassUpgrade) && GetDefault<UPTUpgradeToolDescriptor>()->mEquipmentClass != nullptr;
}

// ---------------------------------------------------------------- helpers

namespace
{
	constexpr int32 MuMaxParts = 20000;
	constexpr float MuReach = 10000.f; // cm

	/** class name without its tier: Build_ConveyorBeltMk3_C -> Build_ConveyorBelt_C */
	FString MuFamily(const UClass* Class)
	{
		FString Name = Class ? Class->GetName() : FString();
		for (int32 i = 0; i + 2 < Name.Len(); ++i)
		{
			if ((Name[i] == 'M' || Name[i] == 'm') && (Name[i + 1] == 'k' || Name[i + 1] == 'K') && FChar::IsDigit(Name[i + 2]))
			{
				int32 End = i + 2;
				while (End < Name.Len() && FChar::IsDigit(Name[End])) ++End;
				const int32 Begin = i > 0 && Name[i - 1] == '_' ? i - 1 : i;
				Name.RemoveAt(Begin, End - Begin);
				break;
			}
		}
		return Name;
	}

	/** buildable a recipe makes, or null (the game's own lookup asserts on recipes without a product) */
	UClass* MuBuiltClass(TSubclassOf<UFGRecipe> Recipe)
	{
		if (!Recipe) return nullptr;
		const TArray<FItemAmount> Products = UFGRecipe::GetProducts(Recipe);
		if (Products.Num() == 0 || !Products[0].ItemClass || !Products[0].ItemClass->IsChildOf(UFGBuildDescriptor::StaticClass())) return nullptr;
		UClass* Built = UFGBuildDescriptor::GetBuildClass(TSubclassOf<UFGBuildDescriptor>(Products[0].ItemClass.Get()));
		return Built && Built->IsChildOf(AFGBuildable::StaticClass()) ? Built : nullptr;
	}

	bool MuIsValve(const UClass* Class)
	{
		return Class && Class->GetName().Contains(TEXT("Valve"));
	}

	/** group a part (or a buildable class) belongs to; empty = not changed by the tool */
	FString MuGroupKey(const UClass* Class)
	{
		if (!Class) return FString();
		if (Class->IsChildOf(AFGBuildableConveyorBelt::StaticClass())) return TEXT("belt");
		if (Class->IsChildOf(AFGBuildableConveyorLift::StaticClass())) return TEXT("lift");
		if (Class->IsChildOf(AFGBuildablePipeline::StaticClass())) return TEXT("pipe");
		if (Class->IsChildOf(AFGBuildablePipelinePump::StaticClass())) return MuIsValve(Class) ? FString() : FString(TEXT("pump"));
		if (Class->IsChildOf(AFGBuildablePowerPole::StaticClass())) return TEXT("pole:") + MuFamily(Class);
		return FString();
	}

	FText MuGroupLabel(const FString& Key)
	{
		if (Key == TEXT("belt")) return LOCTEXT("GrpBelts", "Conveyor belts");
		if (Key == TEXT("lift")) return LOCTEXT("GrpLifts", "Conveyor lifts");
		if (Key == TEXT("pipe")) return LOCTEXT("GrpPipes", "Pipelines");
		if (Key == TEXT("pump")) return LOCTEXT("GrpPumps", "Pipeline pumps");
		if (Key.Contains(TEXT("WallDouble"))) return LOCTEXT("GrpWallDouble", "Double wall outlets");
		if (Key.Contains(TEXT("Wall"))) return LOCTEXT("GrpWall", "Wall outlets");
		if (Key.Contains(TEXT("Tower"))) return LOCTEXT("GrpTower", "Power towers");
		return LOCTEXT("GrpPoles", "Power poles");
	}

	int32 MuNetworkOf(const AActor* Actor)
	{
		if (Actor->IsA<AFGBuildableConveyorBase>() || Actor->IsA<AFGBuildableConveyorAttachment>()) return 0;
		if (Actor->IsA<AFGBuildablePipeline>() || Actor->IsA<AFGBuildablePipelineAttachment>()) return 1;
		if (Actor->IsA<AFGBuildablePowerPole>() || Actor->IsA<AFGBuildableWire>()) return 2;
		return -1;
	}

	/** neighbours of a part in its network */
	void MuNeighbours(AFGBuildable* Part, int32 Network, bool bCross, TArray<AFGBuildable*>& Out)
	{
		if (Network == 0)
		{
			TInlineComponentArray<UFGFactoryConnectionComponent*> Conns(Part);
			for (UFGFactoryConnectionComponent* C : Conns)
			{
				UFGFactoryConnectionComponent* Other = C ? C->GetConnection() : nullptr;
				AFGBuildable* Next = Other ? Cast<AFGBuildable>(Other->GetOwner()) : nullptr;
				if (!Next) continue;
				if (Next->IsA<AFGBuildableConveyorBase>()
					|| (bCross && (Next->IsA<AFGBuildableConveyorAttachment>() || Next->IsA<AFGBuildableStorage>())))
				{
					Out.Add(Next);
				}
			}
		}
		else if (Network == 1)
		{
			TInlineComponentArray<UFGPipeConnectionComponentBase*> Conns(Part);
			for (UFGPipeConnectionComponentBase* C : Conns)
			{
				UFGPipeConnectionComponentBase* Other = C ? C->GetConnection() : nullptr;
				AFGBuildable* Next = Other ? Cast<AFGBuildable>(Other->GetOwner()) : nullptr;
				if (!Next) continue;
				// pumps and valves sit inside the line; junctions and tanks only when crossing
				if (Next->IsA<AFGBuildablePipeline>() || Next->IsA<AFGBuildablePipelinePump>()
					|| (bCross && (Next->IsA<AFGBuildablePipelineAttachment>() || Next->IsA<AFGBuildablePipeReservoir>())))
				{
					Out.Add(Next);
				}
			}
		}
		else
		{
			TInlineComponentArray<UFGCircuitConnectionComponent*> Conns(Part);
			for (UFGCircuitConnectionComponent* C : Conns)
			{
				if (!C) continue;
				TArray<AFGBuildableWire*> Wires;
				C->GetWires(Wires);
				for (AFGBuildableWire* Wire : Wires)
				{
					if (!Wire) continue;
					for (int32 End = 0; End < 2; ++End)
					{
						UFGCircuitConnectionComponent* Other = Wire->GetConnection(End);
						AFGBuildable* Next = Other ? Cast<AFGBuildable>(Other->GetOwner()) : nullptr;
						if (Next && Next != Part && Next->IsA<AFGBuildablePowerPole>()) Out.Add(Next);
					}
				}
			}
		}
	}

	/** moves the connections of the old part to the new one (by component name, else by order) */
	template <typename TConn>
	bool MuMoveConnections(AFGBuildable* From, AFGBuildable* To)
	{
		bool bChanged = false;
		TInlineComponentArray<TConn*> Old(From);
		TInlineComponentArray<TConn*> New(To);
		for (int32 i = 0; i < Old.Num(); ++i)
		{
			TConn* O = Old[i];
			auto* Other = O ? O->GetConnection() : nullptr;
			if (!Other) continue;
			TConn* N = nullptr;
			for (TConn* C : New) if (C && C->GetFName() == O->GetFName()) { N = C; break; }
			if (!N && New.IsValidIndex(i)) N = New[i];
			if (!N || N->GetConnection()) continue;
			O->ClearConnection();
			N->SetConnection(Other);
			bChanged = true;
		}
		return bChanged;
	}

	/**
	 * Pumps cannot be upgraded through a hologram: the new pump is spawned in the same place, takes over the pipes,
	 * the power wires and the flow limit, then the old one goes.
	 */
	AFGBuildable* MuReplaceBySpawn(AFGBuildable* Part, TSubclassOf<UFGRecipe> Recipe, AFGCharacterPlayer* Player)
	{
		UWorld* World = Part->GetWorld();
		UClass* NewClass = MuBuiltClass(Recipe);
		if (!World || !NewClass) return nullptr;
		const FTransform Transform = Part->GetActorTransform();
		AFGBuildable* NewPart = World->SpawnActorDeferred<AFGBuildable>(NewClass, Transform, nullptr, Player, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!NewPart) return nullptr;
		NewPart->SetBuiltWithRecipe(Recipe);
		UGameplayStatics::FinishSpawningActor(NewPart, Transform);

		AFGBuildablePipelinePump* OldPump = Cast<AFGBuildablePipelinePump>(Part);
		AFGBuildablePipelinePump* NewPump = Cast<AFGBuildablePipelinePump>(NewPart);
		if (OldPump && NewPump) NewPump->SetUserFlowLimit(OldPump->GetUserFlowLimit());

		MuMoveConnections<UFGPipeConnectionComponentBase>(Part, NewPart);
		// power wires: same connection (by name, else by order) on the new pump
		TInlineComponentArray<UFGCircuitConnectionComponent*> OldConns(Part);
		TInlineComponentArray<UFGCircuitConnectionComponent*> NewConns(NewPart);
		for (int32 i = 0; i < OldConns.Num(); ++i)
		{
			UFGCircuitConnectionComponent* O = OldConns[i];
			if (!O) continue;
			UFGCircuitConnectionComponent* N = nullptr;
			for (UFGCircuitConnectionComponent* C : NewConns) if (C && C->GetFName() == O->GetFName()) { N = C; break; }
			if (!N && NewConns.IsValidIndex(i)) N = NewConns[i];
			if (!N) continue;
			TArray<AFGBuildableWire*> Wires;
			O->GetWires(Wires);
			for (AFGBuildableWire* Wire : Wires)
			{
				if (!Wire) continue;
				UFGCircuitConnectionComponent* Other = Wire->GetConnection(0) == O ? Wire->GetConnection(1) : Wire->GetConnection(0);
				if (!Other) continue;
				Wire->Disconnect();
				Wire->Connect(N, Other);
			}
		}

		TArray<AActor*> OldChildren;
		Part->GetChildDismantleActors_Implementation(OldChildren);
		for (AActor* Child : OldChildren) if (IsValid(Child)) Child->Destroy();
		Part->TurnOffAndDestroy();
		return NewPart;
	}

	/** replaces one part by the recipe's buildable, like the build gun does when you upgrade */
	AFGBuildable* MuReplace(AFGBuildable* Part, TSubclassOf<UFGRecipe> Recipe, AFGCharacterPlayer* Player)
	{
		if (Part->IsA<AFGBuildablePipelinePump>()) return MuReplaceBySpawn(Part, Recipe, Player);
		UWorld* World = Part->GetWorld();
		AFGBuildableSubsystem* Buildables = AFGBuildableSubsystem::Get(World);
		if (!Buildables || !Player->GetBuildGun()) return nullptr;
		AFGHologram* Hologram = AFGHologram::SpawnHologramFromRecipe(Recipe, Player->GetBuildGun(), Part->GetActorLocation(), Player);
		if (!Hologram) return nullptr;
		Hologram->SetInsideBlueprintDesigner(Part->GetBlueprintDesigner());
		const FHitResult Hit(Part, Hologram->FindComponentByClass<UPrimitiveComponent>(), Part->GetActorLocation(), Part->GetActorRotation().Vector());
		if (!Hologram->TryUpgrade(Hit))
		{
			Hologram->Destroy();
			return nullptr;
		}
		Hologram->ValidatePlacementAndCost(Player->GetInventory());
		if (!Hologram->IsUpgrade())
		{
			Hologram->Destroy();
			return nullptr;
		}
		for (int32 Step = 0; Step < 10 && Hologram->CanTakeNextBuildStep(); ++Step)
		{
			if (Hologram->DoMultiStepPlacement(true)) break;
		}
		if (AFGConveyorBeltHologram* Belt = Cast<AFGConveyorBeltHologram>(Hologram)) FPTGameAccess::UpdateBeltHologramSpline(Belt, Hit);
		if (AFGPipelineHologram* Pipe = Cast<AFGPipelineHologram>(Hologram)) FPTGameAccess::UpdatePipeHologramSpline(Pipe, Hit);
		Hologram->ValidatePlacementAndCost(Player->GetInventory());

		TArray<AActor*> Children;
		AFGBuildable* NewPart = Cast<AFGBuildable>(Hologram->Construct(Children, Buildables->GetNewNetConstructionID()));
		Hologram->Destroy();
		if (!NewPart) return nullptr;

		Part->PreUpgrade_Implementation();
		Part->Upgrade_Implementation(NewPart);
		// the game's upgrade already moves the connections of belts and lifts; only loose ends are connected by hand
		const bool bRewired = MuMoveConnections<UFGFactoryConnectionComponent>(Part, NewPart);
		MuMoveConnections<UFGPipeConnectionComponentBase>(Part, NewPart);
		if (bRewired)
		{
			// connections changed after the belt was registered: its belt group / chain must be rebuilt by the game,
			// otherwise the chain keeps stale item ranges and the factory tick crashes on the next frame
			if (AFGBuildableConveyorBase* NewBelt = Cast<AFGBuildableConveyorBase>(NewPart)) Buildables->SplitConveyorGroupFromAttachment(NewBelt);
		}

		TArray<AActor*> OldChildren;
		Part->GetChildDismantleActors_Implementation(OldChildren);
		for (AActor* Child : OldChildren) if (IsValid(Child)) Child->Destroy();
		Part->Destroy();
		return NewPart;
	}
}

// ---------------------------------------------------------------- finding and scanning

bool PTMassUpgrade::IsSupported(const AActor* Actor)
{
	return Actor && MuNetworkOf(Actor) >= 0;
}

AFGBuildable* PTMassUpgrade::FindTarget(AFGCharacterPlayer* Player, FVector* OutHitLocation)
{
	UWorld* World = Player ? Player->GetWorld() : nullptr;
	if (!World) return nullptr;
	const FVector From = Player->GetCameraComponentWorldLocation();
	const FVector To = From + Player->GetCameraComponentForwardVector() * MuReach;
	FCollisionQueryParams Params(FName(TEXT("PTMassUpgrade")), true, Player);
	// the build gun channel too: on a joined client parts are often only hit on it (instances drawn there)
	const ECollisionChannel Channels[] = { ECC_Visibility, ECC_WorldStatic, ECC_WorldDynamic, ECC_GameTraceChannel5 /* BuildGun, not exported: DefaultEngine.ini */, ECC_GameTraceChannel13 /* Interact */ };
	for (const ECollisionChannel Channel : Channels)
	{
		TArray<FHitResult> Hits;
		World->LineTraceMultiByChannel(Hits, From, To, Channel, Params);
		for (const FHitResult& Hit : Hits)
		{
			AActor* Actor = Hit.GetActor();
			// lifts, pumps and many other parts are drawn (and hit) as shared instances: find the real owner
			if (AAbstractInstanceManager* Instances = Cast<AAbstractInstanceManager>(Actor))
			{
				FInstanceHandle Handle;
				Actor = Instances->ResolveHit(Hit, Handle) ? Handle.GetOwner() : nullptr;
			}
			if (!IsSupported(Actor)) continue;
			if (AFGBuildableWire* Wire = Cast<AFGBuildableWire>(Actor))
			{
				// a wire: start at one of its poles
				for (int32 End = 0; End < 2; ++End)
				{
					UFGCircuitConnectionComponent* C = Wire->GetConnection(End);
					if (AFGBuildablePowerPole* Pole = C ? Cast<AFGBuildablePowerPole>(C->GetOwner()) : nullptr)
					{
						if (OutHitLocation) *OutHitLocation = Pole->GetActorLocation();
						return Pole;
					}
				}
				continue;
			}
			if (OutHitLocation) *OutHitLocation = Hit.ImpactPoint;
			return Cast<AFGBuildable>(Actor);
		}
	}
	return nullptr;
}

FString PTMassUpgrade::DescribeHits(AFGCharacterPlayer* Player)
{
	UWorld* World = Player ? Player->GetWorld() : nullptr;
	if (!World) return FString();
	const FVector From = Player->GetCameraComponentWorldLocation();
	const FVector To = From + Player->GetCameraComponentForwardVector() * MuReach;
	FCollisionQueryParams Params(FName(TEXT("PTMassUpgradeLog")), true, Player);
	FString Out;
	const ECollisionChannel Channels[] = { ECC_Visibility, ECC_GameTraceChannel5 /* BuildGun, not exported: DefaultEngine.ini */ };
	for (const ECollisionChannel Channel : Channels)
	{
		TArray<FHitResult> Hits;
		World->LineTraceMultiByChannel(Hits, From, To, Channel, Params);
		Out += FString::Printf(TEXT("[ch %d:"), (int32)Channel);
		for (const FHitResult& Hit : Hits)
		{
			AActor* Actor = Hit.GetActor();
			FString Owner;
			if (AAbstractInstanceManager* Instances = Cast<AAbstractInstanceManager>(Actor))
			{
				FInstanceHandle Handle;
				Owner = Instances->ResolveHit(Hit, Handle) ? GetNameSafe(Handle.GetOwner()) : FString(TEXT("unresolved"));
			}
			Out += FString::Printf(TEXT(" %s/%s%s"), *GetNameSafe(Actor), *GetNameSafe(Hit.GetComponent()), Owner.IsEmpty() ? TEXT("") : *(TEXT("->") + Owner));
		}
		Out += TEXT("]");
	}
	return Out;
}

void PTMassUpgrade::Scan(AFGBuildable* Start, bool bCross, FPTMassScan& Out)
{
	TArray<FPTMassGroup> OldGroups = MoveTemp(Out.Groups);
	Out = FPTMassScan();
	Out.Start = Start;
	Out.bCross = bCross;
	if (!IsValid(Start)) return;
	Out.Network = MuNetworkOf(Start);

	// everything connected, breadth first
	TSet<AFGBuildable*> Seen;
	TArray<AFGBuildable*> Queue;
	Queue.Add(Start);
	Seen.Add(Start);
	for (int32 Head = 0; Head < Queue.Num(); ++Head)
	{
		if (Queue.Num() >= MuMaxParts) { Out.bLimitReached = true; break; }
		TArray<AFGBuildable*> Next;
		MuNeighbours(Queue[Head], Out.Network, bCross, Next);
		for (AFGBuildable* N : Next)
		{
			if (!Seen.Contains(N)) { Seen.Add(N); Queue.Add(N); }
		}
	}

	TMap<FString, int32> GroupIndex;
	for (AFGBuildable* Part : Queue)
	{
		const FString Key = MuGroupKey(Part->GetClass());
		if (Key.IsEmpty()) continue;
		int32* Index = GroupIndex.Find(Key);
		if (!Index)
		{
			FPTMassGroup& G = Out.Groups.AddDefaulted_GetRef();
			G.Key = Key;
			G.Label = MuGroupLabel(Key);
			Index = &GroupIndex.Add(Key, Out.Groups.Num() - 1);
		}
		Out.Groups[*Index].Parts.Add(Part);
		++Out.NumParts;
	}

	// tiers that are unlocked, per group
	TArray<TSubclassOf<UFGRecipe>> Recipes;
	if (AFGRecipeManager* Manager = AFGRecipeManager::Get(Start->GetWorld())) Manager->GetAllAvailableRecipes(Recipes);
	for (const TSubclassOf<UFGRecipe>& Recipe : Recipes)
	{
		UClass* Built = MuBuiltClass(Recipe);
		if (!Built) continue;
		if (int32* Index = GroupIndex.Find(MuGroupKey(Built))) Out.Groups[*Index].Targets.AddUnique(Recipe);
	}
	for (FPTMassGroup& G : Out.Groups)
	{
		G.Targets.Sort([](const TSubclassOf<UFGRecipe>& A, const TSubclassOf<UFGRecipe>& B)
		{
			return MuBuiltClass(A)->GetName() < MuBuiltClass(B)->GetName(); // only recipes with a buildable are in Targets
		});
		// keep the choices of the last scan (option changed, window refreshed)
		for (const FPTMassGroup& Old : OldGroups)
		{
			if (Old.Key != G.Key) continue;
			G.bInclude = Old.bInclude;
			if (Old.Targets.IsValidIndex(Old.Target)) G.Target = G.Targets.IndexOfByKey(Old.Targets[Old.Target]);
		}
	}
	Out.Groups.Sort([](const FPTMassGroup& A, const FPTMassGroup& B) { return A.Key < B.Key; });
}

// ---------------------------------------------------------------- cost

FPTMassCost PTMassUpgrade::ComputeCost(const FPTMassScan& Scan, AFGCharacterPlayer* Player)
{
	FPTMassCost Cost;
	UFGInventoryComponent* Inv = Player ? Player->GetInventory() : nullptr;
	Cost.bFree = Inv && Inv->GetNoBuildCost();
	for (const FPTMassGroup& G : Scan.Groups)
	{
		if (!G.bInclude || !G.Targets.IsValidIndex(G.Target)) continue;
		const TSubclassOf<UFGRecipe> Recipe = G.Targets[G.Target];
		const UClass* NewClass = MuBuiltClass(Recipe);
		for (const TWeakObjectPtr<AFGBuildable>& Weak : G.Parts)
		{
			const AFGBuildable* Part = Weak.Get();
			if (!Part || Part->GetClass() == NewClass) continue;
			++Cost.NumChanges;
			if (Cost.bFree) continue;
			const int32 Times = FMath::Max(1, FPTGameAccess::RefundMultiplier(Part));
			for (const FItemAmount& I : UFGRecipe::GetIngredients(Part, Recipe)) Cost.Net.FindOrAdd(I.ItemClass) += I.Amount * Times;
			TArray<FInventoryStack> Back;
			Part->GetDismantleRefundReturns(Back);
			for (const FInventoryStack& S : Back) Cost.Net.FindOrAdd(S.Item.GetItemClass()) -= S.NumItems;
		}
	}
	for (auto It = Cost.Net.CreateIterator(); It; ++It) if (It->Value == 0 || !It->Key) It.RemoveCurrent();
	return Cost;
}

int32 PTMassUpgrade::CountItems(AFGCharacterPlayer* Player, TSubclassOf<UFGItemDescriptor> Item)
{
	if (!Player || !Item) return 0;
	int32 Count = Player->GetInventory() ? Player->GetInventory()->GetNumItems(Item) : 0;
	if (AFGCentralStorageSubsystem* Depot = AFGCentralStorageSubsystem::Get(Player->GetWorld())) Count += Depot->GetNumItemsFromCentralStorage(Item);
	return Count;
}

// ---------------------------------------------------------------- doing it

FText PTMassUpgrade::Execute(FPTMassScan& Scan, AFGCharacterPlayer* Player, bool& bOutError)
{
	bOutError = true;
	if (PTCompat::IsOff(EPTCompat::MassUpgrade)) return NSLOCTEXT("PioneerToolkit", "CompatLockedTip", "Turned off to prevent a crash: the game was updated. Check for a Pioneer Toolkit update.");
	UFGInventoryComponent* Inv = Player ? Player->GetInventory() : nullptr;
	if (!Inv) return LOCTEXT("NoPlayer", "No player");
	const FPTMassCost Planned = ComputeCost(Scan, Player);
	if (Planned.NumChanges == 0) return LOCTEXT("NothingToDo", "Nothing to change: pick a new tier for at least one group");
	for (const TPair<TSubclassOf<UFGItemDescriptor>, int32>& P : Planned.Net)
	{
		if (P.Value > 0 && CountItems(Player, P.Key) < P.Value) return LOCTEXT("NotEnough", "Not enough items (inventory and dimensional depot)");
	}

	// change every part; the cost is counted again for the parts that really changed
	TMap<TSubclassOf<UFGItemDescriptor>, int32> Net;
	int32 Done = 0, Failed = 0;
	for (FPTMassGroup& G : Scan.Groups)
	{
		if (!G.bInclude || !G.Targets.IsValidIndex(G.Target)) continue;
		const TSubclassOf<UFGRecipe> Recipe = G.Targets[G.Target];
		const UClass* NewClass = MuBuiltClass(Recipe);
		for (TWeakObjectPtr<AFGBuildable>& Weak : G.Parts)
		{
			AFGBuildable* Part = Weak.Get();
			if (!Part || Part->GetClass() == NewClass) continue;
			TMap<TSubclassOf<UFGItemDescriptor>, int32> PartNet;
			if (!Planned.bFree)
			{
				const int32 Times = FMath::Max(1, FPTGameAccess::RefundMultiplier(Part));
				for (const FItemAmount& I : UFGRecipe::GetIngredients(Part, Recipe)) PartNet.FindOrAdd(I.ItemClass) += I.Amount * Times;
				TArray<FInventoryStack> Back;
				Part->GetDismantleRefundReturns(Back);
				for (const FInventoryStack& S : Back) PartNet.FindOrAdd(S.Item.GetItemClass()) -= S.NumItems;
			}
			if (AFGBuildable* NewPart = MuReplace(Part, Recipe, Player))
			{
				Weak = NewPart;
				++Done;
				for (const TPair<TSubclassOf<UFGItemDescriptor>, int32>& P : PartNet) Net.FindOrAdd(P.Key) += P.Value;
			}
			else
			{
				++Failed;
			}
		}
	}

	// pay, then give back (what does not fit goes into a crate at your feet)
	TArray<FInventoryStack> Overflow;
	if (!Planned.bFree)
	{
		AFGCentralStorageSubsystem* Depot = AFGCentralStorageSubsystem::Get(Player->GetWorld());
		const AFGPlayerState* State = Player->GetPlayerState<AFGPlayerState>();
		const bool bInventoryFirst = State ? State->GetTakeFromInventoryBeforeCentralStorage() : true;
		for (const TPair<TSubclassOf<UFGItemDescriptor>, int32>& P : Net)
		{
			if (P.Value > 0) UFGInventoryLibrary::GrabItemsFromInventoryAndCentralStorage(Inv, Depot, bInventoryFirst, P.Key, P.Value);
		}
		for (const TPair<TSubclassOf<UFGItemDescriptor>, int32>& P : Net)
		{
			if (P.Value >= 0) continue;
			const int32 Amount = -P.Value;
			const int32 Added = Inv->AddStack(FInventoryStack(Amount, P.Key), true);
			if (Added < Amount) Overflow.Emplace(Amount - Added, P.Key);
		}
		if (Overflow.Num() > 0)
		{
			AFGCrate* Crate = nullptr;
			AFGItemPickup_Spawnable::SpawnInventoryCrate(Player->GetWorld(), Overflow, Player->GetActorLocation() - FVector(0.f, 0.f, 80.f), TArray<AActor*>(), Crate, EFGCrateType::CT_DismantleCrate);
		}
	}

	UE_LOG(LogPioneerToolkit, Display, TEXT("Mass upgrade: %d parts changed, %d failed"), Done, Failed);
	RepairConveyorChains(Player->GetWorld()); // safety net: no half-updated belt chain left for the factory tick
	bOutError = Done == 0;
	FText Line = FText::Format(LOCTEXT("Done", "{0} parts changed"), FText::AsNumber(Done));
	if (Failed > 0) Line = FText::Format(LOCTEXT("DoneFailed", "{0} parts changed, {1} could not be changed"), FText::AsNumber(Done), FText::AsNumber(Failed));
	if (Overflow.Num() > 0) Line = FText::Format(LOCTEXT("DoneCrate", "{0} (inventory full: the rest is in a crate at your feet)"), Line);
	return Line;
}

void PTMassUpgrade::AddToShoppingList(const FPTMassScan& Scan, AFGCharacterPlayer* Player)
{
	UFGShoppingListComponent* List = Player ? UFGShoppingListComponent::GetShoppingListComponent(Player->GetFGPlayerController()) : nullptr;
	if (!List) return;
	for (const FPTMassGroup& G : Scan.Groups)
	{
		if (!G.bInclude || !G.Targets.IsValidIndex(G.Target)) continue;
		const TSubclassOf<UFGRecipe> Recipe = G.Targets[G.Target];
		const UClass* NewClass = MuBuiltClass(Recipe);
		int32 Amount = 0;
		for (const TWeakObjectPtr<AFGBuildable>& Weak : G.Parts)
		{
			const AFGBuildable* Part = Weak.Get();
			if (Part && Part->GetClass() != NewClass) Amount += FMath::Max(1, FPTGameAccess::RefundMultiplier(Part));
		}
		if (Amount <= 0) continue;
		bool bFound = false;
		UFGShoppingListObject_Class* Entry = Cast<UFGShoppingListObject_Class>(List->GetShoppingListObjectFromClass(Recipe, bFound));
		if (!bFound || !Entry)
		{
			Entry = NewObject<UFGShoppingListObject_Class>(List);
			Entry->SetSubClass(Recipe);
		}
		Entry->IncreaseAmount(Amount);
	}
}

// ---------------------------------------------------------------- belt chain repair

namespace
{
	FCriticalSection MuChainLock;
	TArray<TWeakObjectPtr<AFGConveyorChainActor>> MuChainsToDestroy;
}

/**
 * When the game finds a broken belt chain while ticking the factory, it destroys the chain right there - on a worker
 * thread, which the engine does not allow (crash "Another thread asked to have a read or write access").
 * The hook takes that call off the worker thread: the chain keeps its frame and is destroyed on the game thread next tick.
 */
void PT_InstallChainGuardHook()
{
#if !WITH_EDITOR
	SUBSCRIBE_METHOD(AFGBuildableSubsystem::ForceDestroyChainActor, [](auto& Scope, AFGBuildableSubsystem* Self, AFGConveyorChainActor* Chain)
	{
		if (IsInGameThread()) return;
		{
			FScopeLock Lock(&MuChainLock);
			MuChainsToDestroy.AddUnique(Chain);
		}
		Scope.Cancel();
	});
	UE_LOG(LogPioneerToolkit, Display, TEXT("Belt chain guard installed"));
#endif
}

void PTMassUpgrade::ProcessDeferredChainDestroys(UWorld* World)
{
	TArray<TWeakObjectPtr<AFGConveyorChainActor>> Chains;
	{
		FScopeLock Lock(&MuChainLock);
		if (MuChainsToDestroy.Num() == 0) return;
		Chains = MoveTemp(MuChainsToDestroy);
		MuChainsToDestroy.Reset();
	}
	AFGBuildableSubsystem* Buildables = World ? AFGBuildableSubsystem::Get(World) : nullptr;
	if (!Buildables) return;
	int32 Count = 0;
	for (const TWeakObjectPtr<AFGConveyorChainActor>& Weak : Chains)
	{
		if (AFGConveyorChainActor* Chain = Weak.Get()) { Buildables->ForceDestroyChainActor(Chain); ++Count; }
	}
	UE_LOG(LogPioneerToolkit, Warning, TEXT("Belt chains: %d chains the game wanted to rebuild off the game thread were rebuilt safely"), Count);
}

int32 PTMassUpgrade::RepairConveyorChains(UWorld* World)
{
	AFGBuildableSubsystem* Buildables = World ? AFGBuildableSubsystem::Get(World) : nullptr;
	if (!Buildables) return 0;
	TSet<AFGConveyorChainActor*> Broken;
	for (TActorIterator<AFGConveyorChainActor> It(World); It; ++It)
	{
		AFGConveyorChainActor* Chain = *It;
		if (!IsValid(Chain)) continue;
		for (const FConveyorChainSplineSegment& Segment : Chain->GetChainSegments())
		{
			AFGBuildableConveyorBase* Belt = Segment.ConveyorBase.Get();
			if (!IsValid(Belt)) { Broken.Add(Chain); continue; }
			AFGConveyorChainActor* Owner = Belt->GetConveyorChainActor();
			if (Owner != Chain)
			{
				Broken.Add(Chain);
				if (IsValid(Owner)) Broken.Add(Owner);
			}
		}
	}
	// belts ticked by one chain but owned by another (the state in the crash after loading)
	FPTGameAccess::FindBrokenTickGroupChains(World, Broken);
	int32 Count = 0;
	for (AFGConveyorChainActor* Chain : Broken)
	{
		if (IsValid(Chain)) { Buildables->ForceDestroyChainActor(Chain); ++Count; }
	}
	if (Count > 0) UE_LOG(LogPioneerToolkit, Warning, TEXT("Belt chains: %d broken chains rebuilt"), Count);
	return Count;
}

// ---------------------------------------------------------------- names

FText PTMassUpgrade::TargetName(TSubclassOf<UFGRecipe> Recipe)
{
	return Recipe ? UFGRecipe::GetRecipeName(Recipe) : LOCTEXT("Keep", "Keep");
}

FText PTMassUpgrade::PartName(const AFGBuildable* Part)
{
	if (!Part) return FText::GetEmpty();
	if (const TSubclassOf<UFGRecipe> Recipe = Part->GetBuiltWithRecipe()) return UFGRecipe::GetRecipeName(Recipe);
	return FText::FromString(Part->GetClass()->GetName());
}

#undef LOCTEXT_NAMESPACE

void APTSubsystem::SetMassUpgradeTool(bool bEnable)
{
	if (bEnable && (BlockedByHost(EPTPerm::MassUpgrade) || PTCompat::IsOff(EPTCompat::MassUpgrade))) return; // admin panel: switching off always works
	Settings.bMassUpgradeTool = bEnable;
	PTHeld::Set(Settings, &FPTSettings::bMassUpgradeTool, false); // the player's own choice from now on
	Settings.Save();
	ItemList.Reset(); // the tool shows up in / leaves the item list
	if (bEnable) return;
	// off: take the tool away again (inventory and hands)
	if (AFGCharacterPlayer* Player = GetPlayer())
	{
		const TSubclassOf<UFGItemDescriptor> Tool = UPTUpgradeToolDescriptor::StaticClass();
		if (UFGInventoryComponent* Inv = Player->GetInventory())
		{
			const int32 Num = Inv->GetNumItems(Tool);
			if (Num > 0) Inv->Remove(Tool, Num);
		}
		if (UFGInventoryComponentEquipment* Arms = Player->GetEquipmentSlot(EEquipmentSlot::ES_ARMS))
		{
			const int32 Num = Arms->GetNumItems(Tool);
			if (Num > 0) Arms->Remove(Tool, Num);
		}
	}
}

FText APTSubsystem::GiveUpgradeTool()
{
	if (BlockedByHost(EPTPerm::MassUpgrade)) return NSLOCTEXT("PioneerToolkit", "PermDeniedTitle", "Turned off by the host");
	if (!Settings.bMassUpgradeTool) return NSLOCTEXT("PioneerToolkit", "T_Turn_on_the_mass_upgrade_tool_first", "Turn on the mass upgrade tool first");
	UPTUpgradeToolDescriptor::Setup(nullptr); // in case the game item was not loaded yet at start
	if (!UPTUpgradeToolDescriptor::IsUsable()) return NSLOCTEXT("PioneerToolkit", "T_No_game_hand_tool_found_to_use_see_the_log", "No game hand tool found to use, see the log");
	return GiveItem(UPTUpgradeToolDescriptor::StaticClass(), 1);
}

bool APTSubsystem::IsUpgradeToolInHands() const
{
	const AFGCharacterPlayer* Player = GetPlayer();
	// the hand tool is a borrowed game one: our item must be the active one AND its tool must really be in the hands
	// (with the build gun out, the item stays "active" in the hands slot)
	if (!Player || Player->GetActiveEquipmentItem(EEquipmentSlot::ES_ARMS).GetItemClass() != UPTUpgradeToolDescriptor::StaticClass()) return false;
	const AFGEquipment* Held = Player->GetEquipmentInSlot(EEquipmentSlot::ES_ARMS);
	const UClass* ToolClass = UFGEquipmentDescriptor::GetEquipmentClass(UPTUpgradeToolDescriptor::StaticClass());
	const AFGBuildGun* BuildGun = Player->GetBuildGun();
	if (BuildGun && BuildGun->IsEquipped()) return false; // building / dismantling: the click belongs to the build gun
	return Held && ToolClass && Held->GetClass() == ToolClass && Held->IsEquipped();
}

FText APTSubsystem::GetUpgradeToolHint() const
{
	if (!Settings.bMassUpgradeTool || !IsUpgradeToolInHands()) return FText::GetEmpty();
	if (FPlatformTime::Seconds() - UpgradeToolMessageTime < 2.5) return UpgradeToolMessage;
	if (const AFGBuildable* Target = Cast<AFGBuildable>(UpgradeToolTarget.Get()))
	{
		return FText::Format(NSLOCTEXT("PioneerToolkit", "T_Mass_upgrade_N_left_click", "Mass upgrade: {0}  -  left click"), PTMassUpgrade::PartName(Target));
	}
	return NSLOCTEXT("PioneerToolkit", "T_Mass_upgrade_aim_at_a_belt_lift_pipe_pump_or_pow", "Mass upgrade: aim at a belt, lift, pipe, pump or power pole and left click");
}

void APTSubsystem::SetUpgradeToolTarget(AActor* Target)
{
	// shown by a marker in the HUD (the game's outline does not draw belts and instanced parts)
	UpgradeToolTarget = Target;
}

void APTSubsystem::TickUpgradeTool()
{
	APlayerController* PC = GetLocalPC(); // joined client: the window sends the change to the server
	const bool bActive = Settings.bMassUpgradeTool && PTCompat::IsOn(EPTCompat::MassUpgrade) && !bMenuOpen && !UPTMassUpgradeWindow::IsAnyOpen()
		&& PC && !PC->ShouldShowMouseCursor() && IsUpgradeToolInHands();
	if (!bActive)
	{
		SetUpgradeToolTarget(nullptr);
		return;
	}
	AFGCharacterPlayer* Player = GetPlayer();
	// outline what the crosshair is on (a few times per second)
	UpgradeToolTraceTimer -= FApp::GetDeltaTime();
	if (UpgradeToolTraceTimer <= 0.f)
	{
		UpgradeToolTraceTimer = 0.08f;
		SetUpgradeToolTarget(PTMassUpgrade::FindTarget(Player, &UpgradeToolHit));
	}
	if (!PC->WasInputKeyJustPressed(EKeys::LeftMouseButton)) return;
	AFGBuildable* Target = PTMassUpgrade::FindTarget(Player);
	if (!Target)
	{
		UE_LOG(LogPioneerToolkit, Display, TEXT("Mass upgrade tool: nothing found, hits %s"), *PTMassUpgrade::DescribeHits(Player));
		UpgradeToolMessage = NSLOCTEXT("PioneerToolkit", "T_Nothing_to_upgrade_here_aim_at_a_belt_lift_pipe_", "Nothing to upgrade here: aim at a belt, lift, pipe, pump or power pole");
		UpgradeToolMessageTime = FPlatformTime::Seconds();
		return;
	}
	SetUpgradeToolTarget(nullptr);
	if (BlockedByHost(EPTPerm::MassUpgrade)) return;
	UPTMassUpgradeWindow::Open(Cast<AFGPlayerController>(PC), Player, Target);
}
