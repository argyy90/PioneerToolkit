#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Styling/SlateBrush.h"
#include "UObject/StrongObjectPtr.h"

class SVerticalBox;
class STextBlock;

/** One game message in the toolkit's look (top left notifications of the game, autosave) */
struct FPTNotice
{
	FText Title;
	FText Body;
	/** icon of the game's notification (brush of its image); no resource = no icon */
	FSlateBrush Icon;
	/** seconds it stays (the game's duration when known) */
	float Seconds = 6.f;
	/** a notice with the same key replaces the shown one instead of stacking (autosave countdown) */
	FName Key;
	/** instead of Body: one line of colored pieces (teleport request: accept green, decline red) */
	struct FPart
	{
		FText Text;
		FLinearColor Color = FLinearColor::White;
	};
	TArray<FPart> Parts;
};

/** "Own notifications" (Display page): the game's messages at the top left, shown as toolkit toasts instead.
    A stack at the top left of the screen, newest at the bottom; each slides in, stays and fades out.
    Runs only while a toast is shown or moving (Slate pre-tick, like the playtime popup); clicks go through. */
class SPTNotices : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPTNotices) {}
		/** stripe on the left of each toast (menu color) */
		SLATE_ATTRIBUTE(FLinearColor, Accent)
		/** top left corner of the stack (Slate units from the top left of the screen); X < 0: default place */
		SLATE_ARGUMENT(FVector2D, Pos)
		/** the player moved the stack (drag released) or put it back (right click): save it */
		SLATE_ARGUMENT(TFunction<void(FVector2D)>, OnMoved)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual ~SPTNotices() override;

	void Push(const FPTNotice& Notice);
	/** the toast with this key fades out now (a teleport request was answered) */
	void Close(FName Key);
	/** all toasts go at once (switched off, world ends) */
	void ClearAll();
	/** placing: a sample toast shows where they come and can be dragged with the mouse */
	void SetPlacing(bool bOn);
	bool IsPlacing() const { return bPlacing; }

	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;

private:
	FMargin GetStackPadding() const;
	FVector2D GetStackPos() const;
	bool IsOverSample(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) const;
	void UpdateVisibility();

	TSharedPtr<SWidget> Sample;
	FVector2D Pos = FVector2D(-1.0, -1.0);
	TFunction<void(FVector2D)> OnMoved;
	bool bPlacing = false;
	bool bDragging = false;
	FVector2D DragStartMouse = FVector2D::ZeroVector;
	FVector2D DragStartPos = FVector2D::ZeroVector;

	struct FEntry
	{
		TSharedPtr<SWidget> Widget;
		TSharedPtr<STextBlock> Title;
		TSharedPtr<STextBlock> Body;
		/** the colored pieces of FPTNotice::Parts (same count on an update: only their texts change) */
		TArray<TSharedPtr<STextBlock>> Parts;
		TSharedPtr<FSlateBrush> Brush;
		/** keeps the icon texture loaded while it is shown */
		TStrongObjectPtr<UObject> IconObject;
		FName Key;
		double CloseAt = 0.0;
		float Anim = 0.f; // 0 = hidden, 1 = fully shown
		bool bClosing = false;
	};

	void OnSlatePreTick(float DeltaTime);
	void SetPreTick(bool bOn);
	static void ApplyVisual(const FEntry& Entry);

	TAttribute<FLinearColor> Accent;
	TSharedPtr<SVerticalBox> Box;
	TArray<TSharedPtr<FEntry>> Entries;
	FDelegateHandle PreTickHandle;
};
