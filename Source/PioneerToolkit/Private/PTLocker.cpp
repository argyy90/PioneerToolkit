// Locker ("Customize Pioneer", the game's BPW_CharCustomizer): "Player model" and "Wings" sections above the helmets,
// and the choice on the locker's preview pioneer. The game has no body category, so each section is our own Slate widget
// (SPTLockerSection) in a UNativeWidgetHost, put into the game's panel right before its helmet section by UPTLockerWatcher.
// The watcher lives while the window is open (hook on UFGInteractWidget::NativeConstruct / NativeDestruct,
// FPTGameAccess::InstallLockerWindowHook). A click sets irisPlayerModel / irisWings (the same settings as the Iris page),
// so nothing new is saved. The preview pioneer is the locker's own skeletal mesh "PlayerMesh" (Build_Locker_MK1, with
// "Helmet", "BuildGun", "TrinketChain", "TrinketMesh" on it); it gets its own mesh back when the window closes.
// Tile pictures: models and wings are photographed once per world (SceneCapture far above the player, like the Lizard Doggo).
#include "PTLocker.h"
#include "PTLockerWatcher.h"
#include "PTPlayerModel.h"
#include "PTIrisWings.h"
#include "PTSubsystem.h"
#include "PTLog.h"
#include "UI/PTStyle.h"

#include "Animation/AnimSequenceBase.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Blueprint/WidgetTree.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/Button.h"
#include "Components/NativeWidgetHost.h"
#include "Components/PanelWidget.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FGCustomizationLocker.h"
#include "FGPlayerState.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "Resources/FGItemDescriptor.h"
#include "TextureResource.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UnrealType.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "PioneerToolkit"

// ---------------------------------------------------------------- tile pictures

namespace
{
	constexpr int32 IconCaptureRes = 256; // rendered, then halved (smooth edges)
	constexpr int32 IconRes = IconCaptureRes / 2;
	/** seconds the models get to stream their textures before the pictures are taken */
	constexpr double IconStreamWait = 1.5;
	const TCHAR* IdleAnimPath = TEXT("/Game/FactoryGame/Character/Player/Animation/ThirdPerson/Idle_01.Idle_01");

	float IconToneMap(float V)
	{
		// soft shoulder above 0.8 instead of hard clipping (as SPTDoggo)
		if (V <= 0.8f) return FMath::Max(V, 0.f);
		return 0.8f + 0.2f * (1.f - FMath::Exp(-(V - 0.8f) / 0.2f));
	}

	struct FIconBake
	{
		enum class EState : uint8 { Idle, Streaming, Done };
		EState State = EState::Idle;
		TWeakObjectPtr<UWorld> World;
		TWeakObjectPtr<AActor> Rig;
		TStrongObjectPtr<UTextureRenderTarget2D> Target;
		TWeakObjectPtr<USceneCaptureComponent2D> Capture;
		TWeakObjectPtr<UPointLightComponent> KeyLight, FillLight;
		/** one per model, all at the same spot; only the one being photographed is in the capture's list */
		TWeakObjectPtr<USkeletalMeshComponent> Meshes[PTPlayerModel::NumModels];
		TStrongObjectPtr<UTexture2D> Icons[PTPlayerModel::NumModels];
		/** the wings (PTIrisWings.h), index = style, 0 (off) stays empty */
		TWeakObjectPtr<UStaticMeshComponent> WingMeshes[PTIrisWings::NumStyles];
		TStrongObjectPtr<UTexture2D> WingIcons[PTIrisWings::NumStyles];
		double StartTime = 0.0;
		FTSTicker::FDelegateHandle Ticker;

		void Start(UWorld* InWorld);
		bool Tick(float Delta);
		void Shoot(int32 Model);
		void ShootWings(int32 Style);
		/** the capture's picture as a tile image (cut to the covered pixels' brightness); null when it came out empty */
		UTexture2D* ReadPicture(const TCHAR* What, int32 Index);
		void PlaceLights(const FVector& Center, const FVector& View);
		void CleanUp();
		void Reset();
	};
	FIconBake GBake;

