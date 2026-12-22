// Player teleport (Players panel of the Teleport page, 2.0.0): go to another player, or bring one to you.
// Bringing always asks: the other player sees a toast "X wants to bring you to them" and answers with a key (accept /
// decline, no mouse). With "Others can bring me" off (the default) nothing is shown and the request is declined
// right away, for everybody, the host and server admins too.
//
// The server does the work (it knows where everyone is; a client may not have a far away player loaded):
// - joined client -> UPTRemoteCallObject::Server_* -> APTSubsystem::Server* on the server (host or dedicated server)
// - host -> APTSubsystem::Server* directly
// Answers and results go back per player: a joined client through its RCO (Client_*), the host's own player directly.
#include "PTSubsystem.h"
#include "PTGameAccess.h"
#include "PTRemoteCallObject.h"
#include "PTPermissions.h"
#include "PTLog.h"
#include "UI/SPTNotices.h"
#include "UI/PTStyle.h"

#include "FGCharacterMovementComponent.h"
#include "FGCharacterPlayer.h"
#include "FGDriveablePawn.h"
#include "FGPlayerController.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "PTActivity.h"

#define LOCTEXT_NAMESPACE "PioneerToolkit"

namespace
{
	constexpr float BringAskSeconds = 30.f;   // the toast stays this long, then it counts as "no answer"
	constexpr float BringServerSeconds = 40.f; // the server forgets a request after this (player left without answering)
	const FName BringToastKey(TEXT("PTBringRequest"));
	const FName ResultToastKey(TEXT("PTPlayerTp"));

	AFGPlayerController* ControllerOf(APlayerState* PS)
	{
		return PS ? Cast<AFGPlayerController>(PS->GetOwner()) : nullptr;
	}

	FString NameOf(const AController* PC)
	{
		const APlayerState* PS = PC ? PC->PlayerState.Get() : nullptr;
		return PS ? PS->GetPlayerName() : FString();
	}

	/** the player's character; Body = what stands in the world (the vehicle while driving); bBusy = in a vehicle or a hypertube */
	AFGCharacterPlayer* CharacterOf(AFGPlayerController* PC, APawn*& Body, bool& bBusy)
	{
		Body = nullptr;
		bBusy = false;
		APawn* Pawn = PC ? PC->GetPawn() : nullptr;
		AFGCharacterPlayer* Character = Cast<AFGCharacterPlayer>(Pawn);
		if (!Character)
		{
			if (AFGDriveablePawn* Vehicle = Cast<AFGDriveablePawn>(Pawn))
			{
				Character = FPTGameAccess::GetDriver(Vehicle);
				bBusy = true;
			}
		}
		if (Character && Character->IsDrivingVehicle()) bBusy = true;
		if (Character)
		{
			const UFGCharacterMovementComponent* Move = Character->GetFGMovementComponent();
			if (Move && Move->IsInHyperPipe()) bBusy = true;
		}
		Body = Pawn ? Pawn : Character;
		return Character;
	}

	bool IsUp(const AFGCharacterPlayer* Character)
	{
		return Character && Character->IsAliveAndWell() && !Character->IsRagdolled();
	}

	/** a free standing spot for Mover next to Target (behind, beside, in front; a vehicle a bit further away), facing it */
	bool FindSpotNear(UWorld* World, AFGCharacterPlayer* Mover, const APawn* Target, FVector& OutSpot, float& OutYaw)
	{
		if (!World || !Mover || !Target) return false;
		const FVector Base = Target->GetActorLocation();
		const bool bVehicle = !Target->IsA<AFGCharacterPlayer>();
		const float Distance = bVehicle ? 600.f : 150.f;
		const FRotator Flat(0.f, Target->GetActorRotation().Yaw, 0.f);
		const FVector Forward = Flat.Vector();
		const FVector Right = FRotationMatrix(Flat).GetUnitAxis(EAxis::Y);
		const FVector Offsets[] = { -Forward * Distance, Right * Distance, -Right * Distance, Forward * Distance, FVector::ZeroVector };
		for (const FVector& Offset : Offsets)
		{
			FVector Spot = Base + Offset + FVector(0.f, 0.f, bVehicle ? 150.f : 20.f);
			const float Yaw = Offset.IsNearlyZero() ? Flat.Yaw : (-Offset).Rotation().Yaw;
			// moves the spot out of walls / the ground a little; false = no free spot there
			if (World->FindTeleportSpot(Mover, Spot, FRotator(0.f, Yaw, 0.f)))
			{
				OutSpot = Spot;
				OutYaw = Yaw;
				return true;
			}
		}
		return false;
	}
}

