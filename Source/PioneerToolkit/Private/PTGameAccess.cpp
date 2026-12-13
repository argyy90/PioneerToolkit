#include "PTGameAccess.h"
#include "PTPerf.h"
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
#include "Hologram/FGConveyorBeltHologram.h"
#include "Hologram/FGPipelineHologram.h"
#include "Buildables/FGBuildable.h"
#include "Buildables/FGBuildableConveyorBase.h"
#include "FGBuildableSubsystem.h"
#include "FGConveyorChainActor.h"
#include "Creature/FGCreature.h"
#include "GameFramework/Controller.h"
#include "Patching/NativeHookManager.h"

bool GPTOneHitKill = false;
bool GPTNoRadiation = false;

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
