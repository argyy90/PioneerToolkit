// Iris as the player model (see PTPlayerModel.h): third-person model, color-only first-person arms, pioneer mask and
// equipment (gas mask, jetpack / hoverpack, Blade Runners) hidden on request. Settings in PioneerToolkit.json
// (irisPlayerModel, irisPioneerMask, hideGasMask, hideBackEquipment, hideLegEquipment, irisWings).
#include "PTPlayerModel.h"
#include "PTIrisWings.h"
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
#include "PhysicsEngine/PhysicsAsset.h"
#include "Equipment/FGEquipment.h"
#include "PTServerState.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/PlayerController.h"
#include "PTRemoteCallObject.h"
#include "PTPerf.h"

namespace
{
	// Content/PlayerModel in the mod
	const TCHAR* ModelPaths[PTPlayerModel::NumModels] = {
		TEXT("/PioneerToolkit/PlayerModel/Chibi/SK_Iris_Chibi.SK_Iris_Chibi"),
		TEXT("/PioneerToolkit/PlayerModel/Adult/SK_Iris_Adult.SK_Iris_Adult"),
		TEXT("/PioneerToolkit/PlayerModel/Exo/SK_Iris_Exo.SK_Iris_Exo"),
		TEXT("/PioneerToolkit/PlayerModel/Scarlet/SK_Iris_Scarlet.SK_Iris_Scarlet"),
		// TEMPORARY test model (alex, 22.12.2026): remove with Content/PlayerModel/Test and the dev button
		TEXT("/PioneerToolkit/PlayerModel/Test/Moonlit/SK_MoonlitOfficeV9.SK_MoonlitOfficeV9"),
	};
	/** own 1P arm meshes (1PCharacter_Skeleton) of the skins; null = the game's arms with Iris' textures (ApplyArmAlbedo) */
	const TCHAR* ArmPaths[PTPlayerModel::NumModels] = {
		nullptr,
		nullptr,
		TEXT("/PioneerToolkit/PlayerModel/Exo/SK_Iris_Exo_1P.SK_Iris_Exo_1P"),
		TEXT("/PioneerToolkit/PlayerModel/Scarlet/SK_Iris_Scarlet_1P.SK_Iris_Scarlet_1P"),
		nullptr, // test model: no own arms
	};
	int32 GModelOn = -1;
	/** a model that could not be loaded is not tried again on every equipment change */
	bool GModelMissing[PTPlayerModel::NumModels] = {};

	bool HasBodies(const UPhysicsAsset* Physics) { return Physics && Physics->SkeletalBodySetups.Num() > 0; }

	struct FModelSwap
	{
		TWeakObjectPtr<USkeletalMeshComponent> Component;
		TStrongObjectPtr<USkeletalMesh> Original;
		TArray<TStrongObjectPtr<UMaterialInterface>> Overrides;
		/** the component's own physics asset override before the swap (usually none) */
		TStrongObjectPtr<UPhysicsAsset> PreviousPhysics;
		bool bPhysicsSet = false;

		void Apply(USkeletalMeshComponent* Target, USkeletalMesh* Replacement)
		{
			Component = Target;
			Original.Reset(Target->GetSkeletalMeshAsset());
			for (const auto& Material : Target->OverrideMaterials)
				Overrides.Emplace(Material.Get());
			// the pioneer's physics asset (ragdoll bodies): our models have none, and without bodies the game's death
			// ragdoll stops early ("Character with zero mesh bodies tried to activate ragdolling") and the player stays
			// half alive (walks around, can't do anything, "Press ... to Respawn"). Same skeleton, so the bodies fit.
			UPhysicsAsset* Physics = Target->GetPhysicsAsset();
			const UPhysicsAsset* MeshPhysics = Original.IsValid() ? Original->GetPhysicsAsset() : nullptr;
			PreviousPhysics.Reset(Physics != MeshPhysics ? Physics : nullptr);
			Target->SetSkeletalMeshAsset(Replacement);
			Target->EmptyOverrideMaterials();
			bPhysicsSet = false;
			if (!HasBodies(Replacement->GetPhysicsAsset()) && HasBodies(Physics))
			{
				Target->SetPhysicsAsset(Physics, true);
				bPhysicsSet = true;
			}
		}

