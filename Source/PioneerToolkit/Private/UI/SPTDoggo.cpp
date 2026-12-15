#include "UI/SPTDoggo.h"

#include "PTLog.h"
#include "Animation/AnimSequenceBase.h"
#include "AkAudioEvent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StreamableManager.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "Rendering/DrawElements.h"
#include "TextureResource.h"
#include "UObject/SoftObjectPath.h"
#include "UObject/UObjectGlobals.h"

namespace
{
	// the game's own Lizard Doggo assets (internally "SpaceRabbit"), loaded at runtime, nothing copied into the mod
	const TCHAR* DoggoIconPath = TEXT("/Game/FactoryGame/Character/Creature/CreatureDescriptors/UI/IconDesc_LizardDoggo_256.IconDesc_LizardDoggo_256");
	const TCHAR* DoggoMeshPath = TEXT("/Game/FactoryGame/Character/Creature/Wildlife/SpaceRabbit/Mesh/SpaceRabbit.SpaceRabbit");
	const TCHAR* DoggoWalkPath = TEXT("/Game/FactoryGame/Character/Creature/Wildlife/SpaceRabbit/Animation/Walk.Walk");
	const TCHAR* DoggoLookPath = TEXT("/Game/FactoryGame/Character/Creature/Wildlife/SpaceRabbit/Animation/Idle_attention.Idle_attention");
	const TCHAR* DoggoHelloPath = TEXT("/Game/WwiseAudio/Events/Character/Wildlife/SpaceBunny/Play_E_SpaceBunny_VO_Friendly.Play_E_SpaceBunny_VO_Friendly");

	// icon fallback: which way the doggo looks in the icon (true = to the left)
	constexpr bool bDoggoIconLooksLeft = true;
	constexpr float DoggoIconSize = 84.f;
	constexpr double DoggoIconIn = 2.4, DoggoIconLook = 2.2, DoggoIconOut = 2.4;
	constexpr double DoggoIconTotal = DoggoIconIn + DoggoIconLook + DoggoIconOut;

	// 3D model: timeline in seconds
	constexpr double DoggoModelIn = 2.6;     // walk in from the left
	constexpr double DoggoModelTurn = 0.3;   // turn the head/body to the player (and back)
	constexpr double DoggoModelLook = 2.4;   // look at the player
	constexpr double DoggoModelOut = 2.6;    // walk out on the right
	constexpr double DoggoModelTotal = DoggoModelIn + DoggoModelTurn + DoggoModelLook + DoggoModelTurn + DoggoModelOut;
	constexpr float DoggoModelHeight = 82.f; // shown height of the pictures in the menu
	constexpr float DoggoLookFps = 12.f;
	constexpr int32 DoggoTurnShots = 6;
	constexpr int32 DoggoCaptureRes = 384;   // rendered at 2x, then made smaller (smooth edges without TAA)
	constexpr int32 DoggoFrameRes = DoggoCaptureRes / 2;
	constexpr int32 DoggoShotsPerTick = 3;   // spreads the one-time render over a few frames
	constexpr double DoggoPrestreamWait = 0.6; // give the model's textures time to load in full quality

	float DoggoToneMap(float V)
	{
		// soft shoulder above 0.8 instead of hard clipping
		if (V <= 0.8f) return FMath::Max(V, 0.f);
		return 0.8f + 0.2f * (1.f - FMath::Exp(-(V - 0.8f) / 0.2f));
	}
}

void SPTDoggo::Construct(const FArguments& InArgs)
{
	SetVisibility(EVisibility::HitTestInvisible);
	SetClipping(EWidgetClipping::ClipToBounds); // comes in from behind the window edge
}

SPTDoggo::~SPTDoggo()
{
	if (!IsEngineExitRequested()) CleanUpCapture();
}

