#include "PTGameAccess.h"
#include "PTLocker.h"
#include "UI/FGInteractWidget.h"
#include "PTPerf.h"
#include "PTLog.h"
#include "PTSubsystem.h"
#include "PTRemoteCallObject.h"
#include "DamageTypes/FGDamageType.h"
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
#include "WheeledVehicles/FGVehiclePathPreset.h"
#include "WheeledVehicles/FGVehiclePathValidation.h"
#include "Components/SplineComponent.h"
#include "Components/SplineMeshComponent.h"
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
#include "Buildables/FGBuildableFactory.h"
#include "PTSessionStats.h"
#include "Equipment/FGJetPack.h"
#include "Equipment/FGHoverPack.h"
#include "FGGameState.h"
#include "FGSaveSession.h"
#include "FGCircuitSubsystem.h"
#include "FGCentralStorageSubsystem.h"
#include "FGUnlockSubsystem.h"
#include "Buildables/FGCentralStorageContainer.h"
#include "Async/Async.h"
#include "TimerManager.h"
#include "Engine/GameInstance.h"
#include "GameFramework/WorldSettings.h"
#include "Equipment/FGBuildGun.h"
#include "Equipment/FGBuildGunDismantle.h"
#include "PTActivity.h"
#include "PTCompat.h"
#include "FGDriveablePawn.h"
#include "UObject/UnrealType.h"

/** normal maximum length of a vehicle path segment (cm) while long paths are on, 0 = off (set by the subsystem) */
float GPTLongPathNormalMax = 0.f;
bool GPTOwnChatActive = false; // set by the subsystem every frame
double GPTLastSaveTime = 0.0;
float GPTDepotUploadTime = 0.f; // seconds per item for the depot upload, 0 = the game's own (set by the subsystem)

void FPTGameAccess::SetFlySpeeds(UFGCharacterMovementComponent* Movement, float SprintSpeed, float VerticalSpeed, float VerticalSprintSpeed)
{
	if (!Movement || PTCompat::IsOff(EPTCompat::Fly)) return;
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
	return Schematic && PTCompat::IsOn(EPTCompat::ResearchTime) ? Schematic->mTimeToComplete : 0.f;
}

void FPTGameAccess::SetTimeToComplete(UFGSchematic* Schematic, float Seconds)
{
	if (Schematic && PTCompat::IsOn(EPTCompat::ResearchTime) && FMath::IsFinite(Seconds)) Schematic->mTimeToComplete = FMath::Max(0.f, Seconds);
}


uint8 FPTGameAccess::GetPurityOverride(const AFGResourceNode* Node)
{
	return Node && PTCompat::IsOn(EPTCompat::NodePurity) ? (uint8)Node->mPurityOverride.GetValue() : (uint8)RP_MAX;
}

void FPTGameAccess::RefreshAllExtractors(UWorld* World)
{
	if (!World || PTCompat::IsOff(EPTCompat::NodePurity)) return;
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
	if (!World || Nodes.Num() == 0 || PTCompat::IsOff(EPTCompat::NodePurity)) return;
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
	return IsValid(Generator) && PTCompat::IsOn(EPTCompat::NodePurity) ? Generator->mExtractableResource.Get() : nullptr;
}

void FPTGameAccess::FindBrokenTickGroupChains(UWorld* World, TSet<AFGConveyorChainActor*>& OutChains)
{
	AFGBuildableSubsystem* Buildables = World && PTCompat::IsOn(EPTCompat::MassUpgrade) ? AFGBuildableSubsystem::Get(World) : nullptr;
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
	return Character && PTCompat::IsOn(EPTCompat::FallDamage) ? Character->mFallDamageCurveOverride.Get() : nullptr;
}

