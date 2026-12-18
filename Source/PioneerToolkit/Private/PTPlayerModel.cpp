// Iris as the player model (see PTPlayerModel.h): third-person model, color-only first-person arms, pioneer mask and
// equipment (gas mask, jetpack / hoverpack, Blade Runners) hidden on request. Settings in PioneerToolkit.json
// (irisPlayerModel, irisPioneerMask, hideGasMask, hideBackEquipment, hideLegEquipment).
#include "PTPlayerModel.h"
#include "PTSubsystem.h"
#include "UObject/StrongObjectPtr.h"
#include "Components/MeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/Texture.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "PTLog.h"
#include "FGCharacterPlayer.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Equipment/FGEquipment.h"

namespace
{
	// Content/PlayerModel in the mod
	const TCHAR* ModelPaths[PTPlayerModel::NumModels] = {
		TEXT("/PioneerToolkit/PlayerModel/Chibi/SK_Iris_Chibi.SK_Iris_Chibi"),
		TEXT("/PioneerToolkit/PlayerModel/Adult/SK_Iris_Adult.SK_Iris_Adult"),
	};
	int32 GModelOn = -1;
	/** a model that could not be loaded is not tried again on every equipment change */
	bool GModelMissing[PTPlayerModel::NumModels] = { false, false };

	struct FModelSwap
	{
		TWeakObjectPtr<USkeletalMeshComponent> Component;
		TStrongObjectPtr<USkeletalMesh> Original;
		TArray<TStrongObjectPtr<UMaterialInterface>> Overrides;

		void Apply(USkeletalMeshComponent* Target, USkeletalMesh* Replacement)
		{
			Component = Target;
			Original.Reset(Target->GetSkeletalMeshAsset());
			for (const auto& Material : Target->OverrideMaterials)
				Overrides.Emplace(Material.Get());
			Target->SetSkeletalMeshAsset(Replacement);
			Target->EmptyOverrideMaterials();
		}

		void Undo()
		{
			if (USkeletalMeshComponent* Target = Component.Get())
			{
				Target->SetSkeletalMeshAsset(Original.Get());
				Target->EmptyOverrideMaterials();
				for (int32 Index = 0; Index < Overrides.Num(); ++Index)
					if (Overrides[Index].IsValid()) Target->SetMaterial(Index, Overrides[Index].Get());
			}
			Component.Reset();
			Original.Reset();
			Overrides.Reset();
		}
	};
	FModelSwap BodySwap;

	// 1P arms: the game's own arm mesh and 1P materials stay (animation, Panini projection, masks, normals); only the
	// sleeves get Iris' suit through a dynamic instance with another Albedo. Slot 2 = torso / sleeves of SK_Pioneer_1P_01.
	struct FArmAlbedo { int32 Slot; TStrongObjectPtr<UMaterialInterface> PreviousOverride; TWeakObjectPtr<UMaterialInstanceDynamic> Applied; };
	TWeakObjectPtr<USkeletalMeshComponent> AlbedoArms;
	TArray<FArmAlbedo> AlbedoSlots;