	void FIconBake::Start(UWorld* InWorld)
	{
		if (!InWorld || !InWorld->Scene || State != EState::Idle) return;
		State = EState::Done; // tried once per world, also when something below fails
		World = InWorld;

		FVector Base = FVector::ZeroVector;
		if (APlayerController* PC = InWorld->GetFirstPlayerController())
			if (PC->PlayerCameraManager) Base = PC->PlayerCameraManager->GetCameraLocation();
		Base.Z += 100000.f; // far above the player: nothing else around, and the models are only visible to the capture anyway

		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AActor* Actor = InWorld->SpawnActor<AActor>(AActor::StaticClass(), FTransform(Base), Params);
		if (!Actor) return;
		Rig = Actor;
		USceneComponent* Root = NewObject<USceneComponent>(Actor, TEXT("LockerIconRoot"));
		Actor->SetRootComponent(Root);
		Root->RegisterComponent();
		Root->SetWorldLocation(Base);

		UAnimSequenceBase* Idle = LoadObject<UAnimSequenceBase>(nullptr, IdleAnimPath);
		int32 Count = 0;
		for (int32 Model = 0; Model < PTPlayerModel::NumModels; ++Model)
		{
			USkeletalMesh* Asset = PTPlayerModel::LoadModelMesh(Model);
			if (!Asset) continue;
			USkeletalMeshComponent* Mesh = NewObject<USkeletalMeshComponent>(Actor);
			Mesh->SetupAttachment(Root);
			Mesh->SetSkeletalMeshAsset(Asset);
			Mesh->bVisibleInSceneCaptureOnly = true;
			Mesh->SetCastShadow(false);
			Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Mesh->SetLightingChannels(false, false, true); // only our own lights, not the sun
			Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
			Mesh->bEnableUpdateRateOptimizations = false;
			Mesh->RegisterComponent();
			Mesh->SetForcedLOD(1); // best detail
			if (Idle)
			{
				// standing, arms down (the reference pose holds the arms out to the sides)
				Mesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
				Mesh->SetAnimation(Idle);
				Mesh->SetPlayRate(0.f);
				Mesh->SetPosition(0.f, false);
			}
			Mesh->PrestreamTextures(10.f, true);
			Mesh->SetTextureForceResidentFlag(true);
			Meshes[Model] = Mesh;
			++Count;
		}
		for (int32 Style = 1; Style < PTIrisWings::NumStyles; ++Style)
		{
			const TCHAR* Path = PTIrisWings::MeshPath(PTIrisWings::ToStyle(Style));
			UStaticMesh* Asset = Path ? LoadObject<UStaticMesh>(nullptr, Path) : nullptr;
			if (!Asset) continue;
			UStaticMeshComponent* Wing = NewObject<UStaticMeshComponent>(Actor);
			Wing->SetupAttachment(Root);
			Wing->SetStaticMesh(Asset);
			Wing->bVisibleInSceneCaptureOnly = true;
			Wing->SetCastShadow(false);
			Wing->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Wing->SetLightingChannels(false, false, true);
			Wing->RegisterComponent();
			Wing->PrestreamTextures(10.f, true);
			Wing->SetTextureForceResidentFlag(true);
			WingMeshes[Style] = Wing;
			++Count;
		}
		if (Count == 0)
		{
			UE_LOG(LogPioneerToolkit, Warning, TEXT("Locker: no player models or wings found, the sections show names only"));
			CleanUp();
			return;
		}

		for (int32 i = 0; i < 2; ++i)
		{
			UPointLightComponent* Light = NewObject<UPointLightComponent>(Actor);
			Light->SetupAttachment(Root);
			Light->LightingChannels.bChannel0 = false;
			Light->LightingChannels.bChannel2 = true;
			Light->SetCastShadows(false);
			Light->AttenuationRadius = 2000.f;
			Light->Intensity = i == 0 ? 8000.f : 3000.f;
			Light->RegisterComponent();
			(i == 0 ? KeyLight : FillLight) = Light;
		}

		UTextureRenderTarget2D* RT = NewObject<UTextureRenderTarget2D>();
		RT->RenderTargetFormat = RTF_RGBA16f;
		RT->ClearColor = FLinearColor::Transparent;
		RT->bAutoGenerateMips = false;
		RT->InitAutoFormat(IconCaptureRes, IconCaptureRes);
		RT->UpdateResourceImmediate(true);
		Target.Reset(RT);

		USceneCaptureComponent2D* Cap = NewObject<USceneCaptureComponent2D>(Actor, TEXT("LockerIconCapture"));
		Cap->SetupAttachment(Root);
		Cap->TextureTarget = RT;
		Cap->CaptureSource = ESceneCaptureSource::SCS_SceneColorHDR; // color + (inverse) opacity in alpha
		Cap->ProjectionType = ECameraProjectionMode::Orthographic;
		Cap->OrthoWidth = 80.f;
		Cap->bCaptureEveryFrame = false;
		Cap->bCaptureOnMovement = false;
		Cap->bAlwaysPersistRenderingState = true;
		Cap->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
		Cap->ShowFlags.SetFog(false);
		Cap->ShowFlags.SetVolumetricFog(false);
		Cap->ShowFlags.SetAtmosphere(false);
		Cap->ShowFlags.SetCloud(false);
		Cap->ShowFlags.SetSkyLighting(false);
		Cap->ShowFlags.SetDirectionalLights(false);
		Cap->ShowFlags.SetDynamicShadows(false);
		Cap->ShowFlags.SetAmbientOcclusion(false);
		Cap->ShowFlags.SetScreenSpaceReflections(false);
		Cap->ShowFlags.SetMotionBlur(false);
		Cap->ShowFlags.SetTemporalAA(false);
		Cap->ShowFlags.SetAntiAliasing(false);
		Cap->ShowFlags.SetBloom(false);
		Cap->ShowFlags.SetEyeAdaptation(false);
		FPostProcessSettings& PP = Cap->PostProcessSettings;
		PP.bOverride_AutoExposureMethod = true;
		PP.AutoExposureMethod = EAutoExposureMethod::AEM_Manual;
		PP.bOverride_AutoExposureBias = true;
		PP.AutoExposureBias = 0.f;
		PP.bOverride_DynamicGlobalIlluminationMethod = true;
		PP.DynamicGlobalIlluminationMethod = EDynamicGlobalIlluminationMethod::None;
		PP.bOverride_ReflectionMethod = true;
		PP.ReflectionMethod = EReflectionMethod::None;
		Cap->PostProcessBlendWeight = 1.f;
		Cap->RegisterComponent();
		Capture = Cap;

		State = EState::Streaming;
		StartTime = FPlatformTime::Seconds();
		Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float Delta) { return GBake.Tick(Delta); }), 0.1f);
	}

	bool FIconBake::Tick(float)
	{
		if (State != EState::Streaming || !World.IsValid() || !Rig.IsValid())
		{
			Ticker.Reset(); // returning false removes it
			CleanUp();
			State = EState::Done;
			return false;
		}
		if (FPlatformTime::Seconds() - StartTime < IconStreamWait) return true;
		int32 Taken = 0;
		for (int32 Model = 0; Model < PTPlayerModel::NumModels; ++Model)
		{
			Shoot(Model);
			if (Icons[Model].IsValid()) ++Taken;
		}
		int32 WingsTaken = 0;
		for (int32 Style = 1; Style < PTIrisWings::NumStyles; ++Style)
		{
			ShootWings(Style);
			if (WingIcons[Style].IsValid()) ++WingsTaken;
		}
		UE_LOG(LogPioneerToolkit, Log, TEXT("Locker: %d model and %d wing picture(s) taken"), Taken, WingsTaken);
		Ticker.Reset();
		CleanUp();
		State = EState::Done;
		return false;
	}

	void FIconBake::Shoot(int32 Model)
	{
		USkeletalMeshComponent* Mesh = Meshes[Model].Get();
		USceneCaptureComponent2D* Cap = Capture.Get();
		if (!Mesh || !Cap || !Target.IsValid()) return;

		Mesh->TickAnimation(0.f, false);
		Mesh->RefreshBoneTransforms(); // no tick function needed: evaluated right here
		Mesh->UpdateBounds();
		const FBoxSphereBounds Bounds = Mesh->Bounds;
		const float Top = float(Bounds.Origin.Z + Bounds.BoxExtent.Z);
		const float Height = float(Bounds.BoxExtent.Z * 2.0);

		// head (bust picture) and which way the model looks (foot -> toe); fallback: +Y, the usual import direction
		FVector Head(Bounds.Origin.X, Bounds.Origin.Y, Top - Height * 0.12f);
		FVector Foot = FVector::ZeroVector, Toe = FVector::ZeroVector;
		bool bHead = false, bFoot = false, bToe = false;
		for (int32 i = 0; i < Mesh->GetNumBones(); ++i)
		{
			const FName Bone = Mesh->GetBoneName(i);
			const FString Name = Bone.ToString().ToLower();
			if (!bHead && (Name == TEXT("head") || (Name.Contains(TEXT("head")) && !Name.Contains(TEXT("end")))))
			{
				Head = Mesh->GetBoneLocation(Bone, EBoneSpaces::WorldSpace);
				bHead = Name == TEXT("head"); // an exact "head" wins over e.g. "head_01"
			}
			else if (!bToe && (Name.Contains(TEXT("ball")) || Name.Contains(TEXT("toe"))))
			{
				Toe = Mesh->GetBoneLocation(Bone, EBoneSpaces::WorldSpace);
				bToe = true;
			}
			else if (!bFoot && Name.Contains(TEXT("foot")))
			{
				Foot = Mesh->GetBoneLocation(Bone, EBoneSpaces::WorldSpace);
				bFoot = true;
			}
		}
		FVector Forward(0.f, 1.f, 0.f);
		if (bFoot && bToe)
		{
			FVector Dir = Toe - Foot;
			Dir.Z = 0.f;
			if (Dir.Size() > 2.f) Forward = Dir.GetSafeNormal();
		}
		// a little from the side, like the game's helmet pictures
		const FVector View = Forward.RotateAngleAxis(20.f, FVector::UpVector);

		// head and shoulders: about three head heights, the head in the upper part of the square
		const float HeadToTop = FMath::Max(Top - float(Head.Z), Height * 0.06f);
		const float Size = FMath::Clamp(HeadToTop * 3.f, Height * 0.2f, Height);
		const FVector Center(Head.X, Head.Y, Top - Size * 0.45f);
		Cap->OrthoWidth = Size;
		Cap->SetWorldLocationAndRotation(Center + View * 400.f, (-View).Rotation());
		PlaceLights(Center, View);
		Cap->ClearShowOnlyComponents();
		Cap->ShowOnlyComponent(Mesh);
		Cap->CaptureScene();

		Icons[Model].Reset(ReadPicture(TEXT("model"), Model));
	}

	void FIconBake::PlaceLights(const FVector& Center, const FVector& View)
	{
		const FVector Right = FVector::CrossProduct(FVector::UpVector, View).GetSafeNormal();
		if (UPointLightComponent* Key = KeyLight.Get()) Key->SetWorldLocation(Center + View * 200.f + Right * 120.f + FVector(0.f, 0.f, 100.f));
		if (UPointLightComponent* Fill = FillLight.Get()) Fill->SetWorldLocation(Center + View * 200.f - Right * 160.f);
	}

	void FIconBake::ShootWings(int32 Style)
	{
		UStaticMeshComponent* Wing = WingMeshes[Style].Get();
		USceneCaptureComponent2D* Cap = Capture.Get();
		if (!Wing || !Cap || !Target.IsValid()) return;
		Wing->UpdateBounds();
		const FBoxSphereBounds Bounds = Wing->Bounds;
		const FVector Ext = Bounds.BoxExtent;
		// wings are flat: looked at along their thinnest side they show their whole spread
		FVector View(0.f, 1.f, 0.f);
		double Size = FMath::Max(Ext.X, Ext.Z);
		if (Ext.X <= Ext.Y && Ext.X <= Ext.Z) { View = FVector(1.f, 0.f, 0.f); Size = FMath::Max(Ext.Y, Ext.Z); }
		else if (Ext.Z < Ext.X && Ext.Z < Ext.Y) { View = FVector(0.f, 0.f, 1.f); Size = FMath::Max(Ext.X, Ext.Y); }
		View = (View + FVector(0.f, 0.f, 0.15f)).GetSafeNormal(); // a little from above
		const FVector Center = Bounds.Origin;
		Cap->OrthoWidth = float(FMath::Max(Size * 2.2, 10.0));
		Cap->SetWorldLocationAndRotation(Center + View * (Bounds.SphereRadius + 300.f), (-View).Rotation());
		PlaceLights(Center, View);
		Cap->ClearShowOnlyComponents();
		Cap->ShowOnlyComponent(Wing);
		Cap->CaptureScene();
		WingIcons[Style].Reset(ReadPicture(TEXT("wings"), Style));
	}

	UTexture2D* FIconBake::ReadPicture(const TCHAR* What, int32 Index)
	{
		TArray<FFloat16Color> Pixels;
		FTextureRenderTargetResource* Res = Target->GameThread_GetRenderTargetResource();
		if (!Res || !Res->ReadFloat16Pixels(Pixels) || Pixels.Num() != IconCaptureRes * IconCaptureRes) return nullptr;

		// SceneColorHDR keeps "inverse opacity" in alpha: an empty corner tells which way round it is
		const bool bInverse = Pixels[0].A.GetFloat() > 0.5f;
		TArray<FLinearColor> Img;
		Img.SetNumUninitialized(IconRes * IconRes);
		TArray<float> Lum;
		for (int32 Y = 0; Y < IconRes; ++Y)
		{
			for (int32 X = 0; X < IconRes; ++X)
			{
				FLinearColor Sum(0.f, 0.f, 0.f, 0.f);
				for (int32 SY = 0; SY < 2; ++SY)
				{
					for (int32 SX = 0; SX < 2; ++SX)
					{
						const FLinearColor P = Pixels[(Y * 2 + SY) * IconCaptureRes + X * 2 + SX].GetFloats();
						const float Cover = FMath::Clamp(bInverse ? 1.f - P.A : P.A, 0.f, 1.f);
						Sum.R += P.R * Cover; Sum.G += P.G * Cover; Sum.B += P.B * Cover; Sum.A += Cover;
					}
				}
				const float Inv = Sum.A > 0.f ? 1.f / Sum.A : 0.f;
				const FLinearColor C(Sum.R * Inv, Sum.G * Inv, Sum.B * Inv, Sum.A * 0.25f);
				Img[Y * IconRes + X] = C;
				if (C.A > 0.5f && ((X + Y) % 3) == 0) Lum.Add(C.GetLuminance());
			}
		}
		if (Lum.Num() < 30)
		{
			UE_LOG(LogPioneerToolkit, Warning, TEXT("Locker: the picture of %s %d came out empty"), What, Index);
			return nullptr;
		}
		Lum.Sort();
		const float Bright = FMath::Max(Lum[FMath::Clamp(int32(Lum.Num() * 0.95f), 0, Lum.Num() - 1)], 1e-5f);
		const float Gain = 0.85f / Bright; // the same brightness for every picture, whatever the lights did

		TArray<FColor> Out;
		Out.SetNumUninitialized(IconRes * IconRes);
		for (int32 i = 0; i < Img.Num(); ++i)
		{
			const FLinearColor& C = Img[i];
			const FLinearColor Mapped(IconToneMap(C.R * Gain), IconToneMap(C.G * Gain), IconToneMap(C.B * Gain), FMath::Clamp(C.A, 0.f, 1.f));
			Out[i] = Mapped.ToFColor(true);
		}
		UTexture2D* Tex = UTexture2D::CreateTransient(IconRes, IconRes, PF_B8G8R8A8);
		if (!Tex) return nullptr;
		Tex->SRGB = true;
		Tex->Filter = TF_Bilinear;
		Tex->LODGroup = TEXTUREGROUP_UI;
		FTexture2DMipMap& Mip = Tex->GetPlatformData()->Mips[0];
		void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
		FMemory::Memcpy(Data, Out.GetData(), Out.Num() * sizeof(FColor));
		Mip.BulkData.Unlock();
		Tex->UpdateResource();
		return Tex;
	}

	void FIconBake::CleanUp()
	{
		if (Ticker.IsValid())
		{
			FTSTicker::GetCoreTicker().RemoveTicker(Ticker);
			Ticker.Reset();
		}
		if (AActor* Actor = Rig.Get()) Actor->Destroy();
		Rig.Reset();
		Capture.Reset();
		KeyLight.Reset();
		FillLight.Reset();
		for (TWeakObjectPtr<USkeletalMeshComponent>& Mesh : Meshes) Mesh.Reset();
		for (TWeakObjectPtr<UStaticMeshComponent>& Wing : WingMeshes) Wing.Reset();
		Target.Reset();
	}

	void FIconBake::Reset()
	{
		if (Ticker.IsValid())
		{
			FTSTicker::GetCoreTicker().RemoveTicker(Ticker);
			Ticker.Reset();
		}
		// the world ends: the rig goes with it
		Rig.Reset();
		Capture.Reset();
		KeyLight.Reset();
		FillLight.Reset();
		for (TWeakObjectPtr<USkeletalMeshComponent>& Mesh : Meshes) Mesh.Reset();
		for (TWeakObjectPtr<UStaticMeshComponent>& Wing : WingMeshes) Wing.Reset();
		Target.Reset();
		for (TStrongObjectPtr<UTexture2D>& Icon : Icons) Icon.Reset();
		for (TStrongObjectPtr<UTexture2D>& Icon : WingIcons) Icon.Reset();
		World.Reset();
		State = EState::Idle;
	}
}

