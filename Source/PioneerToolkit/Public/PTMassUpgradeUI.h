#pragma once

#include "CoreMinimal.h"
#include "UI/FGInteractWidget.h"
#include "PTMassUpgrade.h"
#include "PTMassUpgradeUI.generated.h"

class AFGBuildable;
class AFGCharacterPlayer;
class AFGPlayerController;
class UNativeWidgetHost;
class UTexture2D;
class SVerticalBox;
struct FSlateBrush;

/** Mass upgrade window: groups of connected parts, a new tier per group, cost and refund, upgrade / to-do list */
UCLASS()
class PIONEERTOOLKIT_API UPTMassUpgradeWindow : public UFGInteractWidget
{
	GENERATED_BODY()

public:
	UPTMassUpgradeWindow(const FObjectInitializer& ObjectInitializer);

	static UPTMassUpgradeWindow* Open(AFGPlayerController* PC, AFGCharacterPlayer* Character, AFGBuildable* Start);
	static bool IsAnyOpen();
	/** multiplayer, joined client: the server's answer to the upgrade */
	static void ReceiveResult(const FText& Line, bool bError);
	void Close();

	virtual void OnEscapePressed_Implementation() override;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual bool NativeCanCallInit() override { return true; }

private:
	TSharedRef<SWidget> BuildWindow();
	void Rescan();
	void Refresh();
	TSharedRef<SWidget> MakeGroupCard(int32 Index);
	TSharedRef<SWidget> MakeCostCard();
	TSharedRef<SWidget> MakeCheck(const FText& Label, TFunction<bool()> Get, TFunction<void()> Toggle);
	const FSlateBrush* ItemBrush(TSubclassOf<class UFGItemDescriptor> Item);
	FLinearColor Accent() const;

	TWeakObjectPtr<AFGCharacterPlayer> Character;
	TWeakObjectPtr<AFGPlayerController> PlayerController;
	bool bPushed = false;
	bool bClosing = false;
	bool bRefreshPending = false;
	bool bRescanPending = false;
	/** joined client: rescan a moment after the server's answer (the new parts arrive by replication) */
	double RescanAt = 0.0;
	FVector LastStartLocation = FVector::ZeroVector;

	FPTMassScan Scan;
	FPTMassCost Cost;
	FText Status;
	bool bStatusError = false;

	TSharedPtr<class SBox> BodyHolder;
	bool bDragging = false;
	FVector2D DragStartCursor = FVector2D::ZeroVector;
	FVector2D DragStartOffset = FVector2D::ZeroVector;
	TArray<TSharedPtr<FSlateBrush>> Brushes;

	UPROPERTY(Transient)
	TObjectPtr<UNativeWidgetHost> Host;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTexture2D>> Textures;
};