void SPTDoggo::Play(UWorld* World)
{
	if (Stage != EStage::Idle) return;
	TargetWorld = World;
	if ((Mode == EMode::Model && FrameBrushes.Num() > 0) || (Mode == EMode::Icon && IconTexture.IsValid()))
	{
		StartPlaying();
		return;
	}
	Stage = EStage::Loading;
	// load in the background (the world streams all the time, a blocking load could hitch or crash)
	TArray<FSoftObjectPath> Paths;
	Paths.Add(FSoftObjectPath(DoggoMeshPath));
	Paths.Add(FSoftObjectPath(DoggoWalkPath));
	Paths.Add(FSoftObjectPath(DoggoLookPath));
	Paths.Add(FSoftObjectPath(DoggoIconPath));
	Paths.Add(FSoftObjectPath(DoggoHelloPath));
	UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths, FStreamableDelegate::CreateSP(this, &SPTDoggo::OnAssetsLoaded));
}

void SPTDoggo::OnAssetsLoaded()
{
	if (UTexture2D* Icon = Cast<UTexture2D>(FSoftObjectPath(DoggoIconPath).ResolveObject()))
	{
		IconTexture.Reset(Icon);
		IconBrush.SetResourceObject(Icon);
		IconBrush.ImageSize = FVector2D(DoggoIconSize, DoggoIconSize);
		IconBrush.DrawAs = ESlateBrushDrawType::Image;
	}
	HelloSound.Reset(Cast<UAkAudioEvent>(FSoftObjectPath(DoggoHelloPath).ResolveObject()));
	if (!HelloSound.IsValid()) UE_LOG(LogPioneerToolkit, Warning, TEXT("Easter egg: Lizard Doggo sound not found: %s"), DoggoHelloPath);
	MeshAsset.Reset(Cast<USkeletalMesh>(FSoftObjectPath(DoggoMeshPath).ResolveObject()));
	WalkAnim.Reset(Cast<UAnimSequenceBase>(FSoftObjectPath(DoggoWalkPath).ResolveObject()));
	LookAnim.Reset(Cast<UAnimSequenceBase>(FSoftObjectPath(DoggoLookPath).ResolveObject()));
	if (!MeshAsset.IsValid() || !WalkAnim.IsValid() || !LookAnim.IsValid())
	{
		UE_LOG(LogPioneerToolkit, Warning, TEXT("Easter egg: Lizard Doggo model or animation not found, using the icon"));
		StartIconFallback();
		return;
	}
	if (!SetUpCapture())
	{
		CleanUpCapture();
		StartIconFallback();
		return;
	}
	Stage = EStage::Prestream;
	StageTime = FSlateApplication::Get().GetCurrentTime();
	EnsureTimer();
}