void PTLocker::RequestIcons(UWorld* World)
{
	if (GBake.State != FIconBake::EState::Idle && GBake.World.Get() != World) GBake.Reset(); // another world
	GBake.Start(World);
}

UTexture2D* PTLocker::GetWingIcon(int32 Style)
{
	return Style > 0 && Style < PTIrisWings::NumStyles ? GBake.WingIcons[Style].Get() : nullptr;
}

UTexture2D* PTLocker::GetIcon(int32 Model)
{
	return Model >= 0 && Model < PTPlayerModel::NumModels ? GBake.Icons[Model].Get() : nullptr;
}

// ---------------------------------------------------------------- the locker's preview pioneer

namespace
{
	struct FPreview
	{
		TWeakObjectPtr<USkeletalMeshComponent> Mesh;
		/** the game's mesh, materials and animation, put back when the pioneer comes back */
		TStrongObjectPtr<USkeletalMesh> Original;
		TArray<TStrongObjectPtr<UMaterialInterface>> Overrides;
		TWeakObjectPtr<UAnimationAsset> Anim;
		int32 ModelOn = -1;
		/** the locker's helmet while an Iris model stands there (she brings her own head); the trinket hangs on the build gun and stays */
		TArray<TWeakObjectPtr<UPrimitiveComponent>> Hidden;
		/** the chosen wings on the preview's back (also without a jetpack / hoverpack: the locker shows the choice) */
		TWeakObjectPtr<UStaticMeshComponent> Wings;
		int32 WingsOn = 0;
		bool bLoggedMissing = false;
	};
	FPreview GPreview;

