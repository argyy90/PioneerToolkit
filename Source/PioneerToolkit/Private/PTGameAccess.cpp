#include "PTGameAccess.h"
#include "PTPerf.h"
#include "PTLog.h"
#include "FGPlayerController.h"

#include "FGCharacterMovementComponent.h"
#include "FGPlayerState.h"
#include "FGSchematic.h"
#include "Resources/FGResourceNode.h"
#include "Buildables/FGBuildableResourceExtractor.h"
#include "Buildables/FGBuildableFrackingActivator.h"
#include "Buildables/FGBuildableGeneratorGeoThermal.h"
#include "EngineUtils.h"
#include "FGCharacterBase.h"
#include "FGCharacterPlayer.h"
#include "FGHealthComponent.h"
#include "Hologram/FGConveyorLiftHologram.h"
#include "Hologram/FGVehiclePathSegmentHologram.h"
#include "FGConstructDisqualifier.h"
#include "Components/SplineComponent.h"
#include "Buildables/FGBuildablePassthrough.h"
#include "FGFactoryConnectionComponent.h"
#include "Hologram/FGConveyorBeltHologram.h"
#include "Hologram/FGPipelineHologram.h"
#include "Buildables/FGBuildable.h"
#include "Buildables/FGBuildableConveyorBase.h"
#include "FGBuildableSubsystem.h"
#include "FGConveyorChainActor.h"
#include "Creature/FGCreature.h"
#include "GameFramework/Controller.h"
#include "Patching/NativeHookManager.h"
#include "Equipment/FGJetPack.h"
#include "FGGameState.h"

bool GPTOneHitKill = false;
bool GPTNoRadiation = false;
bool GPTOwnChatActive = false; // set by the subsystem every frame

void FPTGameAccess::SetFlySpeeds(UFGCharacterMovementComponent* Movement, float SprintSpeed, float VerticalSpeed, float VerticalSprintSpeed)
{
	if (!Movement) return;
	Movement->mMaxFlySprintSpeed = SprintSpeed;
	Movement->mVerticalFlyingSpeed = VerticalSpeed;
	Movement->mVerticalFlyingSprintSpeed = VerticalSprintSpeed;
}

bool FPTGameAccess::GetGodMode(const AFGPlayerState* PlayerState)
{
	return PlayerState ? PlayerState->GetPlayerRules().GodMode : false;
}

float FPTGameAccess::GetTimeToComplete(const UFGSchematic* Schematic)
{
	return Schematic ? Schematic->mTimeToComplete : 0.f;
}

void FPTGameAccess::SetTimeToComplete(UFGSchematic* Schematic, float Seconds)
{
	if (Schematic) Schematic->mTimeToComplete = Seconds;
}

uint8 FPTGameAccess::GetBasePurity(const AFGResourceNode* Node)
{
	return Node ? (uint8)Node->mPurity.GetValue() : (uint8)RP_Normal;
}

uint8 FPTGameAccess::GetPurityOverride(const AFGResourceNode* Node)
{
	return Node ? (uint8)Node->mPurityOverride.GetValue() : (uint8)RP_MAX;
}

void FPTGameAccess::RefreshAllExtractors(UWorld* World)
{
	if (!World) return;
	for (TActorIterator<AFGBuildableResourceExtractor> It(World); It; ++It)
	{
		if (IsValid(*It)) It->CalculateProductionCycleTime();
	}
	for (TActorIterator<AFGBuildableGeneratorGeoThermal> It(World); It; ++It)
	{
		if (IsValid(*It) && It->mExtractableResource != nullptr) It->OnExtractableResourceSet();
	}
}

void FPTGameAccess::RefreshBuildingsOn(UWorld* World, const TSet<AFGResourceNode*>& Nodes)
{
	if (!World || Nodes.Num() == 0) return;
	for (TActorIterator<AFGBuildableResourceExtractor> It(World); It; ++It)
	{
		AFGResourceNode* Node = IsValid(*It) ? Cast<AFGResourceNode>(It->GetExtractableResource().GetObject()) : nullptr;
		if (Node && Nodes.Contains(Node)) It->CalculateProductionCycleTime();
	}
	for (TActorIterator<AFGBuildableGeneratorGeoThermal> It(World); It; ++It)
	{
		AFGResourceNode* Node = IsValid(*It) ? Cast<AFGResourceNode>(It->mExtractableResource.Get()) : nullptr;
		if (Node && Nodes.Contains(Node)) It->OnExtractableResourceSet();
	}
}