// ---------------------------------------------------------------- local player (client or host)

void APTSubsystem::GetOtherPlayers(TArray<APlayerState*>& Out) const
{
	Out.Reset();
	const UWorld* World = GetWorld();
	const AGameStateBase* GS = World ? World->GetGameState() : nullptr;
	if (!GS) return;
	const APlayerController* PC = GetLocalPC();
	const APlayerState* Mine = PC ? PC->PlayerState.Get() : nullptr;
	for (APlayerState* PS : GS->PlayerArray)
	{
		// a joined client can have player states without a player behind them (no name): not listed
		if (PS && PS != Mine && !PS->IsInactive() && !PS->GetPlayerName().IsEmpty()) Out.Add(PS);
	}
}

void APTSubsystem::SetBlockTeleportRequests(bool bBlock)
{
	Settings.bBlockTeleportRequests = bBlock;
	Settings.Save();
	if (bBlock && BringRequest.Id != 0) AnswerBringRequest((uint8)EPTBringAnswer::Blocked); // switched on while one is shown
}

void APTSubsystem::TeleportToPlayer(APlayerState* Target)
{
	if (!Target) return;
	if (IsJoinedClient())
	{
		UPTRemoteCallObject* Rco = GetServerRco();
		if (!Rco) { PlayerTpStatus = NoServerModText(); return; }
		if (BlockedByHost(EPTPerm::TeleportToPlayer)) { PlayerTpStatus = LOCTEXT("PermDeniedTitle", "Turned off by the host"); return; }
		PlayerTpStatus = FText::GetEmpty(); // the server's answer comes as a result
		Rco->Server_TeleportToPlayer(Target);
		return;
	}
	ServerTeleportToPlayer(Cast<AFGPlayerController>(GetLocalPC()), Target);
}

void APTSubsystem::BringPlayer(APlayerState* Target)
{
	if (!Target) return;
	if (IsJoinedClient())
	{
		UPTRemoteCallObject* Rco = GetServerRco();
		if (!Rco) { PlayerTpStatus = NoServerModText(); return; }
		if (BlockedByHost(EPTPerm::BringPlayer)) { PlayerTpStatus = LOCTEXT("PermDeniedTitle", "Turned off by the host"); return; }
		PlayerTpStatus = FText::GetEmpty();
		Rco->Server_BringPlayer(Target);
		return;
	}
	ServerBringPlayer(Cast<AFGPlayerController>(GetLocalPC()), Target);
}

void APTSubsystem::ReceiveBringRequest(int32 RequestId, const FString& FromName)
{
	if (Settings.bBlockTeleportRequests)
	{
		UE_LOG(LogPioneerToolkit, Display, TEXT("Player teleport: %s wants to bring us, declined (requests are blocked)"), *FromName);
		SendBringAnswer(RequestId, (uint8)EPTBringAnswer::Blocked);
		return;
	}
	if (BringRequest.Id != 0)
	{
		SendBringAnswer(RequestId, (uint8)EPTBringAnswer::Busy); // one at a time: the shown one stays
		return;
	}
	UE_LOG(LogPioneerToolkit, Display, TEXT("Player teleport: %s wants to bring us, asking"), *FromName);
	BringRequest.Id = RequestId;
	BringRequest.FromName = FromName;
	BringRequest.ExpireAt = FPlatformTime::Seconds() + BringAskSeconds;
	BringRequest.ShownLeft = -1;
	ShowBringToast();
	PlayTones({ FVector2D(660.f, 0.08f), FVector2D(880.f, 0.08f), FVector2D(660.f, 0.08f) });
}

