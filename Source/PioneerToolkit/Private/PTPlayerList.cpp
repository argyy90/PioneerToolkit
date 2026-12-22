// Player list (2.0.1), see PTPlayerList.h. Window: UI/SPTPlayerList.
#include "PTPlayerList.h"
#include "PTGameAccess.h"
#include "PTSubsystem.h"
#include "PTRemoteCallObject.h"
#include "PTLog.h"
#include "UI/SPTPlayerList.h"

#include "FGCharacterMovementComponent.h"
#include "FGCharacterPlayer.h"
#include "FGDriveablePawn.h"
#include "FGHealthComponent.h"
#include "FGPlayerController.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"
#include "Engine/World.h"

namespace
{
	/** server: when each player logged in (FPlatformTime seconds) */
	TMap<TWeakObjectPtr<APlayerState>, double> GLoginTimes;
	TArray<FPTPlayerListEntry> GLatest;
	int32 GRevision = 0;
	bool GLoginHookInstalled = false;

	void OnPostLogin(AGameModeBase* GameMode, APlayerController* NewPlayer)
	{
		APlayerState* PS = NewPlayer ? NewPlayer->PlayerState.Get() : nullptr;
		if (!PS) return;
		// players who left are dropped here (a handful of entries)
		for (auto It = GLoginTimes.CreateIterator(); It; ++It)
		{
			if (!It.Key().IsValid()) It.RemoveCurrent();
		}
		GLoginTimes.Add(TWeakObjectPtr<APlayerState>(PS), FPlatformTime::Seconds());
	}
}

void PTPlayerList::InstallLoginHook()
{
	if (GLoginHookInstalled) return;
	GLoginHookInstalled = true;
	FGameModeEvents::GameModePostLoginEvent.AddStatic(&OnPostLogin);
}

void PTPlayerList::Build(UWorld* World, TArray<FPTPlayerListEntry>& Out)
{
	Out.Reset();
	const AGameStateBase* GS = World ? World->GetGameState() : nullptr;
	if (!GS) return;
	const double Now = FPlatformTime::Seconds();
	const bool bListen = World->GetNetMode() == NM_ListenServer;
	for (APlayerState* PS : GS->PlayerArray)
	{
		if (!PS || PS->IsInactive() || PS->IsOnlyASpectator()) continue;
		if (Out.Num() >= 64) break; // the message stays small
		FPTPlayerListEntry& Entry = Out.AddDefaulted_GetRef();
		Entry.Player = PS;
		AFGPlayerController* PC = Cast<AFGPlayerController>(PS->GetOwner());
		Entry.bHost = bListen && PC && PC->IsLocalController();
		if (const double* Login = GLoginTimes.Find(TWeakObjectPtr<APlayerState>(PS)))
		{
			Entry.OnlineSeconds = FMath::Max(0, FMath::FloorToInt32(Now - *Login));
		}

		// the character; while driving the controller owns the vehicle
		APawn* Pawn = nullptr;
		if (PC) Pawn = PC->GetPawn();
		else Pawn = PS->GetPawn();
		AFGCharacterPlayer* Character = Cast<AFGCharacterPlayer>(Pawn);
		bool bVehicle = false;
		if (!Character)
		{
			if (AFGDriveablePawn* Vehicle = Cast<AFGDriveablePawn>(Pawn))
			{
				Character = FPTGameAccess::GetDriver(Vehicle);
				bVehicle = true;
			}
		}
		if (Pawn)
		{
			Entry.Location = Pawn->GetActorLocation();
			Entry.bHasLocation = true;
		}
		if (!Character)
		{
			Entry.State = (uint8)EPTPlayerListState::Away;
			continue;
		}
		if (!Pawn)
		{
			Entry.Location = Character->GetActorLocation();
			Entry.bHasLocation = true;
		}
		if (Character->IsDrivingVehicle()) bVehicle = true;
		const UFGHealthComponent* Health = Character->GetHealthComponent();
		if (Health && Health->GetMaxHealth() > 0.f)
		{
			Entry.HealthPct = (uint8)FMath::Clamp(FMath::RoundToInt32(Health->GetCurrentHealth() / Health->GetMaxHealth() * 100.f), 0, 100);
		}
		const UFGCharacterMovementComponent* Move = Character->GetFGMovementComponent();
		if ((Health && Health->IsDead()) || !Character->IsAliveAndWell()) Entry.State = (uint8)EPTPlayerListState::Dead;
		else if (bVehicle) Entry.State = (uint8)EPTPlayerListState::Vehicle;
		else if (Move && Move->IsInHyperPipe()) Entry.State = (uint8)EPTPlayerListState::Hypertube;
		else if (Move && Move->MovementMode == MOVE_Flying) Entry.State = (uint8)EPTPlayerListState::Flying;
		else Entry.State = (uint8)EPTPlayerListState::Ok;
		if (Entry.State == (uint8)EPTPlayerListState::Dead) Entry.HealthPct = 0;
	}
}

void PTPlayerList::Store(const TArray<FPTPlayerListEntry>& Entries)
{
	GLatest = Entries;
	++GRevision;
}

const TArray<FPTPlayerListEntry>& PTPlayerList::GetLatest()
{
	return GLatest;
}

int32 PTPlayerList::GetRevision()
{
	return GRevision;
}

void PTPlayerList::Clear()
{
	GLatest.Reset();
	++GRevision;
}

// ---------------------------------------------------------------- APTSubsystem part: window, request

void APTSubsystem::OpenPlayerList()
{
	if (!PlayerList.IsValid() || PlayerList->IsOpen() || !bMenuOpen) return;
	PTPlayerList::Clear(); // no numbers of an earlier game
	PlayerList->Open();
}

void APTSubsystem::ClosePlayerList()
{
	if (PlayerList.IsValid()) PlayerList->Close();
	PTPlayerList::Clear();
}

bool APTSubsystem::IsPlayerListOpen() const
{
	return PlayerList.IsValid() && PlayerList->IsOpen();
}

bool APTSubsystem::RequestPlayerList()
{
	if (IsJoinedClient())
	{
		UPTRemoteCallObject* Rco = GetServerRco();
		if (!Rco) return false; // the server does not have the toolkit: only what the client sees itself
		Rco->Server_RequestPlayerList();
		return true;
	}
	TArray<FPTPlayerListEntry> Entries;
	PTPlayerList::Build(GetWorld(), Entries);
	PTPlayerList::Store(Entries);
	return true;
}

// ---------------------------------------------------------------- UPTRemoteCallObject part: a joined client asks

void UPTRemoteCallObject::Server_RequestPlayerList_Implementation()
{
	if (!CanUse()) return;
	const double Now = FPlatformTime::Seconds();
	if (Now - LastPlayerListSentTime < 0.5) return; // the window asks every 2 s; more is ignored
	LastPlayerListSentTime = Now;
	TArray<FPTPlayerListEntry> Entries;
	PTPlayerList::Build(GetWorld(), Entries);
	Client_PlayerList(Entries);
}

void UPTRemoteCallObject::Client_PlayerList_Implementation(const TArray<FPTPlayerListEntry>& Entries)
{
	PTPlayerList::Store(Entries);
}