AActor* FPTGameAccess::GetGeoThermalNode(const AFGBuildableGeneratorGeoThermal* Generator)
{
	return IsValid(Generator) ? Generator->mExtractableResource.Get() : nullptr;
}

void FPTGameAccess::FindBrokenTickGroupChains(UWorld* World, TSet<AFGConveyorChainActor*>& OutChains)
{
	AFGBuildableSubsystem* Buildables = World ? AFGBuildableSubsystem::Get(World) : nullptr;
	if (!Buildables) return;
	for (FConveyorTickGroup* Group : Buildables->mConveyorTickGroup)
	{
		if (!Group || !IsValid(Group->ChainActor)) continue;
		for (AFGBuildableConveyorBase* Belt : Group->Conveyors)
		{
			AFGConveyorChainActor* Owner = IsValid(Belt) ? Belt->GetConveyorChainActor() : nullptr;
			if (Owner == Group->ChainActor) continue;
			OutChains.Add(Group->ChainActor);
			if (IsValid(Owner)) OutChains.Add(Owner);
		}
	}
}

int32 FPTGameAccess::RefundMultiplier(const AFGBuildable* Buildable)
{
	return Buildable ? Buildable->GetDismantleRefundReturnsMultiplier() : 1;
}

void FPTGameAccess::UpdateBeltHologramSpline(AFGConveyorBeltHologram* Hologram, const FHitResult& Hit)
{
	if (Hologram) Hologram->GenerateAndUpdateSpline(Hit);
}

void FPTGameAccess::UpdatePipeHologramSpline(AFGPipelineHologram* Hologram, const FHitResult& Hit)
{
	if (Hologram) Hologram->GenerateAndUpdateSpline(Hit);
}

void FPTGameAccess::EnterChatMessage(AFGPlayerController* PC, const FString& Text)
{
	if (PC) PC->EnterChatMessage(Text);
}

UCurveFloat* FPTGameAccess::GetFallDamageOverride(const AFGCharacterBase* Character)
{
	return Character ? Character->mFallDamageCurveOverride.Get() : nullptr;
}

void FPTGameAccess::InstallOneHitKillHook()
{
#if !WITH_EDITOR
	// every hit goes through AdjustDamage (weapons, nobelisks, melee, radiation): one hit kill and no radiation
	SUBSCRIBE_METHOD(UFGHealthComponent::AdjustDamage, [](auto& Scope, UFGHealthComponent* Self, AActor* DamagedActor, float DamageAmount, const UDamageType* DamageType, AController* InstigatedBy, AActor* DamageCauser)
	{
		PTPerf::FScope PerfScope(PTPerf::HookDamage);
		// no radiation: radiation damage to the player is dropped
		if (GPTNoRadiation && DamageAmount > 0.f && DamageType && DamagedActor && DamagedActor->IsA<AFGCharacterPlayer>()
			&& DamageType->GetClass()->GetName().Contains(TEXT("Radiation")))
		{
			Scope.Override(0.f);
			return;
		}
		if (!GPTOneHitKill || DamageAmount <= 0.f || !DamagedActor || !DamagedActor->IsA<AFGCreature>()) return;
		bool bByPlayer = InstigatedBy && InstigatedBy->IsPlayerController();
		if (!bByPlayer && DamageCauser)
		{
			const APawn* CauserInstigator = DamageCauser->GetInstigator();
			bByPlayer = DamageCauser->IsA<AFGCharacterPlayer>() || (CauserInstigator && CauserInstigator->IsPlayerControlled());
		}
		if (!bByPlayer) return;
		const float Health = Self ? Self->GetCurrentHealth() : 0.f;
		Scope.Override(FMath::Max(Health * 10.f, 1000000.f));
	});
#endif
}

