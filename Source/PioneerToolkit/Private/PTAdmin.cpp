// Multiplayer admin panel (1.1.9): what joined clients may use. The host decides (on a dedicated server: the game's
// server admins). Saved in the host's / server's PioneerToolkit.json, sent to the clients in APTServerState,
// checked by the server for every client request (UPTRemoteCallObject::CanUse) and shown in purple on the clients.

#include "PTSubsystem.h"
#include "PTPermissions.h"
#include "PTRemoteCallObject.h"
#include "PTServerState.h"
#include "PTLog.h"
#include "FGPlayerState.h"
#include "FGGameState.h"
#include "PTGameAccess.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "UI/SPTNotices.h"
#include "UI/SPTAdminPanel.h"

#define LOCTEXT_NAMESPACE "PioneerToolkit"

uint64 APTSubsystem::GetClientDenied() const
{
	if (IsJoinedClient())
	{
		const APTServerState* State = GetServerState();
		return State ? State->ClientDenied : 0;
	}
	return Settings.ClientDenied;
}

void APTSubsystem::SetClientDenied(uint64 Denied)
{
	if (IsJoinedClient())
	{
		// dedicated server admin: the server saves it (it checks that we are an admin)
		if (UPTRemoteCallObject* Rco = GetServerRco()) Rco->Server_SetClientDenied(Denied);
		return;
	}
	if (Settings.ClientDenied == Denied) return;
	Settings.ClientDenied = Denied;
	Settings.Save();
	PushServerState(); // sends it and switches off what clients may no longer use
	UE_LOG(LogPioneerToolkit, Display, TEXT("Admin panel: clients may not use 0x%llx"), Denied);
}

void APTSubsystem::SetClientAllowed(EPTPerm Perm, bool bAllowed)
{
	if (IsJoinedClient())
	{
		// dedicated server admin: only this one option goes to the server, which changes its own current list
		if (UPTRemoteCallObject* Rco = GetServerRco()) Rco->Server_SetClientAllowed((uint8)Perm, bAllowed);
		return;
	}
	const uint64 Bit = PTPerm::Bit(Perm);
	const uint64 Denied = GetClientDenied();
	SetClientDenied(bAllowed ? (Denied & ~Bit) : (Denied | Bit));
}

bool APTSubsystem::IsLocalServerAdmin() const
{
	if (!IsJoinedClient()) return false;
	const APTServerState* State = GetServerState();
	if (!State || !State->bDedicatedServer) return false; // on a listen server only the host is the admin
	const APlayerController* PC = GetLocalPC();
	const AFGPlayerState* PS = PC ? PC->GetPlayerState<AFGPlayerState>() : nullptr;
	return PS && PS->IsServerAdmin();
}

bool APTSubsystem::CanEditPermissions() const
{
	const UWorld* World = GetWorld();
	if (!World) return false;
	if (World->GetNetMode() == NM_ListenServer) return true;
	return IsLocalServerAdmin() && GetServerRco() != nullptr;
}

bool APTSubsystem::IsPermDenied(EPTPerm Perm) const
{
	if (!IsJoinedClient() || IsLocalServerAdmin()) return false;
	return (GetClientDenied() & PTPerm::Bit(Perm)) != 0;
}

bool APTSubsystem::BlockedByHost(EPTPerm Perm)
{
	if (!IsPermDenied(Perm)) return false;
	// a short note, not more than one per second (hotkeys held down, sliders)
	const double Now = FPlatformTime::Seconds();
	if (Notices.IsValid() && Now - LastDeniedNoteTime > 1.0)
	{
		LastDeniedNoteTime = Now;
		FPTNotice Notice;
		Notice.Key = TEXT("PTDenied");
		const PTPerm::FInfo* Info = PTPerm::Find(Perm);
		Notice.Title = LOCTEXT("PermDeniedTitle", "Turned off by the host");
		Notice.Body = Info ? Info->Label : FText::GetEmpty();
		Notice.Seconds = 3.f;
		Notices->Push(Notice);
	}
	UE_LOG(LogPioneerToolkit, Display, TEXT("Admin panel: option %d is turned off by the host"), (int32)Perm);
	return true;
}

void APTSubsystem::OpenAdminPanel()
{
	if (!AdminPanel.IsValid() || !CanEditPermissions()) return;
	AdminPanel->Open();
	// the menu is hidden while the panel is open (still "open": cursor, keys); closing the panel closes both
	if (MenuContainer.IsValid()) MenuContainer->SetVisibility(EVisibility::Collapsed);
	if (bMenuOpen) ApplyMenuInputMode(GetLocalPC()); // the panel takes the keyboard (Esc, its key)
}