bool SPTDoggo::SetUpCapture()
{
	UWorld* World = TargetWorld.Get();
	if (!World || !World->Scene) return false;

	// far above the player: nothing else around, and the model is only visible to this capture anyway
	FVector Base = FVector::ZeroVector;
	if (APlayerController* PC = World->GetFirstPlayerController())
		if (PC->PlayerCameraManager) Base = PC->PlayerCameraManager->GetCameraLocation();
	Base.Z += 100000.f;

	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* Rig = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(Base), Params);
	if (!Rig) return false;
	RigActor = Rig;

	USceneComponent* Root = NewObject<USceneComponent>(Rig, TEXT("DoggoRoot"));
	Rig->SetRootComponent(Root);
	Root->RegisterComponent();
	Root->SetWorldLocation(Base);

	USkeletalMeshComponent* Mesh = NewObject<USkeletalMeshComponent>(Rig, TEXT("DoggoMesh"));
	Mesh->SetupAttachment(Root);
	Mesh->SetSkeletalMeshAsset(MeshAsset.Get());
	Mesh->bVisibleInSceneCaptureOnly = true;
	Mesh->SetCastShadow(false);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetLightingChannels(false, false, true); // only our own lights, not the sun
	Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Mesh->bEnableUpdateRateOptimizations = false;
	Mesh->RegisterComponent();
	Mesh->SetForcedLOD(1); // best detail
	Mesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	Mesh->SetAnimation(WalkAnim.Get());
	Mesh->SetPlayRate(0.f);
	RigCurrentAnim = WalkAnim.Get();
	Mesh->PrestreamTextures(10.f, true);
	Mesh->SetTextureForceResidentFlag(true);
	RigMesh = Mesh;

	// which way does the model look? the head bone tells (fallback: +Y, the usual import direction)
	Mesh->SetPosition(0.f, false);
	Mesh->TickAnimation(0.f, false);
	Mesh->RefreshBoneTransforms();
	float ForwardDeg = 90.f;
	for (int32 i = 0; i < Mesh->GetNumBones(); ++i)
	{
		const FName Bone = Mesh->GetBoneName(i);
		if (!Bone.ToString().Contains(TEXT("head"))) continue;
		const FVector HeadPos = Mesh->GetBoneLocation(Bone, EBoneSpaces::ComponentSpace);
		if (FVector2D(HeadPos.X, HeadPos.Y).Size() > 5.0) ForwardDeg = float(FMath::RadiansToDegrees(FMath::Atan2(HeadPos.Y, HeadPos.X)));
		break;
	}
	// the camera looks along +Y, so world -X is "right" on screen. Walking: right and a bit toward the camera (3/4 view).
	const float WalkYaw = 200.f - ForwardDeg;
	const float FaceYaw = 270.f - ForwardDeg;

	// framing: a square around the model that fits every pose and turn
	Mesh->SetRelativeRotation(FRotator(0.f, WalkYaw, 0.f));
	Mesh->UpdateBounds();
	const FBoxSphereBounds Bounds = Mesh->Bounds;
	const FVector Center = Bounds.Origin - Base;
	const double Radius = FVector2D(Center.X, Center.Y).Size() + Bounds.SphereRadius;

	for (int32 i = 0; i < 2; ++i)
	{
		UPointLightComponent* Light = NewObject<UPointLightComponent>(Rig);
		Light->SetupAttachment(Root);
		Light->LightingChannels.bChannel0 = false;
		Light->LightingChannels.bChannel2 = true;
		Light->SetCastShadows(false);
		Light->AttenuationRadius = float(Radius * 20.0);
		Light->Intensity = i == 0 ? 8000.f : 3000.f;
		Light->SetRelativeLocation(i == 0 ? FVector(Center.X + Radius * 1.5f, Center.Y - Radius * 3.f, Center.Z + Radius * 2.5f)
			: FVector(Center.X - Radius * 2.f, Center.Y - Radius * 2.5f, Center.Z));
		Light->RegisterComponent();
	}

	UTextureRenderTarget2D* Target = NewObject<UTextureRenderTarget2D>();
	Target->RenderTargetFormat = RTF_RGBA16f;
	Target->ClearColor = FLinearColor::Transparent;
	Target->bAutoGenerateMips = false;
	Target->InitAutoFormat(DoggoCaptureRes, DoggoCaptureRes);
	Target->UpdateResourceImmediate(true);
	RigTarget.Reset(Target);

	USceneCaptureComponent2D* Capture = NewObject<USceneCaptureComponent2D>(Rig, TEXT("DoggoCapture"));
	Capture->SetupAttachment(Root);
	Capture->TextureTarget = Target;
	Capture->CaptureSource = ESceneCaptureSource::SCS_SceneColorHDR; // color + (inverse) opacity in alpha
	Capture->ProjectionType = ECameraProjectionMode::Orthographic;
	Capture->OrthoWidth = float(Radius * 2.1);
	Capture->bCaptureEveryFrame = false;
	Capture->bCaptureOnMovement = false;
	Capture->bAlwaysPersistRenderingState = true;
	Capture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
	Capture->ShowOnlyComponent(Mesh);
	Capture->ShowFlags.SetFog(false);
	Capture->ShowFlags.SetVolumetricFog(false);
	Capture->ShowFlags.SetAtmosphere(false);
	Capture->ShowFlags.SetCloud(false);
	Capture->ShowFlags.SetSkyLighting(false);
	Capture->ShowFlags.SetDirectionalLights(false);
	Capture->ShowFlags.SetDynamicShadows(false);
	Capture->ShowFlags.SetAmbientOcclusion(false);
	Capture->ShowFlags.SetScreenSpaceReflections(false);
	Capture->ShowFlags.SetMotionBlur(false);
	Capture->ShowFlags.SetTemporalAA(false);
	Capture->ShowFlags.SetAntiAliasing(false);
	Capture->ShowFlags.SetBloom(false);
	Capture->ShowFlags.SetEyeAdaptation(false);
	FPostProcessSettings& PP = Capture->PostProcessSettings;
	PP.bOverride_AutoExposureMethod = true;
	PP.AutoExposureMethod = EAutoExposureMethod::AEM_Manual;
	PP.bOverride_AutoExposureBias = true;
	PP.AutoExposureBias = 0.f;
	PP.bOverride_DynamicGlobalIlluminationMethod = true;
	PP.DynamicGlobalIlluminationMethod = EDynamicGlobalIlluminationMethod::None;
	PP.bOverride_ReflectionMethod = true;
	PP.ReflectionMethod = EReflectionMethod::None;
	Capture->PostProcessBlendWeight = 1.f;
	Capture->SetRelativeLocationAndRotation(FVector(Center.X, Center.Y - Radius * 6.f, Center.Z), FRotator(0.f, 90.f, 0.f));
	Capture->RegisterComponent();
	RigCapture = Capture;

	// the pictures: walk cycle, turn to the player, look at the player
	Shots.Reset();
	const float WalkLen = FMath::Max(WalkAnim->GetPlayLength(), 0.1f);
	NumWalk = FMath::Clamp(FMath::RoundToInt(WalkLen * 20.f), 8, 40);
	WalkFps = float(NumWalk) / WalkLen;
	for (int32 i = 0; i < NumWalk; ++i) Shots.Add({ WalkAnim.Get(), WalkLen * float(i) / float(NumWalk), WalkYaw });
	NumTurn = DoggoTurnShots;
	for (int32 i = 0; i < NumTurn; ++i) Shots.Add({ LookAnim.Get(), 0.f, FMath::Lerp(WalkYaw, FaceYaw, float(i + 1) / NumTurn) });
	const float LookLen = FMath::Max(LookAnim->GetPlayLength(), 0.1f);
	NumLook = FMath::RoundToInt(float(DoggoModelLook) * DoggoLookFps);
	for (int32 i = 0; i < NumLook; ++i) Shots.Add({ LookAnim.Get(), FMath::Fmod(float(i) / DoggoLookFps, LookLen), FaceYaw });
	NextShot = 0;
	RawFrames.Reset();
	RawFrames.Reserve(Shots.Num());
	return true;
}