	// Iris arms on the original 1P mesh: per slot an own Albedo plus a black "ID Mask" (= no player-color tint,
	// no honeycomb). Slot 1 = gloves (white), slot 2 = torso/sleeves (Astra's wool). Boots/legs stay original.
	void ApplyArmSlot(USkeletalMeshComponent* Arms, int32 Slot, const TCHAR* AlbedoPath)
	{
		UMaterialInterface* Current = Arms->GetMaterial(Slot);
		UTexture* Tex = LoadObject<UTexture>(nullptr, AlbedoPath);
		UTexture* Mask = LoadObject<UTexture>(nullptr, TEXT("/PioneerToolkit/PlayerModel/Arms/T_IrisArm_Mask.T_IrisArm_Mask"));
		if (!Current || !Tex || !Mask)
		{
			UE_LOG(LogPioneerToolkit, Warning, TEXT("Player model: arm slot %d skipped (material %s, albedo %s, mask %s)"), Slot, *GetNameSafe(Current), *GetNameSafe(Tex), *GetNameSafe(Mask));
			return;
		}
		UMaterialInterface* Previous = Arms->OverrideMaterials.IsValidIndex(Slot) ? Arms->OverrideMaterials[Slot].Get() : nullptr;
		UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Current, Arms);
		Mid->SetTextureParameterValue(TEXT("Albedo"), Tex);
		Mid->SetTextureParameterValue(TEXT("ID Mask"), Mask);
		Arms->SetMaterial(Slot, Mid);
		AlbedoSlots.Add(FArmAlbedo{ Slot, TStrongObjectPtr<UMaterialInterface>(Previous), Mid });
	}

	void ApplyArmAlbedo(USkeletalMeshComponent* Arms)
	{
		if (!Arms) return;
		AlbedoArms = Arms;
		ApplyArmSlot(Arms, 1, TEXT("/PioneerToolkit/PlayerModel/Arms/T_IrisArm_Glove_Cuff.T_IrisArm_Glove_Cuff"));
		ApplyArmSlot(Arms, 2, TEXT("/PioneerToolkit/PlayerModel/Arms/T_IrisArm_Sleeve_Long.T_IrisArm_Sleeve_Long"));
	}

	void RestoreArmAlbedo()
	{
		if (USkeletalMeshComponent* Arms = AlbedoArms.Get())
			for (const FArmAlbedo& A : AlbedoSlots)
				// only when our instance is still on the slot: the game may have changed it meanwhile (outfit change)
				if (A.Applied.IsValid() && Arms->GetMaterial(A.Slot) == A.Applied.Get()) Arms->SetMaterial(A.Slot, A.PreviousOverride.Get());
		AlbedoSlots.Reset();
		AlbedoArms.Reset();
	}

	TArray<TWeakObjectPtr<USceneComponent>> GHidden;
	/** static meshes taken off the helmet etc.: the game turns their visibility back on (camera mode), an empty mesh stays empty */
	TMap<TWeakObjectPtr<UStaticMeshComponent>, TWeakObjectPtr<UStaticMesh>> GRemovedMeshes;
	bool GMaskHidden = false;

	/** the game's helmet and trinket hang on the 3P mesh; the model brings its own head */
	bool IsOutfitPart(const USceneComponent* C)
	{
		const FString Name = C->GetName();
		const FString Socket = C->GetAttachSocketName().ToString();
		return Name.Contains(TEXT("Helmet")) || Name.Contains(TEXT("Trinket"))
			|| Socket.Contains(TEXT("helmet")) || Socket.Contains(TEXT("trinket"));
	}

	void ShowOutfit()
	{
		for (const TWeakObjectPtr<USceneComponent>& C : GHidden) if (C.IsValid()) C->SetHiddenInGame(false, true);
		GHidden.Reset();
		for (const TPair<TWeakObjectPtr<UStaticMeshComponent>, TWeakObjectPtr<UStaticMesh>>& R : GRemovedMeshes)
			if (R.Key.IsValid() && R.Value.IsValid() && R.Key->GetStaticMesh() == nullptr) R.Key->SetStaticMesh(R.Value.Get());
		GRemovedMeshes.Reset();
		GMaskHidden = false;
	}

	// hidden in game, not SetVisibility: the game sets the helmet's visibility itself (camera mode, customization)
	void HideOutfit(USkeletalMeshComponent* Mesh3P)
	{
		for (USceneComponent* Child : Mesh3P->GetAttachChildren())
		{
			// only the pioneer's own parts: equipment on the head (gas mask) sits on the same socket but has its own switch
			if (Child && Child->GetOwner() == Mesh3P->GetOwner() && IsOutfitPart(Child))
			{
				UE_LOG(LogPioneerToolkit, Log, TEXT("Player model: pioneer mask part hidden: %s (socket %s)"), *Child->GetName(), *Child->GetAttachSocketName().ToString());
				Child->SetHiddenInGame(true, true);
				GHidden.Add(Child);
				if (UStaticMeshComponent* Static = Cast<UStaticMeshComponent>(Child))
				{
					if (UStaticMesh* Helmet = Static->GetStaticMesh())
					{
						GRemovedMeshes.Add(Static, Helmet);
						Static->SetStaticMesh(nullptr);
					}
				}
			}
		}
		GMaskHidden = true;
	}

	void RestoreModel()
	{
		BodySwap.Undo();
		RestoreArmAlbedo();
		ShowOutfit();
		GModelOn = -1;
	}

	bool IsModelOn(AFGCharacterPlayer* Player)
	{
		return Player && GModelOn >= 0 && BodySwap.Component.IsValid() && BodySwap.Component.Get() == Player->GetMesh3P();
	}

	bool SwapModel(AFGCharacterPlayer* Player, int32 Model)
	{
		USkeletalMeshComponent* Mesh3P = Player->GetMesh3P();
		if (!Mesh3P || GModelMissing[Model]) return false;
		USkeletalMesh* Replacement = LoadObject<USkeletalMesh>(nullptr, ModelPaths[Model]);
		if (!Replacement)
		{
			GModelMissing[Model] = true;
			UE_LOG(LogPioneerToolkit, Warning, TEXT("Player model: %s not found (not cooked?)"), ModelPaths[Model]);
			return false;
		}
		if (Player->GetMesh1P() != Mesh3P) ApplyArmAlbedo(Player->GetMesh1P());
		BodySwap.Apply(Mesh3P, Replacement);
		GModelOn = Model;
		UE_LOG(LogPioneerToolkit, Log, TEXT("Player model: %s"), *Replacement->GetName());
		return true;
	}

	/** equipment we hid (gas mask, jetpack / hoverpack, Blade Runners): its primitive components */
	TArray<TWeakObjectPtr<UPrimitiveComponent>> GHiddenEquipment;
	/** how many parts were hidden per slot last time (head, back, legs): logged when it changes */
	int32 GHiddenCount[3] = { -1, -1, -1 };

	void ShowEquipment()
	{
		// components of an equipment that was put away meanwhile stay invisible anyway (its actor is hidden)
		for (const TWeakObjectPtr<UPrimitiveComponent>& C : GHiddenEquipment) if (C.IsValid()) C->SetHiddenInGame(false);
		GHiddenEquipment.Reset();
	}

	void HideSlot(AFGCharacterPlayer* Player, EEquipmentSlot Slot, int32 Index)
	{
		AFGEquipment* Equipment = Player->GetEquipmentInSlot(Slot);
		const int32 Before = GHiddenEquipment.Num();
		if (Equipment)
		{
			// the equipment actor and everything attached to it (its 3P mesh sits on a socket of the pioneer)
			TArray<AActor*> Actors = { Equipment };
			Equipment->GetAttachedActors(Actors, false, true);
			for (AActor* A : Actors)
			{
				TInlineComponentArray<UPrimitiveComponent*> Prims(A);
				for (UPrimitiveComponent* P : Prims)
				{
					if (!P || P->bHiddenInGame) continue;
					P->SetHiddenInGame(true);
					GHiddenEquipment.Add(P);
				}
			}
			// components the equipment put straight onto the pioneer's 3P mesh
			if (USkeletalMeshComponent* Mesh = Player->GetMesh3P())
			{
				for (USceneComponent* Child : Mesh->GetAttachChildren())
				{
					UPrimitiveComponent* P = Cast<UPrimitiveComponent>(Child);
					if (P && !P->bHiddenInGame && P->GetOwner() == Equipment)
					{
						P->SetHiddenInGame(true);
						GHiddenEquipment.AddUnique(P);
					}
				}
			}
		}
		const int32 Count = GHiddenEquipment.Num() - Before;
		if (Count != GHiddenCount[Index])
		{
			GHiddenCount[Index] = Count;
			UE_LOG(LogPioneerToolkit, Log, TEXT("Player model: %d part(s) of %s hidden"), Count, Equipment ? *Equipment->GetClass()->GetName() : TEXT("(empty slot)"));
		}
	}

	TWeakObjectPtr<APTSubsystem> GSub;
	FDelegateHandle GEquippedHandle, GUnequippedHandle;
	bool GApplyQueued = false;

	/** equipment changed on the local player: apply again on the next frame (the equipment attaches its meshes after the event) */
	void OnEquipmentChanged(AFGCharacterPlayer* Player, AFGEquipment*)
	{
		APTSubsystem* Sub = GSub.Get();
		if (!Sub || GApplyQueued || !Player || !Player->IsLocallyControlled()) return;
		UWorld* World = Sub->GetWorld();
		if (!World || Player->GetWorld() != World) return;
		GApplyQueued = true;
		World->GetTimerManager().SetTimerForNextTick([]()
		{
			GApplyQueued = false;
			if (APTSubsystem* S = GSub.Get()) S->ApplyPlayerModel();
		});
	}
}