	USkeletalMeshComponent* FindPreviewMesh(AActor* Locker)
	{
		TInlineComponentArray<USkeletalMeshComponent*> Meshes(Locker);
		for (USkeletalMeshComponent* Mesh : Meshes) if (Mesh && Mesh->GetFName() == TEXT("PlayerMesh")) return Mesh;
		for (USkeletalMeshComponent* Mesh : Meshes)
			if (Mesh && Mesh->GetSkeletalMeshAsset() && Mesh->GetSkeletalMeshAsset()->GetName().Contains(TEXT("Pioneer"))) return Mesh;
		return nullptr;
	}

	bool IsModelMesh(const USkeletalMesh* Asset)
	{
		if (!Asset) return false;
		for (int32 Model = 0; Model < PTPlayerModel::NumModels; ++Model) if (PTPlayerModel::LoadModelMesh(Model) == Asset) return true;
		return false;
	}

	/** the locker plays one animation on its pioneer (and emotes on top); a new mesh must not stand in the reference pose */
	void KeepAnimation(USkeletalMeshComponent* Mesh)
	{
		if (Mesh->GetAnimationMode() != EAnimationMode::AnimationSingleNode || !GPreview.Anim.IsValid()) return;
		UAnimSingleNodeInstance* Instance = Mesh->GetSingleNodeInstance();
		if (!Instance || !Instance->GetAnimationAsset()) Mesh->PlayAnimation(GPreview.Anim.Get(), true);
	}

	void ShowParts()
	{
		for (const TWeakObjectPtr<UPrimitiveComponent>& Part : GPreview.Hidden) if (Part.IsValid()) Part->SetHiddenInGame(false);
		GPreview.Hidden.Reset();
	}

	/** the helmet of the preview pioneer; again every frame, the locker shows it again when one is picked */
	void HideParts(AActor* Locker)
	{
		TInlineComponentArray<UPrimitiveComponent*> Parts(Locker);
		for (UPrimitiveComponent* Part : Parts)
		{
			if (!Part || Part->bHiddenInGame) continue;
			const FString Name = Part->GetName();
			if (!Name.Contains(TEXT("Helmet"))) continue;
			Part->SetHiddenInGame(true);
			GPreview.Hidden.AddUnique(Part);
		}
	}

	void RemoveWings()
	{
		if (UStaticMeshComponent* C = GPreview.Wings.Get()) C->DestroyComponent();
		GPreview.Wings.Reset();
		GPreview.WingsOn = 0;
	}

	void SyncWings(USkeletalMeshComponent* Mesh, int32 Style)
	{
		static const FName Socket(TEXT("backpack"));
		const TCHAR* Path = PTIrisWings::MeshPath(PTIrisWings::ToStyle(Style));
		if (!Path || Mesh->GetBoneIndex(Socket) == INDEX_NONE)
		{
			if (GPreview.Wings.IsValid()) RemoveWings();
			return;
		}
		UStaticMeshComponent* C = GPreview.Wings.Get();
		if (C && C->GetAttachParent() == Mesh && GPreview.WingsOn == Style) return;
		UStaticMesh* Asset = LoadObject<UStaticMesh>(nullptr, Path);
		if (!Asset) { RemoveWings(); return; }
		if (!C || C->GetAttachParent() != Mesh)
		{
			RemoveWings();
			C = NewObject<UStaticMeshComponent>(Mesh->GetOwner(), NAME_None, RF_Transient);
			C->SetMobility(EComponentMobility::Movable);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetGenerateOverlapEvents(false);
			C->SetCanEverAffectNavigation(false);
			C->SetupAttachment(Mesh, Socket);
			C->SetRelativeTransform(FTransform::Identity);
			C->SetStaticMesh(Asset);
			C->RegisterComponent();
			GPreview.Wings = C;
		}
		else C->SetStaticMesh(Asset);
		GPreview.WingsOn = Style;
	}