static bool PT_IsNoCost(const UObject* Context)
{
	const UWorld* World = Context ? Context->GetWorld() : nullptr;
	const AFGGameState* GS = World ? World->GetGameState<AFGGameState>() : nullptr;
	return GS && GS->GetCheatNoCost();
}

void FPTGameAccess::InstallJetpackFuelHook()
{
#if !WITH_EDITOR
	// The jetpack only switches to a fuel that is in the inventory. With No cost it keeps the last one
	// forever. While No cost is on: the preferred fuel always counts as available. Off: game behaviour.
	SUBSCRIBE_METHOD(AFGJetPack::FindPreferredFuelTypeFromInventory, [](auto& Scope, AFGJetPack* Self)
	{
		if (!Self || !PT_IsNoCost(Self)) return;
		const int32 Selected = Self->mSelectedFuelType;
		if (Self->mAllowedFuelTypes.IsValidIndex(Selected)) Scope.Override(Selected);
	});
	SUBSCRIBE_METHOD(AFGJetPack::HasEnoughFuelInInventory, [](auto& Scope, const AFGJetPack* Self, TSubclassOf<UFGItemDescriptor> ItemClass)
	{
		if (Self && PT_IsNoCost(Self)) Scope.Override(true);
	});
	// No cost switched (our menu, advanced game settings, loading): every jetpack picks its fuel again, once
	SUBSCRIBE_METHOD_AFTER(AFGGameState::SetCheatNoCost, [](AFGGameState* Self, bool bNoCost)
	{
		if (Self) RefreshJetpackFuel(Self->GetWorld(), bNoCost);
	});
#endif
}

void FPTGameAccess::InstallGameChatHook()
{
#if !WITH_EDITOR
	// The game opens its chat from its chat key (Input_Chat). With our chat on, the game's window is hidden, so an
	// opened one is invisible and keeps the keyboard: e.g. the Enter that confirms a value in a machine window also
	// reached the game's chat key, the window closed and the player could not move until Enter was pressed again.
	SUBSCRIBE_METHOD_VIRTUAL(AFGPlayerController::Input_Chat, GetMutableDefault<AFGPlayerController>(), [](auto& Scope, AFGPlayerController* Self, const FInputActionValue& Value)
	{
		if (GPTOwnChatActive) Scope.Cancel();
	});
	UE_LOG(LogPioneerToolkit, Display, TEXT("Game chat key hook installed"));
#endif
}

void FPTGameAccess::RefreshJetpackFuel(UWorld* World, bool bNoCost)
{
	if (!World) return;
	for (TActorIterator<AFGJetPack> It(World); It; ++It)
	{
		AFGJetPack* Pack = *It;
		if (!IsValid(Pack) || !Pack->HasAuthority()) continue;
		// the jetpack takes one fuel item ahead for the next refill; with No cost that one was free.
		// No cost off: forget it, so the fuel in the tank can still be used but it does not refill for free
		if (!bNoCost) Pack->mPaidForFuel = 0.f;
		Pack->PickPreferredFuelTypeFromInventory(true);
	}
}

float FPTGameAccess::SetLiftMaxHeight(AFGConveyorLiftHologram* Hologram, float MaxHeight)
{
	if (!Hologram) return 0.f;
	const float Before = Hologram->mMaximumHeight;
	Hologram->mMaximumHeight = MaxHeight;
	return Before;
}

float FPTGameAccess::SetLiftMinHeight(AFGConveyorLiftHologram* Hologram, float MinHeight)
{
	if (!Hologram) return 0.f;
	const float Before = Hologram->mMinimumHeight;
	Hologram->mMinimumHeight = MinHeight;
	return Before;
}

float FPTGameAccess::GetLiftMinHeightVertical(const AFGConveyorLiftHologram* Hologram)
{
	return Hologram ? Hologram->mMinimumHeightWithVerticalConnection : 0.f;
}

float FPTGameAccess::GetLiftStepHeight(const AFGConveyorLiftHologram* Hologram)
{
	return Hologram ? Hologram->mStepHeight : 0.f;
}