void APTSubsystem::ShowBringToast()
{
	if (BringRequest.Id == 0 || !Notices.IsValid()) return;
	const int32 Left = FMath::Max(0, FMath::CeilToInt(BringRequest.ExpireAt - FPlatformTime::Seconds()));
	if (Left == BringRequest.ShownLeft) return;
	BringRequest.ShownLeft = Left;
	auto KeyName = [](const FKey& Key) { return Key.IsValid() ? Key.GetDisplayName() : LOCTEXT("NoKey", "None"); };
	FPTNotice Notice;
	Notice.Key = BringToastKey;
	Notice.Title = FText::Format(LOCTEXT("PTpAskTitle", "{0} wants to bring you to them"), FText::FromString(BringRequest.FromName));
	if (Settings.AcceptTeleportKey.IsValid() || Settings.DeclineTeleportKey.IsValid())
	{
		// one line: accept in green, decline in red, seconds left
		Notice.Parts.Add({ FText::Format(LOCTEXT("PTpAccept", "Accept: {0}"), KeyName(Settings.AcceptTeleportKey)), PTStyle::Good });
		Notice.Parts.Add({ FText::Format(LOCTEXT("PTpDecline", "Decline: {0}"), KeyName(Settings.DeclineTeleportKey)), PTStyle::Danger });
		Notice.Parts.Add({ FText::Format(LOCTEXT("PTpSecondsLeft", "({0} s)"), FText::AsNumber(Left)), PTStyle::HudLabel });
	}
	else
	{
		Notice.Body = FText::Format(LOCTEXT("PTpAskNoKeys", "No accept key set (Teleport page, Players). Declined in {0} s."), FText::AsNumber(Left));
	}
	Notice.Seconds = Left + 1.f; // the same toast gets a new text every second
	Notices->Push(Notice);
}

void APTSubsystem::ShowBringWaitToast()
{
	if (BringWait.ExpireAt <= 0.0 || !Notices.IsValid()) return;
	const int32 Left = FMath::Max(0, FMath::CeilToInt(BringWait.ExpireAt - FPlatformTime::Seconds()));
	if (Left == BringWait.ShownLeft) return;
	BringWait.ShownLeft = Left;
	FPTNotice Notice;
	Notice.Key = ResultToastKey; // the answer replaces it
	Notice.Title = PlayerTpResultText((uint8)EPTPlayerTpResult::Asked, BringWait.Name);
	Notice.Parts.Add({ FText::Format(LOCTEXT("PTpSecondsLeft", "({0} s)"), FText::AsNumber(Left)), PTStyle::HudLabel });
	Notice.Seconds = Left > 0 ? Left + 1.f : 10.f; // at 0 it stays a moment for the "did not answer" that follows
	Notices->Push(Notice);
	if (Left == 0) BringWait = FPTLocalWait();
}

bool APTSubsystem::TickBringRequest(APlayerController* PC)
{
	if (BringWait.ExpireAt > 0.0) ShowBringWaitToast(); // we asked someone: the same 30 s count down here
	if (BringRequest.Id == 0) return false;
	if (FPlatformTime::Seconds() >= BringRequest.ExpireAt)
	{
		AnswerBringRequest((uint8)EPTBringAnswer::NoAnswer);
		return false;
	}
	ShowBringToast(); // countdown: pushes only when the shown second changes
	if (!PC) return false;
	if (Settings.AcceptTeleportKey.IsValid() && PC->WasInputKeyJustPressed(Settings.AcceptTeleportKey))
	{
		AnswerBringRequest((uint8)EPTBringAnswer::Accept);
		return true;
	}
	if (Settings.DeclineTeleportKey.IsValid() && PC->WasInputKeyJustPressed(Settings.DeclineTeleportKey))
	{
		AnswerBringRequest((uint8)EPTBringAnswer::Decline);
		return true;
	}
	return false;
}

void APTSubsystem::AnswerBringRequest(uint8 Answer)
{
	if (BringRequest.Id == 0) return;
	const int32 Id = BringRequest.Id;
	UE_LOG(LogPioneerToolkit, Display, TEXT("Player teleport: answer %d to %s"), (int32)Answer, *BringRequest.FromName);
	BringRequest = FPTLocalBring();
	if (Notices.IsValid()) Notices->Close(BringToastKey);
	SendBringAnswer(Id, Answer);
}