	void UndoSwap()
	{
		if (USkeletalMeshComponent* Mesh = GPreview.Mesh.Get(); Mesh && GPreview.ModelOn >= 0 && GPreview.Original.IsValid())
		{
			Mesh->SetSkeletalMeshAsset(GPreview.Original.Get());
			Mesh->EmptyOverrideMaterials();
			for (int32 Index = 0; Index < GPreview.Overrides.Num(); ++Index)
				if (GPreview.Overrides[Index].IsValid()) Mesh->SetMaterial(Index, GPreview.Overrides[Index].Get());
			KeepAnimation(Mesh);
		}
		GPreview.Original.Reset();
		GPreview.Overrides.Reset();
		GPreview.ModelOn = -1;
	}
}

void PTLocker::SyncPreview(AActor* Locker, int32 Model, bool bPioneerMask, int32 Wings)
{
	if (!Locker) return;
	USkeletalMeshComponent* Mesh = GPreview.Mesh.Get();
	if (!Mesh || Mesh->GetOwner() != Locker)
	{
		RestorePreview(); // another locker
		Mesh = FindPreviewMesh(Locker);
		if (!Mesh)
		{
			if (!GPreview.bLoggedMissing)
			{
				GPreview.bLoggedMissing = true;
				UE_LOG(LogPioneerToolkit, Warning, TEXT("Locker: preview pioneer not found in %s, the preview stays as it is"), *Locker->GetClass()->GetName());
			}
			return;
		}
		GPreview.Mesh = Mesh;
		UE_LOG(LogPioneerToolkit, Log, TEXT("Locker: preview pioneer %s (%s, mode %d)"), *Mesh->GetName(), *GetNameSafe(Mesh->GetSkeletalMeshAsset()), int32(Mesh->GetAnimationMode()));
	}

	SyncWings(Mesh, Wings); // with or without Iris, like in the game
	USkeletalMesh* Want = Model >= 0 ? PTPlayerModel::LoadModelMesh(Model) : nullptr;
	if (!Want)
	{
		if (GPreview.ModelOn >= 0) UndoSwap();
		if (GPreview.Hidden.Num() > 0) ShowParts();
		return;
	}

	USkeletalMesh* Current = Mesh->GetSkeletalMeshAsset();
	if (Current != Want)
	{
		if (!IsModelMesh(Current))
		{
			// the game's own pioneer stands there (first time, or the locker put it back): remember it
			GPreview.Original.Reset(Current);
			GPreview.Overrides.Reset();
			for (const auto& Material : Mesh->OverrideMaterials) GPreview.Overrides.Emplace(Material.Get());
			if (UAnimSingleNodeInstance* Instance = Mesh->GetSingleNodeInstance()) GPreview.Anim = Instance->GetAnimationAsset();
		}
		Mesh->SetSkeletalMeshAsset(Want);
		Mesh->EmptyOverrideMaterials();
		KeepAnimation(Mesh);
		GPreview.ModelOn = Model;
	}
	else if (Mesh->OverrideMaterials.Num() > 0)
	{
		// the locker colored its pioneer again (color change) on Iris' slots: those are not hers. The pioneer's own
		// materials were kept when she came on and come back with him.
		Mesh->EmptyOverrideMaterials();
	}

	if (!bPioneerMask) HideParts(Locker);
	else if (GPreview.Hidden.Num() > 0) ShowParts();
}

void PTLocker::RestorePreview()
{
	RemoveWings();
	UndoSwap();
	ShowParts();
	GPreview.Mesh.Reset();
	GPreview.Anim.Reset();
}

void PTLocker::Stop()
{
	// the world ends: the locker and its components go with it, only our bookkeeping is cleared
	GPreview.Mesh.Reset();
	GPreview.Original.Reset();
	GPreview.Overrides.Reset();
	GPreview.Anim.Reset();
	GPreview.Hidden.Reset();
	GPreview.Wings.Reset();
	GPreview.WingsOn = 0;
	GPreview.ModelOn = -1;
	GPreview.bLoggedMissing = false;
	PTLocker::StopWindow(); // after the preview is forgotten: nothing is put back on a dying locker
	GBake.Reset();
}

// ---------------------------------------------------------------- the section in the window

namespace
{
	constexpr float TileSize = 88.f;
	const FLinearColor HeaderColor(FColor(58, 58, 60));
	const FLinearColor TileColor(FColor(43, 43, 45));
	const FLinearColor TileHoverColor(FColor(72, 72, 74));
	const FLinearColor TileSelectedColor(FColor(250, 149, 73)); // the game's orange
}

/** one tile of a locker section: the value it sets, its name under the picture and its tooltip */
struct FPTLockerTileEntry
{
	int32 Value = 0;
	FText Name;
	FText Tip;
};