void SPTDoggo::BakeShot(const FShot& Shot)
{
	USkeletalMeshComponent* Mesh = RigMesh.Get();
	USceneCaptureComponent2D* Capture = RigCapture.Get();
	if (!Mesh || !Capture || !RigTarget.IsValid()) return;

	Mesh->SetRelativeRotation(FRotator(0.f, Shot.Yaw, 0.f));
	if (Shot.Anim != RigCurrentAnim)
	{
		Mesh->SetAnimation(Shot.Anim);
		Mesh->SetPlayRate(0.f);
		RigCurrentAnim = Shot.Anim;
	}
	Mesh->SetPosition(Shot.Time, false);
	Mesh->TickAnimation(0.f, false);
	Mesh->RefreshBoneTransforms(); // no tick function: evaluated right here
	Capture->CaptureScene();       // sends the new pose to the renderer first

	TArray<FFloat16Color> Pixels;
	FTextureRenderTargetResource* Res = RigTarget->GameThread_GetRenderTargetResource();
	if (!Res || !Res->ReadFloat16Pixels(Pixels) || Pixels.Num() != DoggoCaptureRes * DoggoCaptureRes) return;

	// SceneColorHDR keeps "inverse opacity" in alpha: an empty corner tells which way round it is
	const bool bInverse = Pixels[0].A.GetFloat() > 0.5f;
	TArray<FLinearColor> Frame;
	Frame.SetNumUninitialized(DoggoFrameRes * DoggoFrameRes);
	for (int32 FY = 0; FY < DoggoFrameRes; ++FY)
	{
		for (int32 FX = 0; FX < DoggoFrameRes; ++FX)
		{
			FLinearColor Sum(0.f, 0.f, 0.f, 0.f);
			for (int32 SY = 0; SY < 2; ++SY)
			{
				for (int32 SX = 0; SX < 2; ++SX)
				{
					const FLinearColor P = Pixels[(FY * 2 + SY) * DoggoCaptureRes + FX * 2 + SX].GetFloats();
					const float Cover = FMath::Clamp(bInverse ? 1.f - P.A : P.A, 0.f, 1.f);
					Sum.R += P.R * Cover; Sum.G += P.G * Cover; Sum.B += P.B * Cover; Sum.A += Cover;
				}
			}
			const float Inv = Sum.A > 0.f ? 1.f / Sum.A : 0.f;
			Frame[FY * DoggoFrameRes + FX] = FLinearColor(Sum.R * Inv, Sum.G * Inv, Sum.B * Inv, Sum.A * 0.25f);
		}
	}
	RawFrames.Add(MoveTemp(Frame));
}