void APTSubsystem::SendBringAnswer(int32 RequestId, uint8 Answer)
{
	if (IsJoinedClient())
	{
		if (UPTRemoteCallObject* Rco = GetServerRco()) Rco->Server_BringAnswer(RequestId, Answer);
		return;
	}
	ServerBringAnswer(Cast<AFGPlayerController>(GetLocalPC()), RequestId, Answer); // the host's own player
}

FText APTSubsystem::PlayerTpResultText(uint8 Result, const FString& Name)
{
	const FText N = FText::FromString(Name);
	switch ((EPTPlayerTpResult)Result)
	{
	case EPTPlayerTpResult::WentTo: return FText::Format(LOCTEXT("PTpWentTo", "Teleported to {0}"), N);
	case EPTPlayerTpResult::Asked: return FText::Format(LOCTEXT("PTpAsked", "Asked {0}, waiting for the answer"), N);
	case EPTPlayerTpResult::Brought: return FText::Format(LOCTEXT("PTpBrought", "{0} accepted and is here now"), N);
	case EPTPlayerTpResult::Declined: return FText::Format(LOCTEXT("PTpDeclined", "{0} declined"), N);
	case EPTPlayerTpResult::Blocked: return FText::Format(LOCTEXT("PTpBlocked", "{0} does not take teleport requests"), N);
	case EPTPlayerTpResult::NoAnswer: return FText::Format(LOCTEXT("PTpNoAnswer", "{0} did not answer"), N);
	case EPTPlayerTpResult::InVehicle: return FText::Format(LOCTEXT("PTpInVehicle", "{0} is in a vehicle or a hypertube"), N);
	case EPTPlayerTpResult::NotAvailable: return FText::Format(LOCTEXT("PTpNotAvailable", "{0} can not be reached right now"), N);
	case EPTPlayerTpResult::Busy: return FText::Format(LOCTEXT("PTpBusy", "{0} has another request open"), N);
	case EPTPlayerTpResult::Denied: return LOCTEXT("PermDeniedTitle", "Turned off by the host");
	case EPTPlayerTpResult::SelfInVehicle: return LOCTEXT("PTpSelfInVehicle", "Leave the vehicle or hypertube first");
	case EPTPlayerTpResult::Failed: return FText::Format(LOCTEXT("PTpFailed", "No free spot next to {0}"), N);
	case EPTPlayerTpResult::BroughtYou: return FText::Format(LOCTEXT("PTpBroughtYou", "You were brought to {0}"), N);
	default: return FText::GetEmpty();
	}
}

void APTSubsystem::ReceivePlayerTpResult(uint8 Result, const FString& Name)
{
	PlayerTpStatus = PlayerTpResultText(Result, Name);
	UE_LOG(LogPioneerToolkit, Display, TEXT("Player teleport: result %d (%s)"), (int32)Result, *Name);
	BringWait = FPTLocalWait();
	if ((EPTPlayerTpResult)Result == EPTPlayerTpResult::Asked)
	{
		// waiting for the answer: the toast counts down the time the other player has (ShowBringWaitToast)
		BringWait.Name = Name;
		BringWait.ExpireAt = FPlatformTime::Seconds() + BringAskSeconds;
		ShowBringWaitToast();
		return;
	}
	if (!Notices.IsValid() || PlayerTpStatus.IsEmpty()) return;
	FPTNotice Notice;
	Notice.Key = ResultToastKey;
	Notice.Title = PlayerTpStatus;
	Notice.Seconds = 4.f;
	Notices->Push(Notice);
}

void APTSubsystem::ReceivePlayerTpMoved(const FVector& Location, float Yaw, const FVector& From, float FromYaw)
{
	// the server moved our player: follow right away (else the client walks on from the old spot until corrected),
	// and remember where we came from for "Back"
	AFGCharacterPlayer* Player = GetPlayer();
	if (Player)
	{
		Player->TeleportTo(Location, FRotator(0.f, Yaw, 0.f), false, true);
		if (UCharacterMovementComponent* Move = Player->GetCharacterMovement()) Move->StopMovementImmediately();
	}
	if (APlayerController* PC = GetLocalPC())
	{
		FRotator Control = PC->GetControlRotation();
		Control.Yaw = Yaw;
		PC->SetControlRotation(Control);
	}
	TeleportBackLocation = From;
	TeleportBackYaw = FromYaw;
	bHasTeleportBack = true;
}

