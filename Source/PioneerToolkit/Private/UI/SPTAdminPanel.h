#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class APTSubsystem;
class SWidgetSwitcher;

/**
 * "Player permissions (Admin Panel)" (1.1.9): own window, opened from the purple line at the bottom of the menu by
 * the host (or a server admin on a dedicated server); the menu is hidden meanwhile. Same pages and card titles as
 * the menu, two buttons per option: "Only me" (the admin only, purple for the players) or "Players" (everyone).
 * The window can be moved by its title line.
 */
class SPTAdminPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPTAdminPanel) {}
		SLATE_ARGUMENT(APTSubsystem*, Subsystem)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply OnPreviewKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

	void Open();
	void Close();
	bool IsOpen() const { return bOpen; }
	/** keyboard focus or mouse capture is in this window: the menu must not take its input back */
	bool OwnsInput() const;

private:
	TSharedRef<SWidget> MakePage(int32 Page);
	TSharedRef<SWidget> MakeRow(uint8 Perm, const FText& Label, bool bWorld);
	TSharedRef<SWidget> MakeScopeButton(uint8 Perm, bool bPlayers, const FText& Tooltip);
	TSharedRef<SWidget> MakePageButton(int32 Page);
	TSharedRef<SWidget> MakeWideButton(const FText& Label, TFunction<void()> OnClick, const FText& Tooltip);
	bool IsAllowed(uint8 Perm) const;
	void SetAllowed(uint8 Perm, bool bAllowed);
	FLinearColor Accent() const;
	FReply StartDrag(const FPointerEvent& MouseEvent);

	TWeakObjectPtr<APTSubsystem> Subsystem;
	TSharedPtr<SWidgetSwitcher> Pages;
	int32 ActivePage = 0;
	bool bOpen = false;
	FVector2D AreaPos = FVector2D::ZeroVector;
	FVector2D AreaSize = FVector2D(1180.f, 640.f);
	bool bPlaced = false;       // moved by the player: keep the position (else centered)
	bool bDragging = false;
	bool bCapturingKey = false; // the panel's own key: waiting for the next key press
	FText KeyMessage;
	double KeyMessageTime = 0.0;
	TSharedRef<SWidget> MakeKeyBox();
	FVector2D DragStartCursor = FVector2D::ZeroVector;
	FVector2D DragStartPos = FVector2D::ZeroVector;
};
