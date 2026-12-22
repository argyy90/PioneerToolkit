// Movement & Player: fly (presets, speeds), no clip, god mode, heal and the per-player cheats.
// Part of APTSubsystem (PTSubsystem.h); the actor itself, tick, menu, HUD and settings are in PTSubsystem.cpp.

#include "PTSubsystem.h"
#include "PTCompat.h"
#include "Engine/World.h"
#include "GameFramework/PlayerState.h"
#include "FGCharacterMovementComponent.h"
#include "FGCharacterPlayer.h"
#include "FGHealthComponent.h"
#include "FGPlayerState.h"
#include "PTGameAccess.h"
#include "PTLog.h"
#include "GameFramework/PlayerController.h"
#include "PTRemoteCallObject.h"
#include "PTPermissions.h"
#include "PTPerf.h"

bool APTSubsystem::IsFlying() const
{
	const AFGCharacterPlayer* Player = GetPlayer();
	const UCharacterMovementComponent* Move = Player ? Player->GetCharacterMovement() : nullptr;
	// the cheat flag alone is not enough: leaving a vehicle puts the player back to walking, but the flag stays set
	// (then double space and no clip thought we were still flying)
	if (!Move || Move->MovementMode != MOVE_Flying) return false;
	// joined client: the server's answer (ClientCheatFly) may leave the flag unset, fly switched on is enough there
	return Move->bCheatFlying || (IsJoinedClient() && Settings.bFlyEnabled);
}

void APTSubsystem::TickFlyResume(float RealDelta)
{
	// joined client: the server spawns the character where it was, but not flying (on a dedicated server our fly is
	// not part of the save): with fly on and the character in the air, start flying again once per character
	if (!IsJoinedClient() || !Settings.bFlyEnabled || IsPermDenied(EPTPerm::Fly) || PTCompat::IsOff(EPTCompat::Fly)) return;
	AFGCharacterPlayer* Player = GetPlayer();
	if (!Player || FlyResumeChecked.Get() == Player) return;
	UFGCharacterMovementComponent* Move = Player->GetFGMovementComponent();
	if (!Move || !GetServerRco()) return;
	FlyResumeWait += RealDelta;
	if (Move->MovementMode == MOVE_Falling || (Move->MovementMode == MOVE_Flying && !Move->bCheatFlying))
	{
		FlyResumeChecked = Player;
		FlyResumeWait = 0.f;
		UE_LOG(LogPioneerToolkit, Display, TEXT("Multiplayer: spawned in the air with fly on, flying again"));
		StartFlying();
	}
	else if (FlyResumeWait > 3.f)
	{
		FlyResumeChecked = Player; // stood on the ground after spawning: nothing to do
		FlyResumeWait = 0.f;
	}
}

void APTSubsystem::StartFlying()
{
	AFGCharacterPlayer* Player = GetPlayer();
	if (!Player) return;
	if (IsJoinedClient())
	{
		if (BlockedByHost(EPTPerm::Fly)) return;
		// the game's Server_CheatFly is refused by the server: our RCO does it (only if the server has the toolkit)
		UPTRemoteCallObject* Rco = GetServerRco();
		const FPTFlyPreset* Preset = GetActiveFlyPreset();
		if (!Rco || !Preset) return;
		const float Speed = FMath::Max(1.f, Preset->Speed) * 100.f;
		const float Sprint = Speed * FMath::Max(1.f, Preset->SprintMultiplier);
		Rco->Server_SetFly(true, Speed, Sprint);
		// fly right away here too (like the engine's fly cheat does on the client); the game's ClientCheatFly
		// does not set bCheatFlying on the client, so IsFlying() stayed false and no clip never switched on
		if (UFGCharacterMovementComponent* Move = Player->GetFGMovementComponent())
		{
			Move->bCheatFlying = true;
			Move->SetMovementMode(MOVE_Flying);
			UPTRemoteCallObject::ApplyFlySpeeds(Move, Speed, Sprint);
		}
		SentFlySpeed = Speed;
		SentFlySprint = Sprint;
		SentCollision = -1; // collision is reset by the server when flying ends
		return; // the server answers with ClientCheatFly, the client then flies
	}
	Player->Server_CheatFly();
	ApplyFlySpeed();
}