void PTPlayerModel::Apply(AFGCharacterPlayer* Player, int32 Model, bool bPioneerMask, uint8 HiddenSlots)
{
	if (Model >= NumModels) Model = -1;
	if (!Player)
	{
		// no character right now (loading, respawn): what we changed belongs to a character that is gone
		if (!BodySwap.Component.IsValid()) RestoreModel();
		return;
	}

	// body
	if (Model < 0)
	{
		if (GModelOn >= 0 || BodySwap.Component.IsValid()) RestoreModel();
	}
	else if (!IsModelOn(Player) || GModelOn != Model)
	{
		RestoreModel(); // the other model, or a swap on a character that is gone (respawn)
		SwapModel(Player, Model);
	}

	// pioneer mask (the game's helmet and trinket) only goes away while Iris is on: she brings her own head
	const bool bWantMaskHidden = IsModelOn(Player) && !bPioneerMask;
	if (bWantMaskHidden && !GMaskHidden) { if (USkeletalMeshComponent* Mesh3P = Player->GetMesh3P()) HideOutfit(Mesh3P); }
	else if (!bWantMaskHidden && GMaskHidden) ShowOutfit();

	// equipment (gas mask, jetpack / hoverpack, Blade Runners): shown again and hidden anew, so a newly equipped item
	// is hidden and a put-away one is let go
	ShowEquipment();
	if (HiddenSlots & HideHead) HideSlot(Player, EEquipmentSlot::ES_HEAD, 0);
	if (HiddenSlots & HideBack) HideSlot(Player, EEquipmentSlot::ES_BACK, 1);
	if (HiddenSlots & HideLegs) HideSlot(Player, EEquipmentSlot::ES_LEGS, 2);
}

