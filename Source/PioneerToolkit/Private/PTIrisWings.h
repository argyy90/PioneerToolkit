// Iris wings (Iris panel, 2.0.0): angel or devil wings on the pioneer's back while a jetpack or hoverpack is equipped.
// Static meshes by Astra (Content/PlayerModel/Wings), attached to the 3P body's "backpack" bone; the original 3P pack
// is hidden meanwhile. Only the look: the pack actor, its 1P parts, fuel, power and flying stay untouched.
// One FState per character (local player and every remote look), game thread only, no RPCs in here.
#pragma once

#include "CoreMinimal.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "FGCharacterPlayer.h"
#include "Equipment/FGHoverPack.h"
#include "Equipment/FGJetPack.h"
#include "FGPhotoModeComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "PTLog.h"

namespace PTIrisWings
{
	/** saved as a number (irisWings) and sent in multiplayer: new styles go at the end */
	enum class EStyle : uint8 { Off = 0, Angel = 1, Devil = 2, Vector = 3, Prism = 4 };
	constexpr int32 NumStyles = 5;

	inline EStyle ToStyle(int32 Value) { return Value > 0 && Value < NumStyles ? (EStyle)Value : EStyle::Off; }
	/** a saved / received value that is not a known style is "off" */
	inline uint8 Clamp(int32 Value) { return (uint8)ToStyle(Value); }

	inline const TCHAR* MeshPath(EStyle Style)
	{
		switch (Style)
		{
		case EStyle::Angel: return TEXT("/PioneerToolkit/PlayerModel/Wings/SM_Iris_Angel.SM_Iris_Angel");
		case EStyle::Devil: return TEXT("/PioneerToolkit/PlayerModel/Wings/SM_Iris_Devil.SM_Iris_Devil");
		case EStyle::Vector: return TEXT("/PioneerToolkit/PlayerModel/Wings/SM_Iris_Vector.SM_Iris_Vector");
		case EStyle::Prism: return TEXT("/PioneerToolkit/PlayerModel/Wings/SM_Iris_Prism.SM_Iris_Prism");
		default: return nullptr;
		}
	}

	/** the pack's own third-person mesh (not the 1P one, not the exhaust effects) */
	inline USkeletalMeshComponent* FindPack3P(AActor* Gear, bool bJet)
	{
		const FName Original(bJet ? TEXT("SK_Jetpack_01") : TEXT("SK_3pHoverPack_01"));
		TInlineComponentArray<USkeletalMeshComponent*> Parts(Gear);
		USkeletalMeshComponent* ByName = nullptr;
		USkeletalMeshComponent* Only = nullptr;
		int32 Candidates = 0;
		for (USkeletalMeshComponent* Part : Parts)
		{
			if (!IsValid(Part) || !Part->IsRegistered()) continue;
			const USkeletalMesh* Asset = Part->GetSkeletalMeshAsset();
			if (Asset && Asset->GetFName() == Original) return Part;
			// seen in the log (18.12.2026): hoverpack "Hoverpack_1P" + "Hoverpack_3P", jetpack only "Jetpack_skl"
			const FString Name = Part->GetName();
			if (Name.Contains(TEXT("3P"))) ByName = Part;
			else if (!Name.Contains(TEXT("1P"))) { Only = Part; ++Candidates; }
		}
		if (ByName) return ByName;
		return Candidates == 1 ? Only : nullptr;
	}

	struct FState
	{
		TWeakObjectPtr<UStaticMeshComponent> Wings;
		/** the pack mesh we hid (only ours is shown again) */
		TWeakObjectPtr<USkeletalMeshComponent> HiddenPack;
		/** the character last synced: in photo mode (decoupled camera) the controller has another pawn, the wings stay on it */
		TWeakObjectPtr<AFGCharacterPlayer> Character;
		EStyle Current = EStyle::Off;

		void Restore()
		{
			if (USkeletalMeshComponent* C = HiddenPack.Get()) C->SetHiddenInGame(false, false);
			HiddenPack.Reset();
		}

		void Clear()
		{
			Restore();
			if (UStaticMeshComponent* C = Wings.Get()) C->DestroyComponent();
			Wings.Reset();
			Current = EStyle::Off;
		}