void APTSubsystem::SetFly(bool bEnable)
{
	if (bEnable && (BlockedByHost(EPTPerm::Fly) || PTCompat::IsOff(EPTCompat::Fly))) return; // game update protection
	Settings.bFlyEnabled = bEnable;
	Settings.Save();

	AFGCharacterPlayer* Player = GetPlayer();
	if (!Player) return;
	if (bEnable)
	{
		StartFlying();
	}
	else if (IsFlying())
	{
		if (IsJoinedClient())
		{
			if (UPTRemoteCallObject* Rco = GetServerRco()) Rco->Server_SetFly(false, 0.f, 0.f);
			SentCollision = -1;
		}
		else
		{
			Player->Server_CheatWalk();
		}
	}
}

void APTSubsystem::SetNoClip(bool bEnable)
{
	if (bEnable && BlockedByHost(EPTPerm::NoClip)) return;
	Settings.bNoClip = bEnable;
	Settings.Save();
	UpdateNoClip();
}

void APTSubsystem::UpdateNoClip()
{
	PTPerf::FScope PerfScope(PTPerf::NoClip);
	AFGCharacterPlayer* Player = GetPlayer();
	if (!Player) return;
	// no collision only while flying, otherwise we would fall through the ground
	const bool bWantCollision = !(Settings.bNoClip && IsFlying() && !IsPermDenied(EPTPerm::NoClip));
	if (IsJoinedClient())
	{
		// the server checks collision too: tell it once per change (both sides must agree)
		UPTRemoteCallObject* Rco = GetServerRco();
		if (!Rco) return;
		if (SentCollision != (bWantCollision ? 1 : 0))
		{
			SentCollision = bWantCollision ? 1 : 0;
			Rco->Server_SetCollision(bWantCollision);
			UE_LOG(LogPioneerToolkit, Display, TEXT("Multiplayer: asked the server for no clip %s (flying %d)"), bWantCollision ? TEXT("off") : TEXT("on"), IsFlying() ? 1 : 0);
		}
	}
	if (Player->GetActorEnableCollision() != bWantCollision)
	{
		Player->SetActorEnableCollision(bWantCollision);
	}
}

const FPTFlyPreset* APTSubsystem::GetActiveFlyPreset() const
{
	return Settings.FlyPresets.IsValidIndex(Settings.ActiveFlyPreset) ? &Settings.FlyPresets[Settings.ActiveFlyPreset] : nullptr;
}

void APTSubsystem::SetFlyPresetSpeed(int32 Index, float Speed)
{
	if (!Settings.FlyPresets.IsValidIndex(Index)) return;
	Settings.FlyPresets[Index].Speed = FMath::Clamp(Speed, FPTFlyPreset::MinSpeed, FPTFlyPreset::MaxSpeed);
	Settings.Save();
	if (Index == Settings.ActiveFlyPreset) ApplyFlySpeed();
}

void APTSubsystem::ResetFlyPresetSpeeds()
{
	FPTSettings Defaults;
	Defaults.SetDefaults();
	for (int32 i = 0; i < Settings.FlyPresets.Num(); ++i)
	{
		// same preset by its key ("s", "m", ...); presets added in the config file keep their speed
		for (const FPTFlyPreset& D : Defaults.FlyPresets)
		{
			if (D.Key == Settings.FlyPresets[i].Key) Settings.FlyPresets[i].Speed = D.Speed;
		}
	}
	Settings.Save();
	ApplyFlySpeed();
}

void APTSubsystem::SetFlyPresetIndex(int32 Index)
{
	if (!Settings.FlyPresets.IsValidIndex(Index)) return;
	Settings.ActiveFlyPreset = Index;
	Settings.Save();
	ApplyFlySpeed();
}