/** a section in the locker window in the game's look (title bar with -/+, picture tiles, orange = chosen) */
class SPTLockerSection : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPTLockerSection) {}
		SLATE_ARGUMENT(FText, Title)
		SLATE_ARGUMENT(TArray<FPTLockerTileEntry>, Entries)
		/** the picture of a value, null = name only (asked again every frame until it is there) */
		SLATE_ARGUMENT(TFunction<UTexture2D*(int32)>, GetIcon)
		SLATE_ARGUMENT(TFunction<void(int32)>, OnPick)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs)
	{
		OnPick = InArgs._OnPick;
		GetIcon = InArgs._GetIcon;
		TSharedRef<SWrapBox> Wrap = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(6.f, 6.f));
		for (const FPTLockerTileEntry& Entry : InArgs._Entries)
		{
			TSharedRef<FTile> Tile = MakeShared<FTile>();
			Tile->Value = Entry.Value;
			Tile->Brush.DrawAs = ESlateBrushDrawType::Image;
			Tile->Brush.ImageSize = FVector2D(TileSize - 8.f, TileSize - 8.f);
			Tiles.Add(Tile);
			const int32 Value = Entry.Value;
			TWeakPtr<FTile> WeakTile = Tile;
			Wrap->AddSlot()
			[
				SNew(SBox).WidthOverride(TileSize).HeightOverride(TileSize)
				[
					SNew(SButton)
					.ButtonStyle(&PTStyle::FlatButton())
					.ContentPadding(0.f)
					.ToolTipText(Entry.Tip)
					.OnClicked(this, &SPTLockerSection::OnTileClicked, Value)
					.OnHovered_Lambda([this, WeakTile]() { if (TSharedPtr<FTile> T = WeakTile.Pin()) { T->bHovered = true; Paint(*T); } })
					.OnUnhovered_Lambda([this, WeakTile]() { if (TSharedPtr<FTile> T = WeakTile.Pin()) { T->bHovered = false; Paint(*T); } })
					[
						SAssignNew(Tile->Back, SBorder)
						.BorderImage(PTStyle::White())
						.BorderBackgroundColor(TileColor)
						.Padding(0.f)
						[
							SNew(SOverlay)
							+ SOverlay::Slot().Padding(4.f)
							[
								SAssignNew(Tile->Image, SImage).Image(&Tile->Brush).Visibility(EVisibility::Collapsed)
							]
							+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(2.f, 0.f, 2.f, 3.f)
							[
								SNew(STextBlock)
								.Text(Entry.Name)
								.Font(PTStyle::Font(PTStyle::FontSize::Small, true))
								.ColorAndOpacity(FLinearColor::White)
								.ShadowOffset(FVector2D(1.f, 1.f))
								.ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.9f))
							]
						]
					]
				]
			];
		}

		ChildSlot
		[
			SNew(SVerticalBox)
			// title bar like the game's sections ("Helmet", "Build Gun"): click folds the section
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SButton)
				.ButtonStyle(&PTStyle::FlatButton())
				.ContentPadding(0.f)
				.OnClicked(this, &SPTLockerSection::OnHeaderClicked)
				[
					SNew(SBorder)
					.BorderImage(PTStyle::White())
					.BorderBackgroundColor(HeaderColor)
					.Padding(FMargin(8.f, 3.f))
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
						[
							SNew(STextBlock).Text(InArgs._Title).Font(PTStyle::Font(PTStyle::FontSize::Title)).ColorAndOpacity(FLinearColor::White)
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							SAssignNew(FoldText, STextBlock).Text(FText::AsCultureInvariant(TEXT("\u2013"))).Font(PTStyle::Font(PTStyle::FontSize::Title, true)).ColorAndOpacity(FLinearColor::White)
						]
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SAssignNew(TileArea, SBox).Padding(FMargin(6.f, 8.f, 6.f, 10.f))
				[
					Wrap
				]
			]
		];
	}

	void SetSelected(int32 Value)
	{
		Selected = Value;
		for (const TSharedRef<FTile>& Tile : Tiles) Paint(*Tile);
	}

	/** pictures that are ready (GetIcon) */
	void UpdateIcons()
	{
		if (!GetIcon) return;
		for (const TSharedRef<FTile>& Tile : Tiles)
		{
			UTexture2D* Icon = GetIcon(Tile->Value);
			if (Icon == Tile->Icon.Get()) continue;
			Tile->Icon = Icon;
			Tile->Brush.SetResourceObject(Icon);
			if (Tile->Image.IsValid())
			{
				Tile->Image->SetImage(&Tile->Brush); // tells Slate the picture changed
				Tile->Image->SetVisibility(Icon ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
			}
		}
	}

private:
	struct FTile
	{
		int32 Value = -1;
		bool bHovered = false;
		FSlateBrush Brush;
		TWeakObjectPtr<UTexture2D> Icon;
		TSharedPtr<SBorder> Back;
		TSharedPtr<SImage> Image;
	};

	void Paint(const FTile& Tile) const
	{
		if (!Tile.Back.IsValid()) return;
		Tile.Back->SetBorderBackgroundColor(Tile.Value == Selected ? TileSelectedColor : Tile.bHovered ? TileHoverColor : TileColor);
	}

	FReply OnTileClicked(int32 Value)
	{
		SetSelected(Value);
		if (OnPick) OnPick(Value);
		return FReply::Handled();
	}

	FReply OnHeaderClicked()
	{
		bFolded = !bFolded;
		if (TileArea.IsValid()) TileArea->SetVisibility(bFolded ? EVisibility::Collapsed : EVisibility::Visible);
		if (FoldText.IsValid()) FoldText->SetText(FText::AsCultureInvariant(bFolded ? TEXT("+") : TEXT("\u2013")));
		return FReply::Handled();
	}

	TFunction<void(int32)> OnPick;
	TFunction<UTexture2D*(int32)> GetIcon;
	TArray<TSharedRef<FTile>> Tiles;
	TSharedPtr<SBox> TileArea;
	TSharedPtr<STextBlock> FoldText;
	int32 Selected = -2;
	bool bFolded = false;
};

// ---------------------------------------------------------------- the watcher while the window is open

namespace
{
	UWidget* FindLockerWidget(UUserWidget* Root, FName Name)
	{
		if (!Root || !Root->WidgetTree) return nullptr;
		if (UWidget* Found = Root->WidgetTree->FindWidget(Name)) return Found;
		if (const FObjectPropertyBase* Prop = FindFProperty<FObjectPropertyBase>(Root->GetClass(), Name))
			return Cast<UWidget>(Prop->GetObjectPropertyValue_InContainer(Root));
		return nullptr;
	}

	/** the helmet the player wears: its picture stands for the pioneer */
	UTexture2D* LockerPioneerIcon(const UUserWidget* Owner)
	{
		const APlayerController* PC = Owner ? Owner->GetOwningPlayer() : nullptr;
		const AFGPlayerState* State = PC ? PC->GetPlayerState<AFGPlayerState>() : nullptr;
		if (!State) return nullptr;
		TSubclassOf<UFGPlayerHelmetCustomizationDesc> Helmet = State->GetPlayerCustomizationData().HelmetCustomizationDesc;
		return Helmet ? UFGItemDescriptor::GetSmallIcon(Helmet) : nullptr;
	}

	/** the window that is open now (one at a time) */
	TStrongObjectPtr<UPTLockerWatcher> GWatcher;
	/** our sections per locker window: the game may build a window once and show it again */
	struct FLockerSections
	{
		TSharedPtr<SPTLockerSection> Models;
		TSharedPtr<SPTLockerSection> Wings;
	};
	TMap<TWeakObjectPtr<UUserWidget>, FLockerSections> GSections;

	bool IsLockerWindow(const UObject* Widget)
	{
		static const FName WindowClass(TEXT("BPW_CharCustomizer_C"));
		for (const UClass* Class = Widget ? Widget->GetClass() : nullptr; Class; Class = Class->GetSuperClass())
		{
			if (Class->GetFName() == WindowClass) return true;
			if (Class->HasAnyClassFlags(CLASS_Native)) break; // the game's own classes: no need to look further
		}
		return false;
	}
}

void PTLocker::OnWindowConstructed(UUserWidget* Widget)
{
	if (!IsLockerWindow(Widget)) return;
	if (GWatcher.IsValid() && GWatcher->GetCustomizer() == Widget) return;
	if (GWatcher.IsValid()) GWatcher->Close();
	GWatcher.Reset(NewObject<UPTLockerWatcher>(GetTransientPackage()));
	GWatcher->Open(Widget);
}

void PTLocker::OnWindowDestructed(UUserWidget* Widget)
{
	if (!GWatcher.IsValid() || GWatcher->GetCustomizer() != Widget) return;
	GWatcher->Close();
	GWatcher.Reset();
}