void FPTGameAccess::InstallOneHitKillHook()
{
#if !WITH_EDITOR
	// every hit goes through AdjustDamage (weapons, nobelisks, melee, radiation): one hit kill and no radiation
	SUBSCRIBE_METHOD(UFGHealthComponent::AdjustDamage, [](auto& Scope, UFGHealthComponent* Self, AActor* DamagedActor, float DamageAmount, const UDamageType* DamageType, AController* InstigatedBy, AActor* DamageCauser)
	{
		PTPerf::FScope PerfScope(PTPerf::HookDamage);
		// no radiation: radiation damage to the player is dropped (each player by their own toggle)
		if (DamageAmount > 0.f && DamageType && DamagedActor && DamagedActor->IsA<AFGCharacterPlayer>()
			&& DamageType->GetClass()->GetName().Contains(TEXT("Radiation"))
			&& UPTRemoteCallObject::HasPlayerFlag(DamagedActor, EPTPlayerFlag::NoRadiation))
		{
			Scope.Override(0.f);
			return;
		}
		// no fall damage for a joined client's player (our own player uses the fall damage curve, see TickPlayerExtras)
		if (DamageAmount > 0.f && DamageType)
		{
			if (const AFGCharacterPlayer* Player = Cast<AFGCharacterPlayer>(DamagedActor))
			{
				const TSubclassOf<UFGDamageType> FallType = Player->GetFallDamageDamageType();
				const bool bFall = (FallType && DamageType->IsA(FallType)) || DamageType->GetClass()->GetName().Contains(TEXT("Fall"));
				if (bFall && !Player->IsLocallyControlled() && UPTRemoteCallObject::HasPlayerFlag(Player, EPTPlayerFlag::NoFallDamage))
				{
					Scope.Override(0.f);
					return;
				}
			}
		}
		// easter egg: Iris trips along when the local player takes fall damage (checked inside, cheap)
		if (DamageAmount > 0.f && DamageType)
		{
			if (const AFGCharacterPlayer* Player = Cast<AFGCharacterPlayer>(DamagedActor))
			{
				const TSubclassOf<UFGDamageType> FallType = Player->GetFallDamageDamageType();
				if (Player->IsLocallyControlled() && ((FallType && DamageType->IsA(FallType)) || DamageType->GetClass()->GetName().Contains(TEXT("Fall"))))
				{
					if (APTSubsystem* Sub = APTSubsystem::Get(Player)) Sub->OnIrisFallDamage();
				}
			}
		}
		if (DamageAmount <= 0.f || !DamagedActor || !DamagedActor->IsA<AFGCreature>()) return;
		// the player who hit: by controller, else the weapon / projectile's instigator; each player by their own toggle
		const AActor* Hitter = InstigatedBy ? InstigatedBy->GetPawn() : nullptr;
		if (!Hitter && DamageCauser) Hitter = DamageCauser->IsA<AFGCharacterPlayer>() ? DamageCauser : DamageCauser->GetInstigator();
		if (!Hitter || !UPTRemoteCallObject::HasPlayerFlag(Hitter, EPTPlayerFlag::OneHitKill)) return;
		const float Health = Self ? Self->GetCurrentHealth() : 0.f;
		Scope.Override(FMath::Max(Health * 10.f, 1000000.f));
	});
#endif
}

static bool PT_IsNoCost(const UObject* Context)
{
	const UWorld* World = Context ? Context->GetWorld() : nullptr;
	const AFGGameState* GS = World ? World->GetGameState<AFGGameState>() : nullptr;
	if (GS && GS->GetCheatNoCost()) return true;
	// No cost only for the admin (admin panel): the player's own build cost rule
	const AActor* Actor = Cast<AActor>(Context);
	const APawn* Pawn = Actor ? Cast<APawn>(Actor->GetInstigator() ? Actor->GetInstigator() : Actor->GetOwner()) : nullptr;
	const AFGPlayerState* PS = Pawn ? Pawn->GetPlayerState<AFGPlayerState>() : nullptr;
	return PS && PS->GetPlayerRules().NoBuildCost;
}

void FPTGameAccess::SetNoBuildCost(AFGPlayerState* PlayerState, bool bNoCost)
{
	if (PlayerState && PlayerState->GetPlayerRules().NoBuildCost != bNoCost) PlayerState->SetNoBuildCost(bNoCost);
}

void FPTGameAccess::InstallJetpackFuelHook()
{
#if !WITH_EDITOR
	// The jetpack only switches to a fuel that is in the inventory. With No cost it keeps the last one
	// forever. While No cost is on: the preferred fuel always counts as available. Off: game behaviour.
	SUBSCRIBE_METHOD(AFGJetPack::FindPreferredFuelTypeFromInventory, [](auto& Scope, AFGJetPack* Self)
	{
		if (!Self || PTCompat::IsOff(EPTCompat::JetpackFuel) || !PT_IsNoCost(Self)) return;
		const int32 Selected = Self->mSelectedFuelType;
		if (Self->mAllowedFuelTypes.IsValidIndex(Selected)) Scope.Override(Selected);
	});
	SUBSCRIBE_METHOD(AFGJetPack::HasEnoughFuelInInventory, [](auto& Scope, const AFGJetPack* Self, TSubclassOf<UFGItemDescriptor> ItemClass)
	{
		if (Self && PTCompat::IsOn(EPTCompat::JetpackFuel) && PT_IsNoCost(Self)) Scope.Override(true);
	});
	// No cost switched (our menu, advanced game settings, loading): every jetpack picks its fuel again, once
	SUBSCRIBE_METHOD_AFTER(AFGGameState::SetCheatNoCost, [](AFGGameState* Self, bool bNoCost)
	{
		if (Self) RefreshJetpackFuel(Self->GetWorld(), bNoCost);
	});
#endif
}