// ---------------------------------------------------------------- server (host or dedicated server)

void APTSubsystem::TellPlayerTp(AFGPlayerController* PC, uint8 Result, const FString& Name)
{
	if (!PC) return;
	if (PC->IsLocalController()) { ReceivePlayerTpResult(Result, Name); return; }
	if (UPTRemoteCallObject* Rco = PC->GetRemoteCallObjectOfClass<UPTRemoteCallObject>()) Rco->Client_PlayerTpResult(Result, Name);
}

bool APTSubsystem::ServerMovePlayer(AFGPlayerController* PC, AFGCharacterPlayer* Character, const FVector& Spot, float Yaw)
{
	if (!PC || !Character) return false;
	const FVector Before = Character->GetActorLocation();
	const float BeforeYaw = PC->GetControlRotation().Yaw;
	if (!Character->TeleportTo(Spot, FRotator(0.f, Yaw, 0.f), false, true)) return false;
	if (UCharacterMovementComponent* Move = Character->GetCharacterMovement()) Move->StopMovementImmediately();
	if (PC->IsLocalController()) ReceivePlayerTpMoved(Spot, Yaw, Before, BeforeYaw);
	else if (UPTRemoteCallObject* Rco = PC->GetRemoteCallObjectOfClass<UPTRemoteCallObject>()) Rco->Client_PlayerTpMoved(Spot, Yaw, Before, BeforeYaw);
	UE_LOG(LogPioneerToolkit, Display, TEXT("Player teleport: moved %s to %s"), *NameOf(PC), *Spot.ToCompactString());
	return true;
}

void APTSubsystem::ServerTeleportToPlayer(AFGPlayerController* From, APlayerState* Target)
{
	if (!From || IsJoinedClient()) return;
	const FString Name = Target ? Target->GetPlayerName() : FString();
	AFGPlayerController* TargetPC = ControllerOf(Target);
	APawn* MyBody = nullptr;
	APawn* TheirBody = nullptr;
	bool bMeBusy = false, bThemBusy = false;
	AFGCharacterPlayer* Me = CharacterOf(From, MyBody, bMeBusy);
	AFGCharacterPlayer* Them = CharacterOf(TargetPC, TheirBody, bThemBusy);
	if (!TargetPC || TargetPC == From || !IsUp(Them) || !TheirBody) { TellPlayerTp(From, (uint8)EPTPlayerTpResult::NotAvailable, Name); return; }
	if (!IsUp(Me)) return;
	if (bMeBusy) { TellPlayerTp(From, (uint8)EPTPlayerTpResult::SelfInVehicle, Name); return; }
	FVector Spot;
	float Yaw = 0.f;
	if (!FindSpotNear(GetWorld(), Me, TheirBody, Spot, Yaw) || !ServerMovePlayer(From, Me, Spot, Yaw))
	{
		TellPlayerTp(From, (uint8)EPTPlayerTpResult::Failed, Name);
		return;
	}
	TellPlayerTp(From, (uint8)EPTPlayerTpResult::WentTo, Name);
	// activity log: only when it worked, and only joined players (the host's own actions are not recorded)
	if (!From->IsLocalController()) PTActivity::Add(EPTActivity::Toolkit, PTActivity::NameOf(From), EPTActivityTool::TeleportToPlayer, 0, Name);
}