void SPTDoggo::FinishBake()
{
	CleanUpCapture();
	MeshAsset.Reset();
	WalkAnim.Reset();
	LookAnim.Reset();
	if (RawFrames.Num() != Shots.Num())
	{
		UE_LOG(LogPioneerToolkit, Warning, TEXT("Easter egg: rendering the Lizard Doggo failed (%d of %d pictures), using the icon"), RawFrames.Num(), Shots.Num());
		RawFrames.Reset();
		StartIconFallback();
		return;
	}

	// one crop for all pictures (the doggo stays in place), and one brightness for all
	int32 MinX = DoggoFrameRes, MinY = DoggoFrameRes, MaxX = -1, MaxY = -1;
	TArray<float> Lum;
	for (const TArray<FLinearColor>& Frame : RawFrames)
	{
		for (int32 i = 0; i < Frame.Num(); ++i)
		{
			if (Frame[i].A < 0.05f) continue;
			const int32 PX = i % DoggoFrameRes, PY = i / DoggoFrameRes;
			MinX = FMath::Min(MinX, PX); MaxX = FMath::Max(MaxX, PX);
			MinY = FMath::Min(MinY, PY); MaxY = FMath::Max(MaxY, PY);
			if (Frame[i].A > 0.5f && (i % 3) == 0) Lum.Add(Frame[i].GetLuminance());
		}
	}
	if (MaxX < MinX || MaxY < MinY || Lum.Num() < 50)
	{
		UE_LOG(LogPioneerToolkit, Warning, TEXT("Easter egg: the Lizard Doggo pictures came out empty, using the icon"));
		RawFrames.Reset();
		StartIconFallback();
		return;
	}
	Lum.Sort();
	const float Bright = FMath::Max(Lum[FMath::Clamp(int32(Lum.Num() * 0.95f), 0, Lum.Num() - 1)], 1e-5f);
	const float Gain = 0.85f / Bright;
	const int32 W = MaxX - MinX + 1, H = MaxY - MinY + 1;

	FrameTextures.Reset();
	FrameBrushes.Reset();
	FrameBrushes.SetNum(RawFrames.Num()); // fixed from here on: brushes are not moved any more
	TArray<FColor> Out;
	Out.SetNumUninitialized(W * H);
	for (int32 f = 0; f < RawFrames.Num(); ++f)
	{
		const TArray<FLinearColor>& Frame = RawFrames[f];
		for (int32 Y = 0; Y < H; ++Y)
		{
			for (int32 X = 0; X < W; ++X)
			{
				FLinearColor C = Frame[(MinY + Y) * DoggoFrameRes + MinX + X];
				if (C.A < 0.01f)
				{
					// empty pixel: take the color of a covered neighbour, so smooth scaling shows no dark edge
					for (int32 N = 0; N < 4; ++N)
					{
						const int32 NX = MinX + X + (N == 0 ? -1 : N == 1 ? 1 : 0), NY = MinY + Y + (N == 2 ? -1 : N == 3 ? 1 : 0);
						if (NX < 0 || NY < 0 || NX >= DoggoFrameRes || NY >= DoggoFrameRes) continue;
						const FLinearColor& NC = Frame[NY * DoggoFrameRes + NX];
						if (NC.A >= 0.01f) { C = FLinearColor(NC.R, NC.G, NC.B, 0.f); break; }
					}
				}
				const FLinearColor Mapped(DoggoToneMap(C.R * Gain), DoggoToneMap(C.G * Gain), DoggoToneMap(C.B * Gain), FMath::Clamp(C.A, 0.f, 1.f));
				Out[Y * W + X] = Mapped.ToFColor(true);
			}
		}
		UTexture2D* Tex = UTexture2D::CreateTransient(W, H, PF_B8G8R8A8);
		if (!Tex) continue;
		Tex->SRGB = true;
		Tex->Filter = TF_Bilinear;
		Tex->LODGroup = TEXTUREGROUP_UI;
		FTexture2DMipMap& Mip = Tex->GetPlatformData()->Mips[0];
		void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
		FMemory::Memcpy(Data, Out.GetData(), W * H * sizeof(FColor));
		Mip.BulkData.Unlock();
		Tex->UpdateResource();
		FrameTextures.Add(TStrongObjectPtr<UTexture2D>(Tex));
		FrameBrushes[f].SetResourceObject(Tex);
		FrameBrushes[f].ImageSize = FVector2D(double(W), double(H));
		FrameBrushes[f].DrawAs = ESlateBrushDrawType::Image;
	}
	RawFrames.Reset();
	FrameSize = FVector2f(float(W), float(H));
	Mode = EMode::Model;
	StartPlaying();
}