void FPTGameAccess::InstallHoverpackNoDriftHook()
{
#if !WITH_EDITOR
	// "Hoverpack", friction slider at "stops at once": while hovering, the game lets the pioneer glide on after the movement keys
	// are released. After every movement step: hovering + no movement key held -> horizontal speed 0 (up / down stays).
	// Runs where the move is simulated: the moving player's own game and the server (host / dedicated server, by the
	// player's flag from UPTRemoteCallObject), so both agree and the server does not pull the player back.
	// Acceleration is the input the move was made with (the server gets the same value with the move);
	// its Z is always 0 outside flying / swimming, so only X / Y count.
	SUBSCRIBE_METHOD_VIRTUAL_AFTER(UFGCharacterMovementComponent::OnMovementUpdated, GetMutableDefault<UFGCharacterMovementComponent>(),
		[](UFGCharacterMovementComponent* Self, float DeltaSeconds, const FVector& OldLocation, const FVector& OldVelocity)
	{
		// cheap checks first: this runs for every movement step of every player
		if (!Self || Self->MovementMode != MOVE_Custom || Self->CustomMovementMode != (uint8)ECustomMovementMode::CMM_Hover) return;
		if (PTCompat::IsOff(EPTCompat::Hoverpack)) return; // game update protection
		if (Self->Velocity.SizeSquared2D() < 1.f || !Self->GetCurrentAcceleration().IsNearlyZero(1.f)) return;
		ACharacter* Character = Self->GetCharacterOwner();
		if (!Character || !UPTRemoteCallObject::HasPlayerFlag(Character, EPTPlayerFlag::HoverpackNoDrift)) return;
		// a joined client whose server has no toolkit: the server would keep the glide and pull us back, so not here
		if (!Character->HasAuthority())
		{
			AFGPlayerController* PC = Cast<AFGPlayerController>(Character->GetController());
			if (!PC || !PC->GetRemoteCallObjectOfClass<UPTRemoteCallObject>()) return;
		}
		static bool bLogged = false;
		if (!bLogged)
		{
			bLogged = true;
			UE_LOG(LogPioneerToolkit, Display, TEXT("Hoverpack no drift: stopped %s (%.0f cm/s)"), *GetNameSafe(Character), Self->Velocity.Size2D());
		}
		Self->Velocity.X = 0.f;
		Self->Velocity.Y = 0.f;
	});
#endif
}

