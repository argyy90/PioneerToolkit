#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/FGInteractWidget.h"
#include "PTNodeUpgrade.h"
#include "PTNodeUpgradeUI.generated.h"

class AFGCharacterPlayer;
class AFGPlayerController;
class AFGResourceNode;
class UNativeWidgetHost;
class UTexture2D;
class URichTextBlock;
class SVerticalBox;
struct FSlateBrush;

/**
 * Node upgrade window, in the toolkit's look. Pushed into the game UI like a building window
 * (cursor, no movement, Esc closes); the node upgrade key closes it too.
 */
UCLASS()
class PIONEERTOOLKIT_API UPTNodeUpgradeWindow : public UFGInteractWidget
{
	GENERATED_BODY()

public:
	UPTNodeUpgradeWindow(const FObjectInitializer& ObjectInitializer);

	static UPTNodeUpgradeWindow* Open(AFGPlayerController* PC, AFGCharacterPlayer* Character, AFGResourceNode* Node);
	static bool IsAnyOpen();
	static void CloseAny();
	/** seconds since a window was closed (the key that closed it must not open it again) */
	static double SecondsSinceClose();
	void Close();

	virtual void OnEscapePressed_Implementation() override;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeDestruct() override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual bool NativeCanCallInit() override { return true; } // no interact object needed

private:
	TSharedRef<SWidget> BuildWindow();
	void Refresh();
	/** fills the window from Preview (after the local preview, or the server's for a joined client) */
	void ApplyPreview();
	void Change(bool bUp);
public:
	/** multiplayer, joined client: the server's answers for the open window */
	static void ReceivePreview(AFGResourceNode* Node, const FPTNodePreview& Preview);
	static void ReceiveResult(AFGResourceNode* Node, EPTNodeResult Result, bool bUp, EResourcePurity NewPurity);
private:
	void AddCostLine(TSubclassOf<UFGItemDescriptor> Item, int32 Need, int32 Have);
	void AddRefundLine(TSubclassOf<UFGItemDescriptor> Item, int32 Amount);
	const FSlateBrush* ItemBrush(TSubclassOf<UFGItemDescriptor> Item, bool bBig);
	FLinearColor Accent() const;

	TWeakObjectPtr<AFGResourceNode> Node;
	TWeakObjectPtr<AFGCharacterPlayer> Character;
	TWeakObjectPtr<AFGPlayerController> PlayerController;
	FDelegateHandle ChangedHandle;
	bool bPushed = false;
	bool bClosing = false;

	FPTNodePreview Preview;
	FText Status;
	bool bStatusError = false;

	TSharedPtr<SVerticalBox> CostList;
	TSharedPtr<SVerticalBox> RefundList;
	TSharedPtr<FSlateBrush> ResourceBrush;
	TArray<TSharedPtr<FSlateBrush>> LineBrushes;

	UPROPERTY(Transient)
	TObjectPtr<UNativeWidgetHost> Host;

	/** icons in use (keeps the textures loaded) */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTexture2D>> Textures;
};

/**
 * "Press [Y] to upgrade this node" line under the game's look-at prompt. Built from copies of the prompt's own
 * pieces, so it looks like the game's line. The key text is set for every row at once.
 */
UCLASS()
class PIONEERTOOLKIT_API UPTNodeHintRow : public UUserWidget
{
	GENERATED_BODY()

public:
	/** empty = hidden */
	static void SetKey(const FText& KeyName);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

private:
	void Build();
	void Show();

	UPROPERTY(Transient)
	TObjectPtr<URichTextBlock> TextBefore;
	UPROPERTY(Transient)
	TObjectPtr<URichTextBlock> TextKey;
	UPROPERTY(Transient)
	TObjectPtr<URichTextBlock> TextAfter;
};