		/** the game put its own mesh back meanwhile (customization, respawn): nothing to undo, only our notes go */
		void Forget()
		{
			Component.Reset();
			Original.Reset();
			Overrides.Reset();
			PreviousPhysics.Reset();
			bPhysicsSet = false;
		}

		void Undo()
		{
			if (USkeletalMeshComponent* Target = Component.Get())
			{
				Target->SetSkeletalMeshAsset(Original.Get());
				if (bPhysicsSet) Target->SetPhysicsAsset(PreviousPhysics.Get(), true);
				Target->EmptyOverrideMaterials();
				for (int32 Index = 0; Index < Overrides.Num(); ++Index)
					if (Overrides[Index].IsValid()) Target->SetMaterial(Index, Overrides[Index].Get());
			}
			Component.Reset();
			Original.Reset();
			Overrides.Reset();
			PreviousPhysics.Reset();
			bPhysicsSet = false;
		}
	};
	FModelSwap BodySwap;
	/** 1P arms of a skin with its own arm mesh (materials with the game's Panini projection, see ArmPaths) */
	FModelSwap ArmSwap;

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
		if (!Mid) return; // could not be made: the arm keeps the game's material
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
		ArmSwap.Undo();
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
		USkeletalMeshComponent* Mesh1P = Player->GetMesh1P();
		if (Mesh1P && Mesh1P != Mesh3P)
		{
			USkeletalMesh* Arms = ArmPaths[Model] ? LoadObject<USkeletalMesh>(nullptr, ArmPaths[Model]) : nullptr;
			if (Arms) ArmSwap.Apply(Mesh1P, Arms);
			else
			{
				if (ArmPaths[Model]) UE_LOG(LogPioneerToolkit, Warning, TEXT("Player model: arms %s not found, Iris arms instead"), ArmPaths[Model]);
				ApplyArmAlbedo(Mesh1P);
			}
		}
		BodySwap.Apply(Mesh3P, Replacement);
		GModelOn = Model;
		UE_LOG(LogPioneerToolkit, Log, TEXT("Player model: %s"), *Replacement->GetName());
		return true;
	}

	/** equipment we hid (gas mask, jetpack / hoverpack, Blade Runners): its primitive components */
	TArray<TWeakObjectPtr<UPrimitiveComponent>> GHiddenEquipment;
	/** how many parts were hidden per slot last time (head, back, legs): logged when it changes */
	int32 GHiddenCount[3] = { -1, -1, -1 };
	/** the local player's wings (PTIrisWings.h) */
	PTIrisWings::FState GWings;

	void ShowEquipment()
	{
		// components of an equipment that was put away meanwhile stay invisible anyway (its actor is hidden)
		for (const TWeakObjectPtr<UPrimitiveComponent>& C : GHiddenEquipment) if (C.IsValid()) C->SetHiddenInGame(false);
		GHiddenEquipment.Reset();
	}

	/** the equipment itself, or something it spawned (owner chain), e.g. the second Blade Runner on the other leg */
	bool BelongsTo(const AActor* Actor, const AActor* Equipment)
	{
		for (int32 Depth = 0; Actor && Depth < 4; ++Depth, Actor = Actor->GetOwner())
			if (Actor == Equipment) return true;
		return false;
	}

	void HideComponent(UPrimitiveComponent* P)
	{
		if (!P || P->bHiddenInGame) return;
		P->SetHiddenInGame(true);
		GHiddenEquipment.AddUnique(P);
	}

	void HideSlot(AFGCharacterPlayer* Player, EEquipmentSlot Slot, int32 Index)
	{
		AFGEquipment* Equipment = Player->GetEquipmentInSlot(Slot);
		const int32 Before = GHiddenEquipment.Num();
		if (Equipment)
		{
			// the equipment actor, everything attached to it, and actors it spawned onto the pioneer (one per leg etc.)
			TArray<AActor*> Actors = { Equipment };
			Equipment->GetAttachedActors(Actors, false, true);
			TArray<AActor*> OnPlayer;
			Player->GetAttachedActors(OnPlayer, true, true);
			for (AActor* A : OnPlayer) if (A && A != Equipment && BelongsTo(A, Equipment)) Actors.AddUnique(A);
			for (AActor* A : Actors)
			{
				TInlineComponentArray<UPrimitiveComponent*> Prims(A);
				for (UPrimitiveComponent* P : Prims) HideComponent(P);
			}
			// components the equipment put straight onto the pioneer's 3P mesh
			if (USkeletalMeshComponent* Mesh = Player->GetMesh3P())
			{
				for (USceneComponent* Child : Mesh->GetAttachChildren())
				{
					if (Child && BelongsTo(Child->GetOwner(), Equipment)) HideComponent(Cast<UPrimitiveComponent>(Child));
				}
			}
		}
		const int32 Count = GHiddenEquipment.Num() - Before;
		if (Count != GHiddenCount[Index])
		{
			GHiddenCount[Index] = Count;
			UE_LOG(LogPioneerToolkit, Log, TEXT("Player model: %d part(s) of %s hidden"), Count, Equipment ? *Equipment->GetClass()->GetName() : TEXT("(empty slot)"));
			for (int32 i = Before; i < GHiddenEquipment.Num(); ++i)
				if (UPrimitiveComponent* P = GHiddenEquipment[i].Get())
					UE_LOG(LogPioneerToolkit, Log, TEXT("Player model:   %s (owner %s, socket %s)"), *P->GetName(), *GetNameSafe(P->GetOwner()), *P->GetAttachSocketName().ToString());
			// what else hangs on the pioneer: shows a part we did not find
			if (USkeletalMeshComponent* Mesh = Player->GetMesh3P())
				for (USceneComponent* Child : Mesh->GetAttachChildren())
					if (Child) UE_LOG(LogPioneerToolkit, Log, TEXT("Player model:   on the pioneer: %s (%s, owner %s, socket %s, hidden %d)"), *Child->GetName(),
						*Child->GetClass()->GetName(), *GetNameSafe(Child->GetOwner()), *Child->GetAttachSocketName().ToString(), Child->bHiddenInGame ? 1 : 0);
		}
	}

	// ---------------------------------------------------------------- the other players (multiplayer)

	struct FRemoteLook
	{
		FModelSwap Swap;
		int32 ModelOn = -1;
		bool bMaskHidden = false;
		TArray<TWeakObjectPtr<USceneComponent>> HiddenOutfit;
		TMap<TWeakObjectPtr<UStaticMeshComponent>, TWeakObjectPtr<UStaticMesh>> RemovedMeshes;
		TArray<TWeakObjectPtr<UPrimitiveComponent>> HiddenEquipment;
		PTIrisWings::FState Wings;
		// the look last seen for this character (kept while it has no player state, e.g. decoupled camera)
		int32 LastModel = -1;
		bool bLastMask = false;
		uint8 LastHidden = 0;
		uint8 LastWings = 0;
	};
	TMap<TWeakObjectPtr<AFGCharacterPlayer>, FRemoteLook> GRemote;

	USkeletalMesh* LoadModel(int32 Model)
	{
		if (Model < 0 || Model >= PTPlayerModel::NumModels || GModelMissing[Model]) return nullptr;
		USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, ModelPaths[Model]);
		if (!Mesh) GModelMissing[Model] = true;
		return Mesh;
	}

	void RemoteShowOutfit(FRemoteLook& L)
	{
		for (const TWeakObjectPtr<USceneComponent>& C : L.HiddenOutfit) if (C.IsValid()) C->SetHiddenInGame(false, true);
		L.HiddenOutfit.Reset();
		for (const TPair<TWeakObjectPtr<UStaticMeshComponent>, TWeakObjectPtr<UStaticMesh>>& R : L.RemovedMeshes)
			if (R.Key.IsValid() && R.Value.IsValid() && R.Key->GetStaticMesh() == nullptr) R.Key->SetStaticMesh(R.Value.Get());
		L.RemovedMeshes.Reset();
		L.bMaskHidden = false;
	}

	void RemoteHideOutfit(FRemoteLook& L, USkeletalMeshComponent* Mesh3P)
	{
		for (USceneComponent* Child : Mesh3P->GetAttachChildren())
		{
			if (!Child || Child->GetOwner() != Mesh3P->GetOwner() || !IsOutfitPart(Child)) continue;
			Child->SetHiddenInGame(true, true);
			L.HiddenOutfit.Add(Child);
			if (UStaticMeshComponent* Static = Cast<UStaticMeshComponent>(Child))
			{
				if (UStaticMesh* Helmet = Static->GetStaticMesh()) { L.RemovedMeshes.Add(Static, Helmet); Static->SetStaticMesh(nullptr); }
			}
		}
		L.bMaskHidden = true;
	}

	void RemoteShowEquipment(FRemoteLook& L)
	{
		for (const TWeakObjectPtr<UPrimitiveComponent>& C : L.HiddenEquipment) if (C.IsValid()) C->SetHiddenInGame(false);
		L.HiddenEquipment.Reset();
	}

	void RemoteHideSlot(FRemoteLook& L, AFGCharacterPlayer* Player, EEquipmentSlot Slot)
	{
		AFGEquipment* Equipment = Player->GetEquipmentInSlot(Slot);
		if (!Equipment) return;
		auto Hide = [&L](UPrimitiveComponent* P) { if (P && !P->bHiddenInGame) { P->SetHiddenInGame(true); L.HiddenEquipment.AddUnique(P); } };
		TArray<AActor*> Actors = { Equipment };
		Equipment->GetAttachedActors(Actors, false, true);
		TArray<AActor*> OnPlayer;
		Player->GetAttachedActors(OnPlayer, true, true);
		for (AActor* A : OnPlayer) if (A && A != Equipment && BelongsTo(A, Equipment)) Actors.AddUnique(A);
		for (AActor* A : Actors)
		{
			TInlineComponentArray<UPrimitiveComponent*> Prims(A);
			for (UPrimitiveComponent* P : Prims) Hide(P);
		}
		if (USkeletalMeshComponent* Mesh = Player->GetMesh3P())
		{
			for (USceneComponent* Child : Mesh->GetAttachChildren())
				if (Child && BelongsTo(Child->GetOwner(), Equipment)) Hide(Cast<UPrimitiveComponent>(Child));
		}
	}

	void ApplyRemoteOne(AFGCharacterPlayer* Player, FRemoteLook& L, int32 Model, bool bPioneerMask, uint8 HiddenSlots, uint8 Wings)
	{
		USkeletalMeshComponent* Mesh3P = Player->GetMesh3P();
		if (!Mesh3P) return;
		USkeletalMesh* Want = LoadModel(Model); // null: the normal pioneer (or the model is missing here)
		if (!Want) Model = -1;
		USkeletalMesh* Current = Mesh3P->GetSkeletalMeshAsset();
		const bool bOursOn = L.ModelOn >= 0 && L.Swap.Component.Get() == Mesh3P && Current == LoadModel(L.ModelOn);
		if (Model < 0)
		{
			if (bOursOn) L.Swap.Undo();
			else L.Swap.Forget();
			L.ModelOn = -1;
		}
		else if (!bOursOn || L.ModelOn != Model)
		{
			// another model, or the game put its own mesh back (customization, respawn): ours goes on top of it
			if (bOursOn) L.Swap.Undo();
			else L.Swap.Forget();
			L.Swap.Apply(Mesh3P, Want);
			L.ModelOn = Model;
			UE_LOG(LogPioneerToolkit, Log, TEXT("Player model: %s shows %s"), *GetNameSafe(Player->GetPlayerState()), *Want->GetName());
		}
		const bool bWantMaskHidden = L.ModelOn >= 0 && !bPioneerMask;
		if (bWantMaskHidden && !L.bMaskHidden) RemoteHideOutfit(L, Mesh3P);
		else if (!bWantMaskHidden && L.bMaskHidden) RemoteShowOutfit(L);
		if (HiddenSlots != 0 || L.HiddenEquipment.Num() > 0) RemoteShowEquipment(L);
		// wings between showing and hiding: "hide jetpack / hoverpack" wins (also runs with nothing hidden)
		L.Wings.Sync(Player, PTIrisWings::ToStyle(Wings), (HiddenSlots & PTPlayerModel::HideBack) != 0);
		if (HiddenSlots != 0)
		{
			if (HiddenSlots & PTPlayerModel::HideHead) RemoteHideSlot(L, Player, EEquipmentSlot::ES_HEAD);
			if (HiddenSlots & PTPlayerModel::HideBack) RemoteHideSlot(L, Player, EEquipmentSlot::ES_BACK);
			if (HiddenSlots & PTPlayerModel::HideLegs) RemoteHideSlot(L, Player, EEquipmentSlot::ES_LEGS);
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

void PTPlayerModel::Apply(AFGCharacterPlayer* Player, int32 Model, bool bPioneerMask, uint8 HiddenSlots, uint8 Wings)
{
	if (Model >= NumModels) Model = -1;
	if (!Player)
	{
		// no character right now (loading, respawn): what we changed belongs to a character that is gone
		if (!BodySwap.Component.IsValid()) RestoreModel();
		// photo mode (decoupled camera): the controller has another pawn, the character keeps its wings (see SyncWings)
		if (AFGCharacterPlayer* Last = GWings.Character.Get()) GWings.Sync(Last, PTIrisWings::ToStyle(Wings), (HiddenSlots & HideBack) != 0);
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
	// wings (with or without Iris) before the hiding: "hide jetpack / hoverpack" wins
	GWings.Sync(Player, PTIrisWings::ToStyle(Wings), (HiddenSlots & HideBack) != 0);
	if (HiddenSlots & HideHead) HideSlot(Player, EEquipmentSlot::ES_HEAD, 0);
	if (HiddenSlots & HideBack) HideSlot(Player, EEquipmentSlot::ES_BACK, 1);
	if (HiddenSlots & HideLegs) HideSlot(Player, EEquipmentSlot::ES_LEGS, 2);
}

void PTPlayerModel::SyncWings(AFGCharacterPlayer* Player, uint8 Wings, uint8 HiddenSlots)
{
	// photo mode with a decoupled camera: the controller has another pawn; our character still shows the wings
	if (!Player) Player = GWings.Character.Get();
	if (!Player) return;
	if (Wings == 0 && !GWings.IsActive()) return;
	GWings.Sync(Player, PTIrisWings::ToStyle(Wings), (HiddenSlots & HideBack) != 0);
}

void PTPlayerModel::ApplyRemote(UWorld* World, const APTServerState* State)
{
	if (!World) return;
	for (auto It = GRemote.CreateIterator(); It; ++It) if (!It->Key.IsValid()) { It->Value.Wings.Clear(); It.RemoveCurrent(); } // players who left
	for (TActorIterator<AFGCharacterPlayer> It(World); It; ++It)
	{
		AFGCharacterPlayer* Player = *It;
		if (!IsValid(Player) || Player->IsLocallyControlled()) continue; // ourselves: Apply
		// a character without a player state (decoupled camera: the player controls the camera, not the body) keeps
		// the look it had; the player's own character is not "locally controlled" then either and is skipped here
		APlayerState* PlayerState = Player->GetPlayerState();
		FRemoteLook* L = GRemote.Find(Player);
		if (!PlayerState)
		{
			if (L) ApplyRemoteOne(Player, *L, L->LastModel, L->bLastMask, L->LastHidden, L->LastWings);
			continue;
		}
		if (APlayerController* PC = World->GetFirstPlayerController(); PC && PC->PlayerState == PlayerState) continue; // ourselves
		const FPTPlayerLook* Look = State ? State->FindLook(PlayerState) : nullptr;
		if (!Look && !L) continue; // never changed: nothing to do
		if (!L) L = &GRemote.Add(Player);
		L->LastModel = Look ? Look->Model : -1;
		L->bLastMask = Look && Look->bPioneerMask;
		L->LastHidden = Look ? Look->HiddenSlots : 0;
		L->LastWings = Look ? Look->Wings : 0;
		ApplyRemoteOne(Player, *L, L->LastModel, L->bLastMask, L->LastHidden, L->LastWings);
	}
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
	BodySwap.PreviousPhysics.Reset();
	BodySwap.bPhysicsSet = false;
	ArmSwap.Component.Reset();
	ArmSwap.Original.Reset();
	ArmSwap.Overrides.Reset();
	ArmSwap.PreviousPhysics.Reset();
	ArmSwap.bPhysicsSet = false;
	AlbedoSlots.Reset();
	AlbedoArms.Reset();
	GHidden.Reset();
	GRemovedMeshes.Reset();
	GHiddenEquipment.Reset();
	GWings.Forget();
	GRemote.Reset();
	GMaskHidden = false;
	GModelOn = -1;
	for (int32& Count : GHiddenCount) Count = -1;
}

USkeletalMesh* PTPlayerModel::LoadModelMesh(int32 Model)
{
	return LoadModel(Model);
}

void APTSubsystem::SetIrisPlayerModel(int32 Model)
{
	Settings.IrisPlayerModel = FMath::Clamp(Model, -1, PTPlayerModel::NumModels - 1);
	Settings.Save();
	ApplyPlayerModel();
}

void APTSubsystem::SetIrisPioneerMask(bool bOn)
{
	Settings.bIrisPioneerMask = bOn;
	Settings.Save();
	ApplyPlayerModel();
}

bool APTSubsystem::GetHideEquipment(int32 Slot) const
{
	return Slot == 0 ? Settings.bHideGasMask : Slot == 1 ? Settings.bHideBackEquipment : Slot == 2 && Settings.bHideLegEquipment;
}

void APTSubsystem::SetHideEquipment(int32 Slot, bool bHide)
{
	if (Slot == 0) Settings.bHideGasMask = bHide;
	else if (Slot == 1) Settings.bHideBackEquipment = bHide;
	else if (Slot == 2) Settings.bHideLegEquipment = bHide;
	else return;
	Settings.Save();
	ApplyPlayerModel();
}

void APTSubsystem::ApplyPlayerModel()
{
	if (bDedicatedServer || !bWorldStarted) return;
	// the Iris model belongs to the rose reward; the equipment switches work on their own
	const uint8 HiddenSlots = (Settings.bHideGasMask ? PTPlayerModel::HideHead : 0) | (Settings.bHideBackEquipment ? PTPlayerModel::HideBack : 0)
		| (Settings.bHideLegEquipment ? PTPlayerModel::HideLegs : 0);
	PTPlayerModel::Apply(GetPlayer(), Settings.IrisPlayerModel, Settings.bIrisPioneerMask, HiddenSlots, PTIrisWings::Clamp(Settings.IrisWings));
}

void APTSubsystem::SetIrisWings(int32 Style)
{
	Settings.IrisWings = PTIrisWings::Clamp(Style);
	Settings.Save();
	ApplyPlayerModel();
}

void APTSubsystem::TickLooks(float RealDelta)
{
	LookTimer -= RealDelta;
	if (LookTimer > 0.f) return;
	LookTimer = 0.5f;
	UWorld* World = GetWorld();
	if (bDedicatedServer || !bWorldStarted || !World) return;
	const uint8 Hidden = (Settings.bHideGasMask ? PTPlayerModel::HideHead : 0) | (Settings.bHideBackEquipment ? PTPlayerModel::HideBack : 0)
		| (Settings.bHideLegEquipment ? PTPlayerModel::HideLegs : 0);
	const uint8 Wings = PTIrisWings::Clamp(Settings.IrisWings);
	// our wings: follow the camera (1st / 3rd person) and a pack the game attached late (cheap, nothing loads twice)
	PTPlayerModel::SyncWings(GetPlayer(), Wings, Hidden);
	if (World->GetNetMode() == NM_Standalone) return;
	// ours to the others (only when it changed; again once the way to the server is there)
	const int8 Model = (int8)FMath::Clamp(Settings.IrisPlayerModel, -1, PTPlayerModel::NumModels - 1);
	const int32 Key = (Model + 1) | (Settings.bIrisPioneerMask ? 0x10 : 0) | (Hidden << 5) | (Wings << 8);
	if (Key != SharedLookKey)
	{
		bool bSent = false;
		if (IsJoinedClient())
		{
			if (UPTRemoteCallObject* Rco = GetServerRco()) { Rco->Server_SetLook(Model, Settings.bIrisPioneerMask, Hidden, Wings); bSent = true; }
		}
		else if (APTServerState* State = GetServerState())
		{
			APlayerController* PC = GetLocalPC();
			if (PC && PC->PlayerState) { State->SetLook(PC->PlayerState, Model, Settings.bIrisPioneerMask, Hidden, Wings); bSent = true; }
		}
		if (bSent) SharedLookKey = Key;
	}
	// theirs onto their characters
	PTPlayerModel::ApplyRemote(World, GetServerState());
}