void APTSubsystem::ServerBringPlayer(AFGPlayerController* From, APlayerState* Target)
{
	if (!From || IsJoinedClient()) return;
	const FString Name = Target ? Target->GetPlayerName() : FString();
	AFGPlayerController* TargetPC = ControllerOf(Target);
	APawn* TheirBody = nullptr;
	bool bThemBusy = false;
	AFGCharacterPlayer* Them = CharacterOf(TargetPC, TheirBody, bThemBusy);
	if (!TargetPC || TargetPC == From || !IsUp(Them)) { TellPlayerTp(From, (uint8)EPTPlayerTpResult::NotAvailable, Name); return; }
	if (bThemBusy) { TellPlayerTp(From, (uint8)EPTPlayerTpResult::InVehicle, Name); return; }
	UPTRemoteCallObject* TargetRco = TargetPC->IsLocalController() ? nullptr : TargetPC->GetRemoteCallObjectOfClass<UPTRemoteCallObject>();
	if (!TargetPC->IsLocalController() && !TargetRco) { TellPlayerTp(From, (uint8)EPTPlayerTpResult::NotAvailable, Name); return; }
	for (const FPTServerBring& Open : ServerBrings)
	{
		if (Open.To.Get() == TargetPC) { TellPlayerTp(From, (uint8)EPTPlayerTpResult::Busy, Name); return; }
	}

	FPTServerBring& Request = ServerBrings.AddDefaulted_GetRef();
	Request.Id = NextBringId++;
	Request.From = From;
	Request.To = TargetPC;
	const int32 Id = Request.Id;
	// the player may leave without answering: the request is dropped after a while, the asker is told
	TWeakObjectPtr<APTSubsystem> WeakSelf = this;
	GetWorldTimerManager().SetTimer(Request.Timer, [WeakSelf, Id]()
	{
		APTSubsystem* Self = WeakSelf.Get();
		if (!Self) return;
		const int32 Index = Self->ServerBrings.IndexOfByPredicate([Id](const FPTServerBring& R) { return R.Id == Id; });
		if (Index == INDEX_NONE) return;
		const FPTServerBring Gone = Self->ServerBrings[Index];
		Self->ServerBrings.RemoveAt(Index);
		Self->TellPlayerTp(Gone.From.Get(), (uint8)EPTPlayerTpResult::NoAnswer, NameOf(Gone.To.Get()));
	}, BringServerSeconds, false);

	UE_LOG(LogPioneerToolkit, Display, TEXT("Player teleport: %s asks to bring %s (request %d)"), *NameOf(From), *Name, Id);
	TellPlayerTp(From, (uint8)EPTPlayerTpResult::Asked, Name);
	const FString FromName = NameOf(From);
	if (TargetRco) TargetRco->Client_BringRequest(Id, FromName);
	else ReceiveBringRequest(Id, FromName); // the host is asked
}

void APTSubsystem::ServerBringAnswer(AFGPlayerController* Answerer, int32 RequestId, uint8 Answer)
{
	if (!Answerer || IsJoinedClient()) return;
	const int32 Index = ServerBrings.IndexOfByPredicate([RequestId](const FPTServerBring& R) { return R.Id == RequestId; });
	if (Index == INDEX_NONE || ServerBrings[Index].To.Get() != Answerer) return; // not theirs, or already over
	FPTServerBring Request = ServerBrings[Index];
	ServerBrings.RemoveAt(Index);
	GetWorldTimerManager().ClearTimer(Request.Timer);
	AFGPlayerController* From = Request.From.Get();
	if (!From) return; // the asker left
	const FString Name = NameOf(Answerer);
	const FString FromName = NameOf(From);

	switch ((EPTBringAnswer)Answer)
	{
	case EPTBringAnswer::Accept: break;
	case EPTBringAnswer::Blocked: TellPlayerTp(From, (uint8)EPTPlayerTpResult::Blocked, Name); return;
	case EPTBringAnswer::NoAnswer: TellPlayerTp(From, (uint8)EPTPlayerTpResult::NoAnswer, Name); return;
	case EPTBringAnswer::Busy: TellPlayerTp(From, (uint8)EPTPlayerTpResult::Busy, Name); return;
	default: TellPlayerTp(From, (uint8)EPTPlayerTpResult::Declined, Name); return;
	}

	// accepted: both are checked again, they may have moved on since the request
	APawn* MyBody = nullptr;
	APawn* TheirBody = nullptr;
	bool bMeBusy = false, bThemBusy = false;
	AFGCharacterPlayer* Asker = CharacterOf(From, MyBody, bMeBusy);
	AFGCharacterPlayer* Mover = CharacterOf(Answerer, TheirBody, bThemBusy);
	if (!IsUp(Mover)) { TellPlayerTp(From, (uint8)EPTPlayerTpResult::NotAvailable, Name); return; }
	if (bThemBusy)
	{
		TellPlayerTp(From, (uint8)EPTPlayerTpResult::InVehicle, Name);
		TellPlayerTp(Answerer, (uint8)EPTPlayerTpResult::SelfInVehicle, FromName);
		return;
	}
	if (!IsUp(Asker) || !MyBody)
	{
		TellPlayerTp(Answerer, (uint8)EPTPlayerTpResult::NotAvailable, FromName);
		TellPlayerTp(From, (uint8)EPTPlayerTpResult::Failed, Name);
		return;
	}
	FVector Spot;
	float Yaw = 0.f;
	if (!FindSpotNear(GetWorld(), Mover, MyBody, Spot, Yaw) || !ServerMovePlayer(Answerer, Mover, Spot, Yaw))
	{
		TellPlayerTp(From, (uint8)EPTPlayerTpResult::Failed, Name);
		TellPlayerTp(Answerer, (uint8)EPTPlayerTpResult::Failed, FromName);
		return;
	}
	TellPlayerTp(From, (uint8)EPTPlayerTpResult::Brought, Name);
	if (!From->IsLocalController()) PTActivity::Add(EPTActivity::Toolkit, PTActivity::NameOf(From), EPTActivityTool::BringPlayer, 0, Name);
	TellPlayerTp(Answerer, (uint8)EPTPlayerTpResult::BroughtYou, FromName);
}