void APTSubsystem::ApplyFlySpeed()
{
	AFGCharacterPlayer* Player = GetPlayer();
	const FPTFlyPreset* Preset = GetActiveFlyPreset();
	if (!Player || !Preset) return;
	UFGCharacterMovementComponent* Move = Player->GetFGMovementComponent();
	if (!Move) return;

	const float Speed = FMath::Max(1.f, Preset->Speed) * 100.f; // m/s -> cm/s
	const float Sprint = Speed * FMath::Max(1.f, Preset->SprintMultiplier);
	if (IsJoinedClient())
	{
		// the server moves the player too: it needs the same speeds, or it pulls the player back
		UPTRemoteCallObject* Rco = GetServerRco();
		if (!Rco) return;
		if (Speed != SentFlySpeed || Sprint != SentFlySprint)
		{
			SentFlySpeed = Speed;
			SentFlySprint = Sprint;
			Rco->Server_SetFlySpeed(Speed, Sprint);
		}
	}
	UPTRemoteCallObject::ApplyFlySpeeds(Move, Speed, Sprint);
}

bool APTSubsystem::IsGod() const
{
	APlayerController* PC = GetLocalPC();
	return PC ? FPTGameAccess::GetGodMode(PC->GetPlayerState<AFGPlayerState>()) : false;
}

void APTSubsystem::SetGod(bool bEnable)
{
	if (bEnable && BlockedByHost(EPTPerm::Invincible)) return;
	APlayerController* PC = GetLocalPC();
	Settings.bGod = bEnable;
	PTHeld::Set(Settings, &FPTSettings::bGod, false); // the player's own choice from now on
	Settings.Save();
	if (IsJoinedClient())
	{
		if (UPTRemoteCallObject* Rco = GetServerRco()) Rco->Server_SetGod(bEnable);
		return;
	}
	if (AFGPlayerState* PS = PC ? PC->GetPlayerState<AFGPlayerState>() : nullptr)
	{
		PS->SetGodMode(bEnable);
	}
}

void APTSubsystem::HealPlayer()
{
	if (BlockedByHost(EPTPerm::Heal)) return;
	if (IsJoinedClient())
	{
		// health belongs to the server: healing only here shows full for a moment, then the server value comes back
		SendAction(EPTAction::Heal, nullptr, 0, FText::GetEmpty());
		return;
	}
	HealActingPlayer();
}

void APTSubsystem::HealActingPlayer()
{
	AFGCharacterPlayer* Player = GetActingPlayer(); // the asking player for a client request (DoActionForClient), else our own
	if (UFGHealthComponent* Health = Player ? Player->GetHealthComponent() : nullptr)
	{
		Health->Heal(Health->GetMaxHealth());
		ActionDone = 1;
	}
}

int32 APTSubsystem::FindFlyPreset(const FString& Name) const
{
	for (int32 i = 0; i < Settings.FlyPresets.Num(); ++i)
	{
		const FPTFlyPreset& P = Settings.FlyPresets[i];
		if (P.Key.Equals(Name, ESearchCase::IgnoreCase) || P.Label.Equals(Name, ESearchCase::IgnoreCase)) return i;
	}
	return INDEX_NONE;
}

// per-player cheats: on a joined client the host may forbid them (the server ignores them then anyway)
void APTSubsystem::SetNoFallDamage(bool bEnable)
{
	if (bEnable && (BlockedByHost(EPTPerm::NoFallDamage) || PTCompat::IsOff(EPTCompat::FallDamage))) return;
	Settings.bNoFallDamage = bEnable;
	PTHeld::Set(Settings, &FPTSettings::bNoFallDamage, false); // the player's own choice from now on
	Settings.Save();
}

void APTSubsystem::SetNoRadiation(bool bEnable)
{
	if (bEnable && BlockedByHost(EPTPerm::NoRadiation)) return;
	Settings.bNoRadiation = bEnable;
	PTHeld::Set(Settings, &FPTSettings::bNoRadiation, false); // the player's own choice from now on
	Settings.Save();
}

void APTSubsystem::SetNoAmmo(bool bEnable)
{
	if (bEnable && BlockedByHost(EPTPerm::NoAmmo)) return;
	Settings.bNoAmmo = bEnable;
	PTHeld::Set(Settings, &FPTSettings::bNoAmmo, false); // the player's own choice from now on
	Settings.Save();
}

void APTSubsystem::SetOneHitKill(bool bEnable)
{
	if (bEnable && BlockedByHost(EPTPerm::OneHitKill)) return;
	Settings.bOneHitKill = bEnable;
	PTHeld::Set(Settings, &FPTSettings::bOneHitKill, false); // the player's own choice from now on
	Settings.Save();
}