void FPTGameAccess::InstallLiftHologramMeshHook()
{
#if !WITH_EDITOR
	// The lift hologram builds its meshes in OnRep_TopTransform (bottom piece at the start, top piece at the end).
	// For a lift going down whose height is at most one mesh (mMeshHeight, 2 m) the game places only ONE mesh: the
	// end piece is dropped. That case is meant for the game's own short lift between stacked splitters (open ends,
	// no bellows). With stubby lifts a normal 2 m lift going down hits it too and showed only its upper half.
	// Fix: for such a lift (bellows on both ends) the mesh height counts as just under the lift height while the
	// meshes are built, so the game takes its normal two-piece path (same as going up, or 3 m going down).
	// Only the hologram is affected; built lifts use their own mesh code and look right.
	SUBSCRIBE_METHOD(AFGConveyorLiftHologram::OnRep_TopTransform, [](auto& Scope, AFGConveyorLiftHologram* Self)
	{
		if (!Self) return;
		const float MeshHeight = Self->mMeshHeight;
		const float Down = -static_cast<float>(Self->mTopTransform.GetTranslation().Z);
		if (MeshHeight <= 0.f || Down <= 1.f || Down > MeshHeight) return;
		// open ends (snapped to a vertical connection or a floor hole) are the game's own short lift: leave it
		for (const TObjectPtr<UFGFactoryConnectionComponent>& Connection : Self->mSnappedConnectionComponents)
		{
			if (Connection && Connection->IsConnectionVertical()) return;
		}
		for (const TObjectPtr<AFGBuildablePassthrough>& Passthrough : Self->mSnappedPassthroughs)
		{
			if (Passthrough) return;
		}
		Self->mMeshHeight = Down - 1.f;
		Scope(Self);
		Self->mMeshHeight = MeshHeight;
		// the clearance box was fitted with the changed mesh height inside OnRep_TopTransform: fit it again
		Self->UpdateClearance();
	});
	UE_LOG(LogPioneerToolkit, Display, TEXT("Lift hologram mesh hook installed"));
#endif
}

void FPTGameAccess::InstallPathHologramDiagHook()
{
#if !WITH_EDITOR
	// Diagnosis 15.12.2026: vehicle path holograms dragged longer than the game's 100 m turn red, although the path is
	// built and split fine. Changes nothing, only writes what the game's check says (when it changes, at most 60 lines)
	SUBSCRIBE_METHOD_VIRTUAL_AFTER(AFGVehiclePathSegmentHologram::CheckValidPlacement, GetMutableDefault<AFGVehiclePathSegmentHologram>(), [](AFGVehiclePathSegmentHologram* Self)
	{
		static int32 Lines = 0;
		static FString Last;
		if (!Self || Lines >= 60) return;
		const USplineComponent* Spline = Self->mPathSplineComponent;
		const float Length = Spline ? Spline->GetSplineLength() : 0.f;
		if (Length < 9000.f) return; // only around and above the normal 100 m
		TArray<TSubclassOf<UFGConstructDisqualifier>> Disqualifiers;
		Self->GetConstructDisqualifiers(Disqualifiers);
		FString Names;
		for (const TSubclassOf<UFGConstructDisqualifier>& D : Disqualifiers) Names += GetNameSafe(D.Get()) + TEXT(" ");
		const FVehiclePathValidationInfo& Info = Self->mCurrentPathValidationInfo;
		const FString State = FString::Printf(TEXT("result %d, fail at %.0f m, shape invalid %d, max %.0f m, disqualifiers: %s"),
			(int32)Info.Result, Info.SplineValidationFailDistance / 100.f, Self->mIsPathSegmentShapeInvalid ? 1 : 0, Self->mMaxPathLength / 100.f, Names.IsEmpty() ? TEXT("none") : *Names);
		if (State == Last) return;
		Last = State;
		++Lines;
		UE_LOG(LogPioneerToolkit, Display, TEXT("Path hologram %.0f m: %s"), Length / 100.f, *State);
	});
#endif
}
