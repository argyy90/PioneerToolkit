// Player extras: no fall damage, no ammo.

#include "PTSubsystem.h"
#include "PTPerf.h"
#include "PTGameAccess.h"

#include "Curves/CurveFloat.h"
#include "Equipment/FGAmmoType.h"
#include "Equipment/FGWeapon.h"
#include "FGCharacterPlayer.h"

extern bool GPTNoAmmo;
extern bool GPTOneHitKill;
extern bool GPTNoRadiation;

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
	UCurveFloat* Current = FPTGameAccess::GetFallDamageOverride(Player);
	if (Settings.bNoFallDamage)
	{
		if (Current != NoFallDamageCurve) Player->SetFallDamageOverride(NoFallDamageCurve);
	}
	else if (Current == NoFallDamageCurve)
	{
		Player->SetFallDamageOverride(nullptr);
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

	GPTNoAmmo = Settings.bNoAmmo;
	GPTNoRadiation = Settings.bNoRadiation;
	GPTOneHitKill = Settings.bOneHitKill;
	if (Settings.bNoAmmo && Player->HasAuthority())
	{
		static TMap<TWeakObjectPtr<AFGWeapon>, bool> WasReloading;
		for (AFGEquipment* Equipment : Player->GetActiveEquipments())
		{
			FixEmptyReload(Cast<AFGWeapon>(Equipment), WasReloading);
		}
	}
}