void SPTDoggo::CleanUpCapture()
{
	if (AActor* Rig = RigActor.Get())
	{
		UWorld* World = Rig->GetWorld();
		if (World && !World->bIsTearingDown) Rig->Destroy();
	}
	RigActor.Reset();
	RigMesh.Reset();
	RigCapture.Reset();
	RigTarget.Reset();
	RigCurrentAnim = nullptr;
}

void SPTDoggo::StartIconFallback()
{
	if (!IconTexture.IsValid())
	{
		UE_LOG(LogPioneerToolkit, Warning, TEXT("Easter egg: Lizard Doggo icon not found either"));
		Stage = EStage::Idle;
		return;
	}
	Mode = EMode::Icon;
	StartPlaying();
}

void SPTDoggo::PlayHello()
{
	bHelloPlayed = true;
	if (!HelloSound.IsValid() || IsRunningDedicatedServer()) return;
	// on the player (the listener sits there, so it sounds like a UI sound). An ambient post without an actor
	// stays silent in this game: that Wwise object has no listener.
	const AActor* On = nullptr;
	if (UWorld* World = TargetWorld.Get())
		if (APlayerController* PC = World->GetFirstPlayerController())
			On = PC->GetPawn() ? static_cast<const AActor*>(PC->GetPawn()) : static_cast<const AActor*>(PC);
	const int32 Id = On ? HelloSound->PostOnActor(On, FOnAkPostEventCallback(), 0, false) : 0;
	UE_LOG(LogPioneerToolkit, Display, TEXT("Easter egg: doggo sound on %s, playing id %d"), On ? *On->GetName() : TEXT("nothing"), Id);
}

void SPTDoggo::StartPlaying()
{
	Stage = EStage::Playing;
	bHelloPlayed = false;
	StartTime = FSlateApplication::Get().GetCurrentTime();
	EnsureTimer();
	Invalidate(EInvalidateWidgetReason::Paint);
}