// ---------------------------------------------------------------- remote calls of joined clients

void UPTRemoteCallObject::Server_TeleportToPlayer_Implementation(APlayerState* Target)
{
	AFGPlayerController* PC = GetOwnerPlayerController();
	APTSubsystem* Host = APTSubsystem::Get(this);
	if (!PC || !Host || !CanUse()) return;
	if (!Allowed(EPTPerm::TeleportToPlayer)) { Host->TellPlayerTp(PC, (uint8)EPTPlayerTpResult::Denied, FString()); return; }
	Host->ServerTeleportToPlayer(PC, Target);
}

void UPTRemoteCallObject::Server_BringPlayer_Implementation(APlayerState* Target)
{
	AFGPlayerController* PC = GetOwnerPlayerController();
	APTSubsystem* Host = APTSubsystem::Get(this);
	if (!PC || !Host || !CanUse()) return;
	if (!Allowed(EPTPerm::BringPlayer)) { Host->TellPlayerTp(PC, (uint8)EPTPlayerTpResult::Denied, FString()); return; }
	Host->ServerBringPlayer(PC, Target);
}

void UPTRemoteCallObject::Server_BringAnswer_Implementation(int32 RequestId, uint8 Answer)
{
	// answering is always allowed (also "declined" when the admin panel took the option away)
	AFGPlayerController* PC = GetOwnerPlayerController();
	if (APTSubsystem* Host = APTSubsystem::Get(this)) Host->ServerBringAnswer(PC, RequestId, Answer);
}

void UPTRemoteCallObject::Client_BringRequest_Implementation(int32 RequestId, const FString& FromName)
{
	if (APTSubsystem* S = APTSubsystem::Get(this)) S->ReceiveBringRequest(RequestId, FromName);
	else Server_BringAnswer(RequestId, (uint8)EPTBringAnswer::NoAnswer); // toolkit not running yet (loading)
}

void UPTRemoteCallObject::Client_PlayerTpResult_Implementation(uint8 Result, const FString& Name)
{
	if (APTSubsystem* S = APTSubsystem::Get(this)) S->ReceivePlayerTpResult(Result, Name);
}

void UPTRemoteCallObject::Client_PlayerTpMoved_Implementation(FVector Location, float Yaw, FVector From, float FromYaw)
{
	if (APTSubsystem* S = APTSubsystem::Get(this)) S->ReceivePlayerTpMoved(Location, Yaw, From, FromYaw);
}

#undef LOCTEXT_NAMESPACE
