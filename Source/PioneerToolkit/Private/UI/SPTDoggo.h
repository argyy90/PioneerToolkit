#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/WeakObjectPtr.h"

class UTexture2D;
class UWorld;
class AActor;
class USkeletalMesh;
class USkeletalMeshComponent;
class USceneCaptureComponent2D;
class UTextureRenderTarget2D;
class UAnimSequenceBase;
class UAkAudioEvent;

/** Easter egg: a Lizard Doggo walks in along the bottom edge of the menu, stops, looks at the player and walks out on the right.
    On the first play the game's own 3D model and animations (Walk, Idle_attention) are rendered once into small pictures
    (a scene capture far above the player, about one second, then removed again). After that it only shows those pictures.
    If that fails, the game's Lizard Doggo icon walks instead.
    Costs nothing while idle: OnPaint returns at once, and the active timer runs only while it bakes or plays. */
class SPTDoggo : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SPTDoggo) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual ~SPTDoggo() override;

	/** start the walk (ignored while it already bakes or plays); World = where the model is rendered on the first play */
	void Play(UWorld* World);

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1.f, 104.f); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	enum class EStage : uint8 { Idle, Loading, Prestream, Baking, Playing };
	enum class EMode : uint8 { None, Model, Icon };

	/** one picture to render: animation, time in it, turn of the model */
	struct FShot
	{
		UAnimSequenceBase* Anim = nullptr;
		float Time = 0.f;
		float Yaw = 0.f;
	};

	EActiveTimerReturnType OnTimer(double InCurrentTime, float InDeltaTime);
	void OnAssetsLoaded();
	bool SetUpCapture();
	void BakeShot(const FShot& Shot);
	void FinishBake();
	void CleanUpCapture();
	void StartIconFallback();
	void StartPlaying();
	void EnsureTimer();

	int32 PaintModel(double T, const FGeometry& AllottedGeometry, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle) const;
	int32 PaintIcon(double T, const FGeometry& AllottedGeometry, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle) const;

	EStage Stage = EStage::Idle;
	EMode Mode = EMode::None;
	bool bTimerActive = false;
	double StartTime = 0.0;
	double StageTime = 0.0;
	TWeakObjectPtr<UWorld> TargetWorld;

	// loaded game assets (kept while baking)
	TStrongObjectPtr<USkeletalMesh> MeshAsset;
	TStrongObjectPtr<UAnimSequenceBase> WalkAnim;
	TStrongObjectPtr<UAnimSequenceBase> LookAnim;

	// capture rig (exists only while baking)
	TWeakObjectPtr<AActor> RigActor;
	TWeakObjectPtr<USkeletalMeshComponent> RigMesh;
	TWeakObjectPtr<USceneCaptureComponent2D> RigCapture;
	TStrongObjectPtr<UTextureRenderTarget2D> RigTarget;
	UAnimSequenceBase* RigCurrentAnim = nullptr;
	TArray<FShot> Shots;
	int32 NextShot = 0;
	/** rendered pictures (linear color, straight alpha), before they become textures */
	TArray<TArray<FLinearColor>> RawFrames;

	// finished pictures: walk cycle, turn to the player, looking, in this order
	TArray<TStrongObjectPtr<UTexture2D>> FrameTextures;
	TArray<FSlateBrush> FrameBrushes;
	int32 NumWalk = 0, NumTurn = 0, NumLook = 0;
	float WalkFps = 20.f;
	FVector2f FrameSize = FVector2f(1.f, 1.f);

	// the doggo's friendly sound, played once when it looks at the player (not positional)
	TStrongObjectPtr<UAkAudioEvent> HelloSound;
	bool bHelloPlayed = false;
	void PlayHello();

	// icon fallback
	TStrongObjectPtr<UTexture2D> IconTexture;
	FSlateBrush IconBrush;
};