void SPTDoggo::EnsureTimer()
{
	if (bTimerActive) return;
	bTimerActive = true;
	RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateSP(this, &SPTDoggo::OnTimer));
}

EActiveTimerReturnType SPTDoggo::OnTimer(double InCurrentTime, float InDeltaTime)
{
	const double Now = FSlateApplication::Get().GetCurrentTime();
	if (Stage == EStage::Prestream)
	{
		if (!RigMesh.IsValid()) { CleanUpCapture(); StartIconFallback(); }
		else if (Now - StageTime >= DoggoPrestreamWait) Stage = EStage::Baking;
	}
	else if (Stage == EStage::Baking)
	{
		if (!RigMesh.IsValid() || !RigCapture.IsValid()) // world changed meanwhile
		{
			RawFrames.Reset();
			CleanUpCapture();
			StartIconFallback();
		}
		else
		{
			for (int32 k = 0; k < DoggoShotsPerTick && NextShot < Shots.Num(); ++k) BakeShot(Shots[NextShot++]);
			if (NextShot >= Shots.Num()) FinishBake();
		}
	}
	else if (Stage == EStage::Playing)
	{
		const double PlayLength = Mode == EMode::Model ? DoggoModelTotal : DoggoIconTotal;
		// sound once, when it turns to the player
		const double HelloAt = Mode == EMode::Model ? DoggoModelIn + DoggoModelTurn * 0.5 : DoggoIconIn;
		if (!bHelloPlayed && Now - StartTime >= HelloAt) PlayHello();
		if (Now - StartTime >= PlayLength) Stage = EStage::Idle;
		Invalidate(EInvalidateWidgetReason::Paint); // the last call clears the final picture
	}
	if (Stage == EStage::Prestream || Stage == EStage::Baking || Stage == EStage::Playing) return EActiveTimerReturnType::Continue;
	bTimerActive = false;
	return EActiveTimerReturnType::Stop;
}

int32 SPTDoggo::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	if (Stage != EStage::Playing) return LayerId;
	const double T = FSlateApplication::Get().GetCurrentTime() - StartTime;
	if (T < 0.0) return LayerId;
	if (Mode == EMode::Model) return PaintModel(T, AllottedGeometry, OutDrawElements, LayerId, InWidgetStyle);
	if (Mode == EMode::Icon) return PaintIcon(T, AllottedGeometry, OutDrawElements, LayerId, InWidgetStyle);
	return LayerId;
}

int32 SPTDoggo::PaintModel(double T, const FGeometry& AllottedGeometry, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle) const
{
	if (T >= DoggoModelTotal || FrameBrushes.Num() != NumWalk + NumTurn + NumLook || NumWalk <= 0 || NumTurn <= 0 || NumLook <= 0) return LayerId;
	const FVector2f Area = AllottedGeometry.GetLocalSize();
	const float DrawH = DoggoModelHeight;
	const float DrawW = FrameSize.X / FMath::Max(FrameSize.Y, 1.f) * DrawH;
	const float OffLeft = -DrawW - 4.f;
	const float OffRight = Area.X + 4.f;
	const float Middle = (Area.X - DrawW) * 0.5f;

	float X = Middle;
	int32 Index = 0;
	const double TurnInEnd = DoggoModelIn + DoggoModelTurn;
	const double LookEnd = TurnInEnd + DoggoModelLook;
	const double TurnOutEnd = LookEnd + DoggoModelTurn;
	if (T < DoggoModelIn)
	{
		const float A = float(T / DoggoModelIn);
		X = FMath::Lerp(OffLeft, Middle, A * (2.f - A)); // slows down before it stops
		Index = int32(T * double(WalkFps)) % NumWalk;
	}
	else if (T < TurnInEnd)
	{
		Index = NumWalk + FMath::Min(int32((T - DoggoModelIn) / DoggoModelTurn * NumTurn), NumTurn - 1);
	}
	else if (T < LookEnd)
	{
		Index = NumWalk + NumTurn + FMath::Min(int32((T - TurnInEnd) * double(DoggoLookFps)), NumLook - 1);
	}
	else if (T < TurnOutEnd)
	{
		Index = NumWalk + (NumTurn - 1 - FMath::Min(int32((T - LookEnd) / DoggoModelTurn * NumTurn), NumTurn - 1));
	}
	else
	{
		const double W = T - TurnOutEnd;
		const float A = float(W / DoggoModelOut);
		X = FMath::Lerp(Middle, OffRight, A * A); // speeds up as it leaves
		Index = int32(W * double(WalkFps)) % NumWalk;
	}

	FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1,
		AllottedGeometry.ToPaintGeometry(FVector2f(DrawW, DrawH), FSlateLayoutTransform(FVector2f(X, Area.Y - DrawH - 2.f))),
		&FrameBrushes[Index], ESlateDrawEffect::None, InWidgetStyle.GetColorAndOpacityTint());
	return LayerId + 1;
}

