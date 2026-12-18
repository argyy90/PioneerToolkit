#include "PTRemoteCallObject.h"
#include "PTGameAccess.h"
#include "PTLog.h"
#include "FGCharacterMovementComponent.h"
#include "FGCharacterPlayer.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Net/UnrealNetwork.h"

void UPTRemoteCallObject::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UPTRemoteCallObject, DummyReplicatedField);
}

void UPTRemoteCallObject::BeginDestroy()
{
	StopKeepTimer();
	Super::BeginDestroy();
}

bool UPTRemoteCallObject::CanUse() const
{
	return true; // installed on the server = everyone may use it
}

void UPTRemoteCallObject::ApplyFlySpeeds(UFGCharacterMovementComponent* Move, float Speed, float SprintSpeed)
{
	if (!Move) return;
	Speed = FMath::Clamp(Speed, 100.f, 1000000.f);
	SprintSpeed = FMath::Clamp(SprintSpeed, Speed, 1000000.f);
	Move->MaxFlySpeed = Speed;
	Move->BrakingDecelerationFlying = Speed * 4.f;
	FPTGameAccess::SetFlySpeeds(Move, SprintSpeed, Speed, SprintSpeed);
}

void UPTRemoteCallObject::StartKeepTimer()
{
	UWorld* World = GetWorld();
	if (!World || World->GetTimerManager().IsTimerActive(KeepTimer)) return;
	TWeakObjectPtr<UPTRemoteCallObject> WeakSelf = this;
	World->GetTimerManager().SetTimer(KeepTimer, [WeakSelf]() { if (UPTRemoteCallObject* Self = WeakSelf.Get()) Self->KeepFlyApplied(); }, 0.2f, true);
}

void UPTRemoteCallObject::StopKeepTimer()
{
	if (!KeepTimer.IsValid()) return;
	if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(KeepTimer);
	KeepTimer.Invalidate();
}

void UPTRemoteCallObject::KeepFlyApplied()
{
	AFGCharacterPlayer* Player = GetOwnerPlayerCharacter();
	UFGCharacterMovementComponent* Move = Player ? Player->GetFGMovementComponent() : nullptr;
	if (!Move) return; // no pawn right now (respawn, vehicle): try again next time
	if (!bWantFly) { StopKeepTimer(); return; }
	ApplyFlySpeeds(Move, WantSpeed, WantSprint); // a few float writes: just set them again
	const bool bCollision = !(bWantNoCollision && Move->MovementMode == MOVE_Flying);
	if (Player->GetActorEnableCollision() != bCollision) Player->SetActorEnableCollision(bCollision);
}

void UPTRemoteCallObject::Server_SetFly_Implementation(bool bFly, float Speed, float SprintSpeed)
{
	AFGCharacterPlayer* Player = GetOwnerPlayerCharacter();
	UFGCharacterMovementComponent* Move = Player ? Player->GetFGMovementComponent() : nullptr;
	if (!Move || !CanUse()) return;
	bWantFly = bFly;
	if (bFly)
	{
		WantSpeed = Speed;
		WantSprint = SprintSpeed;
		// what the engine's "fly" cheat does on the server; the game's own Server_CheatFly refuses without cheats
		Move->bCheatFlying = true;
		Move->SetMovementMode(MOVE_Flying);
		ApplyFlySpeeds(Move, Speed, SprintSpeed);
		Player->ClientCheatFly();
		StartKeepTimer();
	}
	else
	{
		bWantNoCollision = false;
		StopKeepTimer();
		Move->bCheatFlying = false;
		Move->SetMovementMode(MOVE_Falling);
		Player->SetActorEnableCollision(true);
		Player->ClientCheatWalk();
	}
	UE_LOG(LogPioneerToolkit, Display, TEXT("Multiplayer: %s fly %s"), *GetNameSafe(Player), bFly ? TEXT("on") : TEXT("off"));
}

void UPTRemoteCallObject::Server_SetFlySpeed_Implementation(float Speed, float SprintSpeed)
{
	if (!CanUse()) return;
	WantSpeed = Speed;
	WantSprint = SprintSpeed;
	AFGCharacterPlayer* Player = GetOwnerPlayerCharacter();
	if (Player) ApplyFlySpeeds(Player->GetFGMovementComponent(), Speed, SprintSpeed);
}

void UPTRemoteCallObject::Server_SetCollision_Implementation(bool bEnable)
{
	if (!CanUse()) return;
	// the client asks for no collision only while it flies. Not checked against the server's movement mode here:
	// the server can still be "walking" for a moment (older client moves), that refused no clip before.
	bWantNoCollision = !bEnable;
	if (AFGCharacterPlayer* Player = GetOwnerPlayerCharacter())
	{
		if (Player->GetActorEnableCollision() != bEnable) Player->SetActorEnableCollision(bEnable);
	}
	if (bWantNoCollision) StartKeepTimer();
	UE_LOG(LogPioneerToolkit, Display, TEXT("Multiplayer: no clip %s"), bEnable ? TEXT("off") : TEXT("on"));
}

void UPTRemoteCallObject::Server_Teleport_Implementation(FVector Location, float Yaw)
{
	AFGCharacterPlayer* Player = GetOwnerPlayerCharacter();
	if (!Player || !CanUse()) return;
	if (Player->TeleportTo(Location, FRotator(0.f, Yaw, 0.f), false, true))
	{
		if (UCharacterMovementComponent* Move = Player->GetCharacterMovement()) Move->StopMovementImmediately();
		UE_LOG(LogPioneerToolkit, Display, TEXT("Multiplayer: teleported %s to %s"), *GetNameSafe(Player), *Location.ToCompactString());
	}
}
