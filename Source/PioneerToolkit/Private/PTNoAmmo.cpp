// "No ammo": the player inventory pretends to hold plenty of every ammunition type (like the game's "no cost"
// does for building). Ammo selection, reloading and the magazine on the weapon all work like normal, nothing is used up.

#include "PTPerf.h"
#include "CoreMinimal.h"
#include "Patching/NativeHookManager.h"

#include "Equipment/FGAmmoType.h"
#include "Equipment/FGWeapon.h"
#include "FGCharacterPlayer.h"
#include "FGInventoryComponent.h"
#include "PTLog.h"
#include "PTRemoteCallObject.h"

bool GPTNoAmmo = false;

namespace
{
	constexpr int32 FreeAmmoCount = 999;

	bool IsFreeAmmo(const UFGInventoryComponent* Inventory, const UClass* Item)
	{
		if (!Inventory || !Item || !Item->IsChildOf(UFGAmmoType::StaticClass())) return false;
		const AActor* Owner = Inventory->GetOwner();
		// each player by their own toggle (multiplayer host: a joined client's too)
		return Owner && Owner->IsA<AFGCharacterPlayer>() && UPTRemoteCallObject::HasPlayerFlag(Owner, EPTPlayerFlag::NoAmmo);
	}
}

void PT_InstallNoAmmoHooks()
{
#if !WITH_EDITOR
	SUBSCRIBE_METHOD(UFGInventoryComponent::GetNumItems, [](auto& Scope, const UFGInventoryComponent* Self, TSubclassOf<UFGItemDescriptor> ItemClass)
	{
		PTPerf::FScope PerfScope(PTPerf::HookAmmo);
		if (IsFreeAmmo(Self, ItemClass)) Scope.Override(FreeAmmoCount);
	});
	SUBSCRIBE_METHOD(UFGInventoryComponent::HasItems, [](auto& Scope, const UFGInventoryComponent* Self, TSubclassOf<UFGItemDescriptor> ItemClass, int32 Num)
	{
		PTPerf::FScope PerfScope(PTPerf::HookAmmo);
		if (IsFreeAmmo(Self, ItemClass)) Scope.Override(true);
	});
	SUBSCRIBE_METHOD(UFGInventoryComponent::Remove, [](auto& Scope, UFGInventoryComponent* Self, TSubclassOf<UFGItemDescriptor> ItemClass, int32 Num)
	{
		PTPerf::FScope PerfScope(PTPerf::HookAmmo);
		if (IsFreeAmmo(Self, ItemClass)) Scope.Cancel();
	});
	SUBSCRIBE_METHOD(AFGWeapon::GetSpareAmmunition, [](auto& Scope, const AFGWeapon* Self, TSubclassOf<UFGAmmoType> AmmoType)
	{
		if (AmmoType && UPTRemoteCallObject::HasPlayerFlag(Self, EPTPlayerFlag::NoAmmo)) Scope.Override(FreeAmmoCount);
	});
	UE_LOG(LogPioneerToolkit, Display, TEXT("No ammo hooks installed"));
#endif
}
