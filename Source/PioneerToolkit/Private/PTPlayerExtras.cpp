// Player extras: no fall damage, no ammo, third person camera.

#include "PTSubsystem.h"
#include "PTCompat.h"
#include "PTPerf.h"
#include "PTGameAccess.h"
#include "PTLog.h"
#include "PTRemoteCallObject.h"

#include "Curves/CurveFloat.h"
#include "Equipment/FGAmmoType.h"
#include "EngineUtils.h"
#include "Equipment/FGWeapon.h"
#include "FGCharacterPlayer.h"


namespace
{
	/** safety net: if a reload with "no ammo" ended up with an empty magazine, fill it */
	void FixEmptyReload(AFGWeapon* Weapon, TMap<TWeakObjectPtr<AFGWeapon>, bool>& WasReloading)
	{
		if (!Weapon) return;
		const bool bReloading = Weapon->GetIsReloading();
		bool& bWas = WasReloading.FindOrAdd(Weapon);
		if (bWas && !bReloading && Weapon->GetCurrentAmmo() <= 0 && Weapon->GetMagSize() > 0)
		{
			static const FIntProperty* CountProp = FindFProperty<FIntProperty>(AFGWeapon::StaticClass(), TEXT("mCurrentAmmoCount"));
			if (CountProp) CountProp->SetPropertyValue_InContainer(Weapon, Weapon->GetMagSize());
		}
		bWas = bReloading;
	}
}

void APTSubsystem::TickPlayerExtras()
{
	PTPerf::FScope PerfScope(PTPerf::PlayerExtras);
	AFGCharacterPlayer* Player = GetPlayer();
	if (!Player) return;

	// fall damage: a curve that is always 0 (stilts set their own curve when equipped; ours wins while this is on)
	if (!NoFallDamageCurve)
	{
		NoFallDamageCurve = NewObject<UCurveFloat>(this);
		NoFallDamageCurve->FloatCurve.AddKey(0.f, 0.f);
		NoFallDamageCurve->FloatCurve.AddKey(100000.f, 0.f);
	}
	// game update protection: the fall damage curve is not touched while that game field may have changed
	UCurveFloat* Current = FPTGameAccess::GetFallDamageOverride(Player);
	if (PTCompat::IsOff(EPTCompat::FallDamage)) {}
	else if (Settings.bNoFallDamage)
	{
		if (Current != NoFallDamageCurve)
		{
			GameFallDamageCurve = Current; // what the game set last (stilts on, or nullptr after taking them off)
			Player->SetFallDamageOverride(NoFallDamageCurve);
		}
	}
	else if (Current == NoFallDamageCurve)
	{
		Player->SetFallDamageOverride(GameFallDamageCurve.Get()); // the stilts' curve again, if they are still on
		GameFallDamageCurve.Reset();
	}

	// no radiation: the same immunity the hazmat suit gives, added on top (the suit keeps its own share)
	if (Settings.bNoRadiation && RadiationImmunePlayer.Get() != Player)
	{
		Player->AddRadiationImmunity(1.f);
		RadiationImmunePlayer = Player;
	}
	else if (!Settings.bNoRadiation && RadiationImmunePlayer.Get() == Player)
	{
		Player->AddRadiationImmunity(-1.f);
		RadiationImmunePlayer.Reset();
	}

	// multiplayer: the hooks check each player's own toggles; a joined client tells the server about ours
	uint8 Flags = (uint8)((Settings.bNoFallDamage ? EPTPlayerFlag::NoFallDamage : 0) | (Settings.bNoRadiation ? EPTPlayerFlag::NoRadiation : 0)
		| (Settings.bOneHitKill ? EPTPlayerFlag::OneHitKill : 0) | (Settings.bNoAmmo ? EPTPlayerFlag::NoAmmo : 0)
		| HoverpackFlags());
	if (IsJoinedClient() && !IsLocalServerAdmin()) Flags = (uint8)(Flags & ~PTPerm::DeniedPlayerFlags(GetClientDenied())); // admin panel
	UPTRemoteCallObject::LocalPlayerFlags = Flags;
	SendHoverpack(); // before the flags: the server applies the values when the switch arrives
	if (IsJoinedClient() && SentPlayerFlags != (int32)Flags)
	{
		if (UPTRemoteCallObject* Rco = GetServerRco())
		{
			Rco->Server_SetPlayerFlags(Flags);
			SentPlayerFlags = Flags;
		}
	}
	if (Settings.bNoAmmo && Player->HasAuthority())
	{
		static TMap<TWeakObjectPtr<AFGWeapon>, bool> WasReloading;
		if (WasReloading.Num() > 16) for (auto It = WasReloading.CreateIterator(); It; ++It) if (!It->Key.IsValid()) It.RemoveCurrent(); // weapons dropped or dismantled
		for (AFGEquipment* Equipment : Player->GetActiveEquipments())
		{
			FixEmptyReload(Cast<AFGWeapon>(Equipment), WasReloading);
		}
	}
}

// ---------------------------------------------------------------- Third person

bool APTSubsystem::IsThirdPerson() const
{
	// the target mode: during the game's camera transition it already shows where it goes
	const AFGCharacterPlayer* Player = GetPlayer();
	return Player && Player->GetTargetCameraMode() == ECameraMode::ECM_ThirdPerson;
}

void APTSubsystem::SetThirdPerson(bool bEnable)
{
	// only the camera of this PC: the game itself switches the local view (vehicles do the same), the server is not involved
	AFGCharacterPlayer* Player = GetPlayer();
	if (!Player) return;
	const ECameraMode Wanted = bEnable ? ECameraMode::ECM_ThirdPerson : ECameraMode::ECM_FirstPerson;
	if (Player->GetTargetCameraMode() == Wanted && Player->GetCameraMode() == Wanted) return;
	Player->SetCameraMode(Wanted);
	UE_LOG(LogPioneerToolkit, Display, TEXT("Camera: %s"), bEnable ? TEXT("third person") : TEXT("first person"));
}