void PTPlayerModel::Start(APTSubsystem* Sub)
{
	GSub = Sub;
	if (!GEquippedHandle.IsValid()) GEquippedHandle = AFGCharacterPlayer::OnEquipmentEquipped.AddStatic(&OnEquipmentChanged);
	if (!GUnequippedHandle.IsValid()) GUnequippedHandle = AFGCharacterPlayer::OnEquipmentUnequipped.AddStatic(&OnEquipmentChanged);
}

void PTPlayerModel::Stop()
{
	if (GEquippedHandle.IsValid()) AFGCharacterPlayer::OnEquipmentEquipped.Remove(GEquippedHandle);
	if (GUnequippedHandle.IsValid()) AFGCharacterPlayer::OnEquipmentUnequipped.Remove(GUnequippedHandle);
	GEquippedHandle.Reset();
	GUnequippedHandle.Reset();
	GApplyQueued = false;
	GSub.Reset();
	// the world ends: the character goes with it, only our bookkeeping is cleared
	BodySwap.Component.Reset();
	BodySwap.Original.Reset();
	BodySwap.Overrides.Reset();
	AlbedoSlots.Reset();
	AlbedoArms.Reset();
	GHidden.Reset();
	GRemovedMeshes.Reset();
	GHiddenEquipment.Reset();
	GMaskHidden = false;
	GModelOn = -1;
	for (int32& Count : GHiddenCount) Count = -1;
}