void PTLocker::StopWindow()
{
	if (GWatcher.IsValid()) GWatcher->Close();
	GWatcher.Reset();
	GSections.Reset();
}

AActor* UPTLockerWatcher::FindLocker(UUserWidget* Window) const
{
	// the window knows what was used to open it (UFGInteractWidget::mInteractObject)
	if (Window)
		if (const FObjectPropertyBase* Prop = FindFProperty<FObjectPropertyBase>(Window->GetClass(), TEXT("mInteractObject")))
			if (AActor* Actor = Cast<AActor>(Prop->GetObjectPropertyValue_InContainer(Window))) return Actor;
	// otherwise: the nearest locker
	const APlayerController* PC = Window ? Window->GetOwningPlayer() : nullptr;
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	UWorld* World = Window ? Window->GetWorld() : nullptr;
	if (!Pawn || !World) return nullptr;
	AActor* Best = nullptr;
	double BestDist = 5000.0 * 5000.0; // 50 m
	for (TActorIterator<AFGCustomizationLocker> It(World); It; ++It)
	{
		const double Dist = FVector::DistSquared(It->GetActorLocation(), Pawn->GetActorLocation());
		if (Dist < BestDist) { BestDist = Dist; Best = *It; }
	}
	return Best;
}

void UPTLockerWatcher::Open(UUserWidget* InCustomizer)
{
	Customizer = InCustomizer;
	const APTSubsystem* Sub = InCustomizer ? APTSubsystem::Get(InCustomizer) : nullptr;
	ModelAtOpen = Sub ? Sub->GetIrisPlayerModel() : -1;
	WingsAtOpen = Sub ? Sub->GetIrisWings() : 0;
	ShownModel = -2;
	ShownWings = -1;
	LockerSearches = 0;
	bSetUp = false;
	Locker = FindLocker(InCustomizer);
	if (InCustomizer) PTLocker::RequestIcons(InCustomizer->GetWorld());
	UE_LOG(LogPioneerToolkit, Log, TEXT("Locker: window open (%s, locker %s)"), *GetNameSafe(InCustomizer), *GetNameSafe(Locker.Get()));
	if (!TickHandle.IsValid()) TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UPTLockerWatcher::TickOpen), 0.f);
}

void UPTLockerWatcher::Close()
{
	if (TickHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
		TickHandle.Reset();
	}
	PTLocker::RestorePreview();
	ModelSection.Reset();
	WingSection.Reset();
	Customizer.Reset();
}

bool UPTLockerWatcher::TickOpen(float)
{
	UUserWidget* Window = Customizer.Get();
	APTSubsystem* Sub = Window ? APTSubsystem::Get(Window) : nullptr;
	if (!Sub) return true;
	// first frame after opening: the window's own widgets are built, ours go in (once per window)
	if (!bSetUp)
	{
		bSetUp = true;
		for (auto It = GSections.CreateIterator(); It; ++It) if (!It->Key.IsValid()) It.RemoveCurrent();
		if (const FLockerSections* Known = GSections.Find(Window))
		{
			ModelSection = Known->Models;
			WingSection = Known->Wings;
		}
		else
		{
			InjectSections(Window);
			BindRevert(Window);
			GSections.Add(Window, FLockerSections{ ModelSection, WingSection }); // also when it failed: not tried again for this window
		}
	}
	if (!Locker.IsValid() && LockerSearches < 10)
	{
		++LockerSearches;
		Locker = FindLocker(Window);
	}

	const int32 Model = Sub->GetIrisPlayerModel();
	const int32 Wings = PTIrisWings::Clamp(Sub->GetIrisWings());
	if (ModelSection.IsValid())
	{
		if (Model != ShownModel) ModelSection->SetSelected(Model);
		ModelSection->UpdateIcons();
	}
	if (WingSection.IsValid())
	{
		if (Wings != ShownWings) WingSection->SetSelected(Wings);
		WingSection->UpdateIcons();
	}
	ShownModel = Model;
	ShownWings = Wings;
	PTLocker::SyncPreview(Locker.Get(), Model, Sub->GetIrisPioneerMask(), Wings);
	return true;
}