void FPTGameAccess::InstallHoverpackVelocityHook()
{
#if !WITH_EDITOR
	// PhysHover adds the up / down input to the velocity, then CalcVelocity does the sideways input and the friction.
	// Acceleration: the game takes the hoverpack's only for up / down, sideways the pioneer's normal one. That one is
	// scaled like the hoverpack's (APTSubsystem::ApplyHoverpack set it), only during the calculation: the input saved
	// with the move stays as it was, so server and client agree.
	// Friction: the game has one for all directions. With own values the calculation runs without the up / down speed,
	// which gets its own friction here.
	SUBSCRIBE_METHOD_VIRTUAL(UFGCharacterMovementComponent::CalcVelocity, GetMutableDefault<UFGCharacterMovementComponent>(),
		[](auto& Scope, UFGCharacterMovementComponent* Self, float DeltaSeconds, float Friction, bool bFluid, float BrakingDeceleration)
	{
		// cheap checks first: this runs for every movement step of every player
		if (!Self || Self->MovementMode != MOVE_Custom || Self->CustomMovementMode != (uint8)ECustomMovementMode::CMM_Hover) return;
		if (PTCompat::IsOff(EPTCompat::Hoverpack)) return; // game update protection
		const AFGHoverPack* Pack = Self->GetCachedHoverPack();
		const ACharacter* Character = Self->GetCharacterOwner();
		if (!IsValid(Pack) || !Character) return;
		// the game would not calculate anything either
		if (DeltaSeconds < UCharacterMovementComponent::MIN_TICK_TIME || Self->HasAnimRootMotion() || Character->GetLocalRole() == ROLE_SimulatedProxy) return;

		const AFGHoverPack* Game = Pack->GetClass()->GetDefaultObject<AFGHoverPack>();
		const float GameAcceleration = Game->GetHoverAccelerationSpeed(false);
		const float AccelerationScale = GameAcceleration < 1.f ? 1.f : Pack->GetHoverAccelerationSpeed(false) / GameAcceleration;

		// by the field's name: the game's GetFriction() is inline, after a game update it could read the wrong memory
		static const FFloatProperty* FrictionField = FindFProperty<FFloatProperty>(AFGHoverPack::StaticClass(), TEXT("mHoverFriction"));
		if (!FrictionField) return;
		const float GameFriction = FrictionField->GetPropertyValue_InContainer(Game);
		float VerticalFriction = GameFriction;
		FPTHoverpack Values;
		if (UPTRemoteCallObject::GetHoverpack(Character, Values) && Values.VerticalFriction >= 0.f)
		{
			// a joined client whose server has no toolkit: the server would keep the game's friction and pull us back
			AFGPlayerController* PC = Character->HasAuthority() ? nullptr : Cast<AFGPlayerController>(Character->GetController());
			if (Character->HasAuthority() || (PC && PC->GetRemoteCallObjectOfClass<UPTRemoteCallObject>())) VerticalFriction = Values.VerticalFriction;
		}
		const bool bOwnVertical = !FMath::IsNearlyEqual(VerticalFriction, GameFriction) || !FMath::IsNearlyEqual(Friction, GameFriction);
		if (!bOwnVertical && FMath::IsNearlyEqual(AccelerationScale, 1.f)) return; // switch off or the game's values

		const FVector Input = Self->Acceleration;
		const double SpeedZ = Self->Velocity.Z;
		if (bOwnVertical) Self->Velocity.Z = 0.0;
		Self->Acceleration = Input * AccelerationScale;
		Scope(Self, DeltaSeconds, Friction, bFluid, BrakingDeceleration);
		Self->Acceleration = Input;
		if (!bOwnVertical) return;

		// jump / crouch held in the direction of movement: never more than the game's friction, else a high one would
		// only make climbing slow. Same input on the server: both keys are part of the move that is sent.
		const int32 InputZ = (Self->mIsPressingJump ? 1 : 0) - (Self->bWantsToCrouch ? 1 : 0);
		const bool bHeld = InputZ * SpeedZ > 0.0;
		if (bHeld) VerticalFriction = FMath::Min(VerticalFriction, GameFriction);
		// like the game slows down without input: braking (friction * BrakingFrictionFactor) plus fluid friction
		Self->Velocity.Z = VerticalFriction >= FPTHoverpack::StopAtOnce ? 0.0
			: SpeedZ * FMath::Exp(-VerticalFriction * (Self->BrakingFrictionFactor + 1.f) * DeltaSeconds);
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
	if (!World || PTCompat::IsOff(EPTCompat::JetpackFuel)) return;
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
	if (!Hologram || PTCompat::IsOff(EPTCompat::BuildLength)) return 0.f;
	const float Before = Hologram->mMaximumHeight;
	Hologram->mMaximumHeight = MaxHeight;
	return Before;
}

float FPTGameAccess::SetLiftMinHeight(AFGConveyorLiftHologram* Hologram, float MinHeight)
{
	if (!Hologram || PTCompat::IsOff(EPTCompat::BuildLength)) return 0.f;
	const float Before = Hologram->mMinimumHeight;
	Hologram->mMinimumHeight = MinHeight;
	return Before;
}

float FPTGameAccess::GetLiftMinHeightVertical(const AFGConveyorLiftHologram* Hologram)
{
	return Hologram && PTCompat::IsOn(EPTCompat::BuildLength) ? Hologram->mMinimumHeightWithVerticalConnection : 0.f;
}

float FPTGameAccess::GetLiftStepHeight(const AFGConveyorLiftHologram* Hologram)
{
	return Hologram && PTCompat::IsOn(EPTCompat::BuildLength) ? Hologram->mStepHeight : 0.f;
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
		if (!Self || PTCompat::IsOff(EPTCompat::BuildLength)) return;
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

void FPTGameAccess::InstallLongPathHologramHook()
{
#if !WITH_EDITOR
	// Log 15.12.2026: a straight path on flat foundations turns red as soon as it is longer than the game's 100 m
	// ("no floor" / "static obstacle" somewhere around 80-100 m), although nothing is there. The game's vehicle check
	// is made for segments up to 100 m. The path is split into pieces of at most that length right after building
	// anyway, so a long hologram is checked the same way: piece by piece. A real problem in a piece stays red.
	SUBSCRIBE_METHOD_VIRTUAL_AFTER(AFGVehiclePathSegmentHologram::CheckValidPlacement, GetMutableDefault<AFGVehiclePathSegmentHologram>(), [](AFGVehiclePathSegmentHologram* Self)
	{
		FPTGameAccess::CheckLongPathHologram(Self);
	});
#endif
}

void FPTGameAccess::CheckLongPathHologram(AFGVehiclePathSegmentHologram* Self)
{
	const float NormalMax = GPTLongPathNormalMax;
	if (!Self || NormalMax <= 100.f || PTCompat::IsOff(EPTCompat::BuildLength)) return;

	// Log 15.12.2026: at the 100 m mark the game says the path is fine (can build, state OK, no disqualifiers, vehicle
	// check valid) and keeps the same material, yet the line turns red: only its color data changes. So a long path the
	// game itself accepts gets the color data the game gave the same path below 100 m (noted here while it was short).
	static TArray<float> OkColorData;
	if (Self->CanConstruct() && Self->GetHologramMaterialState() == EHologramMaterialState::HMS_OK && Self->mPathSplineComponent
		&& Self->mCurrentPathValidationInfo.Result == EVehiclePathValidationResult::Valid && Self->mSplineMeshComponents.Num() > 0 && Self->mSplineMeshComponents[0])
	{
		if (Self->mPathSplineComponent->GetSplineLength() <= NormalMax)
		{
			OkColorData = Self->mSplineMeshComponents[0]->GetCustomPrimitiveData().Data;
		}
		else if (OkColorData.Num() > 0)
		{
			for (USplineMeshComponent* M : Self->mSplineMeshComponents)
			{
				if (!M) continue;
				const TArray<float>& Now = M->GetCustomPrimitiveData().Data;
				for (int32 i = 0; i < OkColorData.Num(); ++i)
				{
					if (!Now.IsValidIndex(i) || Now[i] != OkColorData[i]) M->SetCustomPrimitiveDataFloat(i, OkColorData[i]);
				}
			}
		}
	}
	FVehiclePathValidationInfo& Info = Self->mCurrentPathValidationInfo;
	if (Info.Result == EVehiclePathValidationResult::Valid || Info.Result == EVehiclePathValidationResult::InvalidShape) return;
	const USplineComponent* Spline = Self->mPathSplineComponent;
	const UFGVehiclePathPreset* Preset = Self->mCurrentPathValidationVehicleClass;
	if (!Spline || !Preset) return;
	const float Length = Spline->GetSplineLength();
	if (Length <= NormalMax + 50.f) return;

	// same piece length as the split after building
	const int32 Pieces = FMath::CeilToInt(Length / NormalMax);
	const float Piece = Length / Pieces;
	const FVector Start = Spline->GetLocationAtDistanceAlongSpline(0.f, ESplineCoordinateSpace::World);
	const FVector End = Spline->GetLocationAtDistanceAlongSpline(Length, ESplineCoordinateSpace::World);

	// the hologram is checked every frame: same shape as last time -> same answer
	static FVector LastStart = FVector::ZeroVector;
	static FVector LastEnd = FVector::ZeroVector;
	static float LastLength = -1.f;
	static const UFGVehiclePathPreset* LastPreset = nullptr;
	static bool bLastValid = false;
	static float LastVirtual = 0.f;
	bool bValid = true;
	float Virtual = 0.f;
	if (FMath::IsNearlyEqual(LastLength, Length, 1.f) && LastStart.Equals(Start, 1.f) && LastEnd.Equals(End, 1.f) && LastPreset == Preset)
	{
		bValid = bLastValid;
		Virtual = LastVirtual;
	}
	else
	{
		// outer = the hologram: the check traces in its world (not registered, so local = world space)
		USplineComponent* Part = NewObject<USplineComponent>(Self, NAME_None, RF_Transient);
		for (int32 i = 0; i < Pieces && bValid; ++i)
		{
			// points every meter along this piece of the hologram's spline
			TArray<FVector> Points;
			const float From = i * Piece;
			const float To = FMath::Min(Length, (i + 1) * Piece);
			const int32 Steps = FMath::Max(1, FMath::CeilToInt((To - From) / 100.f));
			for (int32 s = 0; s <= Steps; ++s)
			{
				Points.Add(Spline->GetLocationAtDistanceAlongSpline(FMath::Lerp(From, To, (float)s / Steps), ESplineCoordinateSpace::World));
			}
			Part->SetSplinePoints(Points, ESplineCoordinateSpace::World, true);
			const FVehiclePathValidationInfo PartInfo = UFGVehiclePathValidation::ValidateVehiclePathSegment(Part, Preset->mPathValidationConfig, 0.f);
			if (PartInfo.Result != EVehiclePathValidationResult::Valid) bValid = false;
			Virtual += PartInfo.VirtualPathLength;
		}
		Part->MarkAsGarbage();
		LastStart = Start; LastEnd = End; LastLength = Length; LastPreset = Preset; bLastValid = bValid; LastVirtual = Virtual;
	}
	if (!bValid) return; // a real problem in one of the pieces: stays red

	// every piece is fine: no vehicle check complaint (other disqualifiers, e.g. "too long", stay)
	Info.Result = EVehiclePathValidationResult::Valid;
	Info.SplineValidationFailDistance = 0.f;
	Info.VirtualPathLength = Virtual;
	TArray<TSubclassOf<UFGConstructDisqualifier>> Keep;
	for (const TSubclassOf<UFGConstructDisqualifier>& D : Self->mConstructDisqualifiers)
	{
		bool bFromCheck = false;
		for (const TPair<EVehiclePathValidationResult, TSubclassOf<UFGConstructDisqualifier>>& Pair : Self->mPathValidationResultToDisqualifier)
		{
			if (Pair.Value == D && Pair.Key != EVehiclePathValidationResult::InvalidShape) { bFromCheck = true; break; }
		}
		if (!bFromCheck) Keep.Add(D);
	}
	Self->ResetConstructDisqualifiers();
	for (const TSubclassOf<UFGConstructDisqualifier>& D : Keep) Self->AddConstructDisqualifier(D);
	Self->UpdateHologramVisualState();
	Self->UpdatePathVisualizationHandle();
}

// ---------------------------------------------------------------- playtime popup (time bar, click on Session)

FString FPTGameAccess::GetSessionName(const AFGGameState* GameState)
{
	static const FStrProperty* Prop = FindFProperty<FStrProperty>(AFGGameState::StaticClass(), TEXT("mReplicatedSessionName"));
	return GameState && Prop ? Prop->GetPropertyValue_InContainer(GameState) : FString();
}

AFGCharacterPlayer* FPTGameAccess::GetDriver(const AFGDriveablePawn* Vehicle)
{
	static const FObjectPropertyBase* Prop = FindFProperty<FObjectPropertyBase>(AFGDriveablePawn::StaticClass(), TEXT("mDriver"));
	return Vehicle && Prop ? Cast<AFGCharacterPlayer>(Prop->GetObjectPropertyValue_InContainer(Vehicle)) : nullptr;
}

FText FPTGameAccess::GetDisplayNameOf(const UObject* Object)
{
	const FTextProperty* Prop = Object ? FindFProperty<FTextProperty>(Object->GetClass(), TEXT("mDisplayName")) : nullptr;
	return Prop ? Prop->GetPropertyValue_InContainer(Object) : FText::GetEmpty();
}

int32 FPTGameAccess::GetPlayDurationWhenLoaded(const AFGGameState* GameState)
{
	return GameState && PTCompat::IsOn(EPTCompat::PlayTime) ? GameState->mPlayDurationWhenLoaded : 0;
}

void FPTGameAccess::AddPlayDurationWhenLoaded(AFGGameState* GameState, int32 Seconds)
{
	if (GameState && PTCompat::IsOn(EPTCompat::PlayTime)) GameState->mPlayDurationWhenLoaded = FMath::Max(0, GameState->mPlayDurationWhenLoaded + Seconds);
}

float FPTGameAccess::GetSecondsToAutosave(UWorld* World)
{
	UFGSaveSession* Session = World && PTCompat::IsOn(EPTCompat::PlayTime) ? UFGSaveSession::Get(World) : nullptr;
	if (!Session || Session->mAutosaveInterval <= 0.f || !Session->mAutosaveHandle.IsValid()) return -1.f;
	// the timer lives in the world's timer manager; the game instance's one is asked too, to be safe
	float Left = World->GetTimerManager().GetTimerRemaining(Session->mAutosaveHandle);
	if (Left < 0.f && World->GetGameInstance()) Left = World->GetGameInstance()->GetTimerManager().GetTimerRemaining(Session->mAutosaveHandle);
	if (Left < 0.f) return -1.f;
	// the timer runs in game time: with Game speed (time dilation) it runs faster, shown in real seconds
	const float Dilation = World->GetWorldSettings() ? World->GetWorldSettings()->GetEffectiveTimeDilation() : 1.f;
	return Dilation > KINDA_SMALL_NUMBER ? Left / Dilation : Left;
}

void FPTGameAccess::InstallSaveTimeHook()
{
#if !WITH_EDITOR
	// manual saves and autosaves both start here; only the time is noted (one assignment, nothing else)
	SUBSCRIBE_METHOD_AFTER(UFGSaveSession::SaveGame, [](UFGSaveSession* Self, const FString& FileName, FOnSaveGameComplete Complete, void* UserData)
	{
		GPTLastSaveTime = FPlatformTime::Seconds();
	});
	UE_LOG(LogPioneerToolkit, Display, TEXT("Save time hook installed"));
#endif
}

void FPTGameAccess::InstallFuseHook()
{
#if !WITH_EDITOR
	// a fuse blew somewhere (the game calls this once for the circuits that lost power); Iris decides herself if she shows up
	SUBSCRIBE_METHOD_AFTER(AFGCircuitSubsystem::PowerCircuit_OnFuseSet, [](AFGCircuitSubsystem* Self, const TArray<UFGPowerCircuit*>& Circuits)
	{
		if (APTSubsystem* Sub = Self ? APTSubsystem::Get(Self) : nullptr) Sub->OnIrisPowerOut();
	});
#endif
}

void FPTGameAccess::InstallDepotUploadHook()
{
#if !WITH_EDITOR
	// dimensional depot upload: both getters of the upload time (uploaders in the world read the central storage one,
	// which asks the unlock subsystem; the player's inventory upload reads one of them). Off (0): the game's value.
	SUBSCRIBE_METHOD(AFGCentralStorageSubsystem::GetCentralStorageTimeToUpload, [](auto& Scope, const AFGCentralStorageSubsystem* Self)
	{
		const float Time = GPTDepotUploadTime; // read once: the subsystem can set it to 0 in between
		if (Time > 0.f && PTCompat::IsOn(EPTCompat::DepotUpload)) Scope.Override(Time);
	});
	SUBSCRIBE_METHOD(AFGUnlockSubsystem::GetCentralStorageTimeToUpload, [](auto& Scope, const AFGUnlockSubsystem* Self)
	{
		const float Time = GPTDepotUploadTime; // read once: the subsystem can set it to 0 in between
		if (Time > 0.f && PTCompat::IsOn(EPTCompat::DepotUpload)) Scope.Override(Time);
	});
	// an uploader uploads at most one item per factory tick, so short times are rounded up to whole frames
	// (1200 / min needs 20 per second). While the switch is on the toolkit does the uploader's timing itself:
	// the game's timer is held far below its goal during the game's tick (no upload of its own), the toolkit counts
	// the items due at the chosen rate and uploads them on the game thread, and the timer shows the progress again.
	SUBSCRIBE_METHOD_VIRTUAL(AFGCentralStorageContainer::Factory_Tick, GetMutableDefault<AFGCentralStorageContainer>(), [](auto& Scope, AFGCentralStorageContainer* Self, float DeltaTime)
	{
		// read once: the switch can be turned off on the game thread while this runs on a factory thread. Read twice,
		// the timer could be held down here and then not given back (the uploader would never upload again).
		const float Time = GPTDepotUploadTime;
		if (Time <= 0.f || !Self || !Self->HasAuthority() || PTCompat::IsOff(EPTCompat::DepotUpload)) return;
		const float Progress = Self->mUploadTimer; // the toolkit's own count from the last tick (part of an item)
		Self->mUploadTimer = -1.0e9f;
		Scope(Self, DeltaTime);
		DepotUploadTick(Self, DeltaTime, Progress, Time);
	});
#endif
}

void FPTGameAccess::DepotUploadTick(AFGCentralStorageContainer* Self, float DeltaTime, float Progress, float Time)
{
	// runs inside the uploader's factory tick, which the game runs on worker threads (ParallelFor). Uploading touches
	// the player's shopping list and timers (game thread only, crash otherwise): here only the count is worked out,
	// the uploads themselves run on the game thread. The part of an item already counted is kept in the uploader's
	// own timer (seconds, like the game keeps it), so nothing is shared between threads and nothing needs a lock.
	if (!Self) return;
	if (Time <= 0.f || !FMath::IsFinite(Progress))
	{
		Self->mUploadTimer = 0.f; // never leave the held-down timer behind
		return;
	}
	float Owed = FMath::Clamp(Progress / Time, 0.f, 0.999f) + FMath::Max(DeltaTime, 0.f) / Time;
	const int32 Due = FMath::Min(FMath::FloorToInt(Owed), 100);
	Owed = FMath::Clamp(Owed - (float)Due, 0.f, 0.999f);
	Progress = Owed;
	Self->mUploadTimer = Progress * Time; // progress bar of the uploader window, saved with the game as before
	if (Due <= 0) return;
	TWeakObjectPtr<AFGCentralStorageContainer> Weak(Self);
	AsyncTask(ENamedThreads::GameThread, [Weak, Due]()
	{
		PTPerf::FScope PerfScope(PTPerf::HookDepot);
		AFGCentralStorageContainer* Uploader = Weak.Get();
		if (!Uploader || GPTDepotUploadTime <= 0.f || PTCompat::IsOff(EPTCompat::DepotUpload)) return;
		// the game's own upload checks its timer: it is set to "due" for each item and given back afterwards.
		// Nothing to upload (empty, or the item is full in the depot): those items are simply not due any more.
		const float SavedTimer = Uploader->mUploadTimer;
		for (int32 i = 0; i < Due && !Uploader->IsUploadInventoryEmpty(); ++i)
		{
			Uploader->mUploadTimer = Uploader->mTimeToUpload + 1.f;
			if (!Uploader->CanUploadItem()) break;
			Uploader->TryUploadItem();
		}
		Uploader->mUploadTimer = SavedTimer;
	});
}

void FPTGameAccess::InstallLockerWindowHook()
{
#if !WITH_EDITOR
	// every game window opened from a building passes here; PTLocker only acts on the locker's ("Customize Pioneer")
	SUBSCRIBE_METHOD_VIRTUAL_AFTER(UFGInteractWidget::NativeConstruct, GetMutableDefault<UFGInteractWidget>(), [](UFGInteractWidget* Self)
	{
		PTLocker::OnWindowConstructed(Self);
	});
	SUBSCRIBE_METHOD_VIRTUAL(UFGInteractWidget::NativeDestruct, GetMutableDefault<UFGInteractWidget>(), [](auto& Scope, UFGInteractWidget* Self)
	{
		PTLocker::OnWindowDestructed(Self);
	});
	UE_LOG(LogPioneerToolkit, Display, TEXT("Locker window hook installed"));
#endif
}

void FPTGameAccess::InstallDismantleHook()
{
#if !WITH_EDITOR
	// runs on the server (also for the host's own build gun) before the dismantle: the buildings are still there
	SUBSCRIBE_METHOD_VIRTUAL(UFGBuildGunStateDismantle::Server_DismantleActors_Implementation, GetMutableDefault<UFGBuildGunStateDismantle>(), [](auto& Scope, UFGBuildGunStateDismantle* Self,
		const TArray<AActor*>& SelectedActors, const TArray<FDismantleLightweightBundle>& LightweightBundles)
	{
		const AFGBuildGun* Gun = Self ? Self->GetBuildGun() : nullptr;
		PTActivity::OnDismantle(Gun ? Gun->GetInstigator() : nullptr, SelectedActors, LightweightBundles);
	});
#endif
}

void FPTGameAccess::InstallProductionHook()
{
#if !WITH_EDITOR
	// "Call this when we finished a production cycle, like produced a recipe or extracted an ore" (game header).
	// Only the base class has it (fracking extractors override and call it): one hook for all factories.
	// Runs on the factory threads: PTSessionStats only reads the building and counts under a lock.
	SUBSCRIBE_METHOD_VIRTUAL_AFTER(AFGBuildableFactory::Factory_ProductionCycleCompleted, GetMutableDefault<AFGBuildableFactory>(), [](AFGBuildableFactory* Self, float OverProductionRate)
	{
		PTSessionStats::OnProductionCycle(Self);
	});
#endif
}