void APTSubsystem::CloseAdminPanel()
{
	const bool bWasOpen = AdminPanel.IsValid() && AdminPanel->IsOpen();
	if (AdminPanel.IsValid()) AdminPanel->Close();
	if (MenuContainer.IsValid()) MenuContainer->SetVisibility(EVisibility::Visible);
	if (bWasOpen) CloseMenu();
}

void APTSubsystem::SwitchOffDeniedOwnCheats(uint64 Denied)
{
	auto Has = [Denied](EPTPerm P) { return (Denied & PTPerm::Bit(P)) != 0; };
	if (Has(EPTPerm::Fly) && IsFlyEnabled()) SetFly(false);
	if (Has(EPTPerm::NoClip) && IsNoClip()) SetNoClip(false);
	if (Has(EPTPerm::NoFallDamage) && Settings.bNoFallDamage) SetNoFallDamage(false);
	if (Has(EPTPerm::NoRadiation) && Settings.bNoRadiation) SetNoRadiation(false);
	if (Has(EPTPerm::HoverpackRange) && Settings.bHoverpackRange) SetHoverpackRange(false);
	if (Has(EPTPerm::OneHitKill) && Settings.bOneHitKill) SetOneHitKill(false);
	if (Has(EPTPerm::NoAmmo) && Settings.bNoAmmo) SetNoAmmo(false);
	UE_LOG(LogPioneerToolkit, Display, TEXT("Admin panel: the host set 0x%llx to only me, own options switched off"), Denied);
}

bool APTSubsystem::IsNoCostOnlyMe() const
{
	return Settings.bNoCost && (Settings.ClientDenied & PTPerm::Bit(EPTPerm::NoCost)) != 0;
}

void APTSubsystem::ApplyNoCostScope()
{
	if (IsJoinedClient()) return;
	UWorld* World = GetWorld();
	AFGGameState* GS = World ? World->GetGameState<AFGGameState>() : nullptr;
	if (!GS) return;
	const bool bOnlyMe = IsNoCostOnlyMe();
	for (APlayerState* Base : GS->PlayerArray)
	{
		AFGPlayerState* PS = Cast<AFGPlayerState>(Base);
		if (!PS) continue;
		const APlayerController* PC = Cast<APlayerController>(PS->GetOwner());
		const bool bMe = (PC && PC->IsLocalController()) || (bDedicatedServer && PS->IsServerAdmin());
		const bool bWant = bOnlyMe && bMe;
		const bool bFlagged = NoCostFlagged.Contains(PS);
		if (bWant == bFlagged) continue;
		FPTGameAccess::SetNoBuildCost(PS, bWant);
		if (bWant) NoCostFlagged.Add(PS); else NoCostFlagged.Remove(PS);
		UE_LOG(LogPioneerToolkit, Display, TEXT("No cost only me: %s for %s"), bWant ? TEXT("on") : TEXT("off"), *PS->GetPlayerName());
	}
	if (bOnlyMe && GS->GetCheatNoCost()) GS->SetCheatNoCost(false); // players pay
	if (!bOnlyMe && bNoCostWasOnlyMe && Settings.bNoCost && !GS->GetCheatNoCost()) GS->SetCheatNoCost(true); // back to everyone
	bNoCostWasOnlyMe = bOnlyMe;
}

// per-player cheats: on a joined client the host may forbid them (the server ignores them then anyway)
void APTSubsystem::SetNoFallDamage(bool bEnable)
{
	if (bEnable && BlockedByHost(EPTPerm::NoFallDamage)) return;
	Settings.bNoFallDamage = bEnable;
	Settings.Save();
}

void APTSubsystem::SetNoRadiation(bool bEnable)
{
	if (bEnable && BlockedByHost(EPTPerm::NoRadiation)) return;
	Settings.bNoRadiation = bEnable;
	Settings.Save();
}

void APTSubsystem::SetNoAmmo(bool bEnable)
{
	if (bEnable && BlockedByHost(EPTPerm::NoAmmo)) return;
	Settings.bNoAmmo = bEnable;
	Settings.Save();
}

void APTSubsystem::SetOneHitKill(bool bEnable)
{
	if (bEnable && BlockedByHost(EPTPerm::OneHitKill)) return;
	Settings.bOneHitKill = bEnable;
	Settings.Save();
}

bool APTSubsystem::IsAdminPanelOpen() const
{
	return AdminPanel.IsValid() && AdminPanel->IsOpen();
}

#undef LOCTEXT_NAMESPACE