bool UPTLockerWatcher::InjectSections(UUserWidget* Window)
{
	if (!Window->WidgetTree) return false;
	UWidget* Helmet = FindLockerWidget(Window, TEXT("mHelmet"));
	UPanelWidget* Panel = Helmet ? Helmet->GetParent() : nullptr;
	if (!Panel)
	{
		UE_LOG(LogPioneerToolkit, Warning, TEXT("Locker: helmet section not found (%s), no player model section"), Helmet ? TEXT("no parent") : TEXT("mHelmet missing"));
		return false;
	}

	// player model: the same texts as the Player model card on the Iris page (SPTMenu_Iris.cpp)
	TArray<FPTLockerTileEntry> Models = {
		{ -1, LOCTEXT("IrisModelPioneer", "Pioneer"), LOCTEXT("IrisModelPioneerTip", "The normal pioneer of the game") },
		{ 0, LOCTEXT("IrisModelSmallBtn", "Small"), LOCTEXT("IrisModelSmallTip", "You play as little Iris (third person and your arms).") },
		{ 1, LOCTEXT("IrisModelAdultBtn", "Grown-up"), LOCTEXT("IrisModelAdultTip", "You play as grown-up Iris (third person and your arms).") },
		{ 2, LOCTEXT("IrisModelExoBtn", "Exo"), LOCTEXT("IrisModelExoTip", "You play as Iris in her Exo suit (third person and your arms).") },
		{ 3, LOCTEXT("IrisModelScarletBtn", "Scarlet"), LOCTEXT("IrisModelScarletTip", "You play as Iris in her Scarlet outfit (third person and your arms).") },
	};
	Models.RemoveAll([](const FPTLockerTileEntry& Entry) { return Entry.Value >= PTPlayerModel::NumModels; });
	SAssignNew(ModelSection, SPTLockerSection)
		.Title(LOCTEXT("IrisModelTitle", "Player model"))
		.Entries(Models)
		.GetIcon([](int32 Model) -> UTexture2D*
		{
			if (Model >= 0) return PTLocker::GetIcon(Model);
			// the pioneer: the helmet he wears
			return LockerPioneerIcon(GWatcher.IsValid() ? GWatcher->GetCustomizer() : nullptr);
		})
		.OnPick([](int32 Model)
		{
			UUserWidget* OpenWindow = GWatcher.IsValid() ? GWatcher->GetCustomizer() : nullptr;
			if (APTSubsystem* Sub = OpenWindow ? APTSubsystem::Get(OpenWindow) : nullptr) Sub->SetIrisPlayerModel(Model);
		});

	// wings (PTIrisWings.h): the same texts as the Wings card on the Iris page
	const FText WingsTip = LOCTEXT("IrisWingsTip", "Wings on your back while a jetpack or hoverpack is equipped, instead of its look. Flying works as before. The other players see them too. \"Jetpack / hoverpack\" off hides them as well.");
	TArray<FPTLockerTileEntry> WingStyles = {
		{ 0, LOCTEXT("IrisWingsOff", "Off"), WingsTip },
		{ 1, LOCTEXT("IrisWingsAngel", "Angel"), WingsTip },
		{ 2, LOCTEXT("IrisWingsDevil", "Devil"), WingsTip },
		{ 3, LOCTEXT("IrisWingsVector", "Vector"), WingsTip },
		{ 4, LOCTEXT("IrisWingsPrism", "Prism"), WingsTip },
	};
	WingStyles.RemoveAll([](const FPTLockerTileEntry& Entry) { return Entry.Value >= PTIrisWings::NumStyles; });
	SAssignNew(WingSection, SPTLockerSection)
		.Title(LOCTEXT("IrisWingsTitle", "Wings"))
		.Entries(WingStyles)
		.GetIcon([](int32 Style) { return PTLocker::GetWingIcon(Style); })
		.OnPick([](int32 Style)
		{
			UUserWidget* OpenWindow = GWatcher.IsValid() ? GWatcher->GetCustomizer() : nullptr;
			if (APTSubsystem* Sub = OpenWindow ? APTSubsystem::Get(OpenWindow) : nullptr) Sub->SetIrisWings(Style);
		});

	UNativeWidgetHost* Host = Window->WidgetTree->ConstructWidget<UNativeWidgetHost>(UNativeWidgetHost::StaticClass(), TEXT("PioneerToolkitLockerModels"));
	Host->SetContent(ModelSection.ToSharedRef());
	UNativeWidgetHost* WingHost = Window->WidgetTree->ConstructWidget<UNativeWidgetHost>(UNativeWidgetHost::StaticClass(), TEXT("PioneerToolkitLockerWings"));
	WingHost->SetContent(WingSection.ToSharedRef());

	const int32 Index = FMath::Max(Panel->GetChildIndex(Helmet), 0);
	UPanelSlot* NewSlot = Panel->InsertChildAt(Index, Host);
	UPanelSlot* WingSlot = Panel->InsertChildAt(Index + 1, WingHost);
	if (UVerticalBox* Box = Cast<UVerticalBox>(Panel))
	{
		// same spacing as the game's sections
		if (const UVerticalBoxSlot* Theirs = Cast<UVerticalBoxSlot>(Helmet->Slot))
		{
			for (UPanelSlot* Added : { NewSlot, WingSlot })
			{
				if (UVerticalBoxSlot* Mine = Cast<UVerticalBoxSlot>(Added))
				{
					Mine->SetPadding(Theirs->GetPadding());
					Mine->SetHorizontalAlignment(Theirs->GetHorizontalAlignment());
				}
			}
		}
		// Slate only appends new slots: build the box again in the new order (as the MAM button, PTGameUIButtons.cpp)
		const TSharedPtr<SWidget> Cached = Box->GetCachedWidget();
		if (Cached.IsValid() && Cached->GetType() == FName(TEXT("SVerticalBox")))
		{
			TSharedRef<SVerticalBox> Slate = StaticCastSharedRef<SVerticalBox>(Cached.ToSharedRef());
			Slate->ClearChildren();
			for (UPanelSlot* PanelSlot : Box->GetSlots())
				if (UVerticalBoxSlot* VSlot = Cast<UVerticalBoxSlot>(PanelSlot)) VSlot->BuildSlot(Slate);
		}
		UE_LOG(LogPioneerToolkit, Log, TEXT("Locker: player model and wings sections placed above the helmets (slot %d of %s)"), Index, *Panel->GetName());
	}
	else
	{
		// another kind of panel: the section is in, maybe at the end until the window is built again
		UE_LOG(LogPioneerToolkit, Warning, TEXT("Locker: player model section put into %s (%s), not a vertical box: order may differ"), *Panel->GetName(), *Panel->GetClass()->GetName());
	}
	return true;
}

void UPTLockerWatcher::BindRevert(UUserWidget* Window)
{
	UWidget* Revert = FindLockerWidget(Window, TEXT("mRevertButton"));
	if (!Revert)
	{
		UE_LOG(LogPioneerToolkit, Log, TEXT("Locker: no Revert Changes button found, Revert keeps the model"));
		return;
	}
	// the click goes to whichever watcher is open then (a window can be shown again later)
	UPTLockerWatcher* Target = GetMutableDefault<UPTLockerWatcher>();
	// the game's standard button (a user widget): its click event without parameters, otherwise the button inside it
	for (TFieldIterator<FMulticastDelegateProperty> It(Revert->GetClass()); It; ++It)
	{
		const FMulticastDelegateProperty* Prop = *It;
		if (!Prop->GetName().Contains(TEXT("Clicked")) || !Prop->SignatureFunction || Prop->SignatureFunction->NumParms != 0) continue;
		FScriptDelegate Delegate;
		Delegate.BindUFunction(Target, GET_FUNCTION_NAME_CHECKED(UPTLockerWatcher, OnRevertClicked));
		Prop->AddDelegate(MoveTemp(Delegate), Revert);
		UE_LOG(LogPioneerToolkit, Log, TEXT("Locker: Revert Changes bound (%s.%s)"), *Revert->GetClass()->GetName(), *Prop->GetName());
		return;
	}
	if (const UUserWidget* User = Cast<UUserWidget>(Revert); User && User->WidgetTree)
	{
		UButton* Inner = nullptr;
		User->WidgetTree->ForEachWidget([&Inner](UWidget* Widget) { if (!Inner) Inner = Cast<UButton>(Widget); });
		if (Inner)
		{
			Inner->OnClicked.AddUniqueDynamic(Target, &UPTLockerWatcher::OnRevertClicked);
			UE_LOG(LogPioneerToolkit, Log, TEXT("Locker: Revert Changes bound (button %s)"), *Inner->GetName());
			return;
		}
	}
	UE_LOG(LogPioneerToolkit, Log, TEXT("Locker: Revert Changes (%s) has no click event we can use, Revert keeps the model"), *Revert->GetClass()->GetName());
}

void UPTLockerWatcher::OnRevertClicked()
{
	// bound on the class default object (see BindRevert): acts for the window that is open now
	const UPTLockerWatcher* Current = GWatcher.Get();
	UUserWidget* Window = Current ? Current->Customizer.Get() : nullptr;
	APTSubsystem* Sub = Window ? APTSubsystem::Get(Window) : nullptr;
	if (Sub && Sub->GetIrisPlayerModel() != Current->ModelAtOpen) Sub->SetIrisPlayerModel(Current->ModelAtOpen);
	if (Sub && Sub->GetIrisWings() != Current->WingsAtOpen) Sub->SetIrisWings(Current->WingsAtOpen);
}

#undef LOCTEXT_NAMESPACE