		/** the world ends: the character goes with it, only the bookkeeping is cleared */
		void Forget()
		{
			Wings.Reset();
			HiddenPack.Reset();
			Character.Reset();
			Current = EStyle::Off;
		}

		bool IsActive() const { return Wings.IsValid() || HiddenPack.IsValid(); }

		/** after the normal look pass's ShowEquipment and before its HideSlot calls: "hide jetpack / hoverpack" wins */
		void Sync(AFGCharacterPlayer* Player, EStyle Style, bool bHideBack)
		{
			static const FName Socket(TEXT("backpack"));
			if (IsValid(Player)) Character = Player;
			UWorld* World = IsValid(Player) ? Player->GetWorld() : nullptr;
			if (!World || World->GetNetMode() == NM_DedicatedServer || bHideBack || Style == EStyle::Off)
			{
				if (IsActive()) Clear();
				return;
			}
			USkeletalMeshComponent* Body = Player->GetMesh3P();
			AFGEquipment* Gear = Player->GetEquipmentInSlot(EEquipmentSlot::ES_BACK);
			const bool bJet = IsValid(Gear) && Gear->IsA<AFGJetPack>();
			if (!IsValid(Body) || !Body->IsRegistered() || Body->GetBoneIndex(Socket) == INDEX_NONE ||
				!IsValid(Gear) || !Gear->IsEquipped() || !(bJet || Gear->IsA<AFGHoverPack>()))
			{
				if (IsActive()) Clear();
				return;
			}
			USkeletalMeshComponent* Pack = FindPack3P(Gear, bJet);
			if (!Pack)
			{
				// not registered yet (the equipment attaches its meshes a little later): the next check tries again
				if (IsActive()) Clear();
				return;
			}
			UStaticMeshComponent* C = Wings.Get();
			if (C && (C->GetAttachParent() != Body || C->GetOwner() != Player || !C->IsRegistered()))
			{
				Clear(); // respawn or another body mesh
				C = nullptr;
			}
			if (!C || Current != Style || !C->GetStaticMesh())
			{
				const TCHAR* Path = MeshPath(Style);
				UStaticMesh* Asset = LoadObject<UStaticMesh>(nullptr, Path);
				if (!Asset)
				{
					UE_LOG(LogPioneerToolkit, Warning, TEXT("Iris wings: %s not found (not cooked?)"), Path);
					Clear();
					return;
				}
				if (!C)
				{
					C = NewObject<UStaticMeshComponent>(Player, NAME_None, RF_Transient);
					C->SetMobility(EComponentMobility::Movable);
					C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					C->SetGenerateOverlapEvents(false);
					C->SetCanEverAffectNavigation(false);
					C->SetIsReplicated(false);
					C->SetupAttachment(Body, Socket);
					C->SetRelativeTransform(FTransform::Identity);
					C->SetStaticMesh(Asset);
					C->RegisterComponent();
					Wings = C;
				}
				else C->SetStaticMesh(Asset);
				if (!C->IsRegistered() || C->GetStaticMesh() != Asset || C->GetAttachParent() != Body || C->GetAttachSocketName() != Socket)
				{
					Clear();
					return;
				}
				Current = Style;
				UE_LOG(LogPioneerToolkit, Log, TEXT("Iris wings: %s on %s (pack mesh %s hidden)"), *Asset->GetName(),
					*GetNameSafe(Player->GetPlayerState()), *Pack->GetName());
			}
			// first person: our own body is not seen, the wings neither. Photo mode shows the body (camera mode stays 1st person)
			const APlayerController* PC = Cast<APlayerController>(Player->GetController());
			const UFGPhotoModeComponent* Photo = PC ? UFGPhotoModeComponent::GetUFGPhotoModeComponent(PC) : nullptr;
			const bool bFirst = Player->IsLocallyControlled() && Player->GetCameraMode() == ECameraMode::ECM_FirstPerson
				&& !(Photo && Photo->GetIsPhotoModeOn());
			const bool bHide = bFirst || Body->bHiddenInGame || !Body->IsVisible();
			if (C->bHiddenInGame != bHide) C->SetHiddenInGame(bHide, false);
			if (HiddenPack.Get() != Pack) Restore();
			if (!Pack->bHiddenInGame)
			{
				Pack->SetHiddenInGame(true, false);
				HiddenPack = Pack;
			}
		}
	};
}