int32 SPTDoggo::PaintIcon(double T, const FGeometry& AllottedGeometry, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle) const
{
	if (T >= DoggoIconTotal || !IconTexture.IsValid()) return LayerId;
	const FVector2f Area = AllottedGeometry.GetLocalSize();
	const float Size = DoggoIconSize;
	const float OffLeft = -Size - 4.f;              // fully outside the left edge
	const float OffRight = Area.X + 4.f;            // fully outside the right edge
	const float Middle = (Area.X - Size) * 0.5f;    // where it stops

	float X = OffLeft, Hop = 0.f, Scale = 1.f, Tilt = 0.f;
	bool bWalking = false;
	double Walk = 0.0;  // time used for the step bob

	if (T < DoggoIconIn)
	{
		const float A = float(T / DoggoIconIn);
		X = FMath::Lerp(OffLeft, Middle, 1.f - (1.f - A) * (1.f - A)); // slows down before it stops
		bWalking = true;
		Walk = T;
	}
	else if (T < DoggoIconIn + DoggoIconLook)
	{
		const float A = float((T - DoggoIconIn) / DoggoIconLook);
		X = Middle;
		// small hop right after stopping, then it leans toward the player (a bit bigger) and back
		if (A < 0.15f) Hop = FMath::Sin(A / 0.15f * PI) * 10.f;
		Scale = 1.f + 0.12f * FMath::Sin(FMath::Clamp((A - 0.15f) / 0.85f, 0.f, 1.f) * PI);
		Tilt = 3.f * FMath::Sin(FMath::Clamp((A - 0.3f) / 0.5f, 0.f, 1.f) * 2.f * PI); // curious head tilt
	}
	else
	{
		const double W = T - DoggoIconIn - DoggoIconLook;
		const float A = float(W / DoggoIconOut);
		X = FMath::Lerp(Middle, OffRight, A * A); // speeds up as it leaves
		bWalking = true;
		Walk = W;
	}

	if (bWalking)
	{
		const float Step = float(Walk * 2.0 * PI * 2.6); // 2.6 steps per second
		Hop = FMath::Abs(FMath::Sin(Step)) * 5.f;
		Tilt = FMath::Sin(Step) * 4.f;
	}

	// the icon looks to one side: mirror it so it looks to the right (where it walks)
	const float FlipX = (bDoggoIconLooksLeft ? -1.f : 1.f) * Scale;
	const float Rad = FMath::DegreesToRadians(Tilt);
	const float C = FMath::Cos(Rad), S = FMath::Sin(Rad);
	const FSlateRenderTransform Render(TMatrix2x2<float>(FlipX * C, FlipX * S, -Scale * S, Scale * C));

	const float Y = Area.Y - Size - Hop;
	const FGeometry Child = AllottedGeometry.MakeChild(FVector2f(Size, Size), FSlateLayoutTransform(FVector2f(X, Y)),
		Render, FVector2f(0.5f, 1.f)); // pivot: feet
	FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1, Child.ToPaintGeometry(), &IconBrush,
		ESlateDrawEffect::None, InWidgetStyle.GetColorAndOpacityTint());
	return LayerId + 1;
}
