#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateBrush.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SCompoundWidget.h"

class STextBlock;

/** Everything the "Machine inspect" window shows, as finished texts (empty = that line is not there) */
struct FPTInspectView
{
	struct FLine
	{
		FText Label;
		FText Value;
		/** item icon (shown as it is) ... */
		class UTexture2D* Item = nullptr;
		/** ... or an icon of the toolkit (Resources/Icons), tinted like a label */
		const TCHAR* Icon = nullptr;
	};
	FText Title;
	FText Tier;
	TArray<FLine> Stats;
	TArray<FLine> Inputs;
	TArray<FLine> Outputs;
	FText Status;
	FLinearColor StatusColor = FLinearColor::White;
};

/** "Machine inspect" window on the HUD. All lines are built once, SetView only changes texts and hides unused lines.
    Clicks go through, except while it is being placed (its side panel in the menu is open): then it can be dragged. */
class SPTInspect : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPTInspect) {}
		/** line on top, outline while placing (menu color) */
		SLATE_ATTRIBUTE(FLinearColor, Accent)
		/** how dark the background is, 0..1 */
		SLATE_ATTRIBUTE(float, BgOpacity)
		/** top left corner (Slate units from the top left of the screen); X < 0: default place */
		SLATE_ARGUMENT(FVector2D, Pos)
		/** the player moved the window (drag released) or put it back (right click): save it */
		SLATE_ARGUMENT(TFunction<void(FVector2D)>, OnMoved)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	void SetView(const FPTInspectView& View);
	void SetShown(bool bOn);
	void SetPlacing(bool bOn);
	void SetPos(FVector2D NewPos);

	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;

private:
	struct FRow
	{
		TSharedPtr<SWidget> Root;
		TSharedPtr<class SImage> Image;
		TSharedPtr<FSlateBrush> Brush;
		/** keeps the shown item icon loaded */
		TStrongObjectPtr<UObject> Shown;
		TSharedPtr<STextBlock> Label;
		TSharedPtr<STextBlock> Value;
	};
	TSharedRef<SWidget> MakeRows(TArray<FRow>& Rows, int32 Count);
	static void SetRows(TArray<FRow>& Rows, const TArray<FPTInspectView::FLine>& Lines);
	static void SetTextIfNew(const TSharedPtr<STextBlock>& Block, const FText& Text);
	/** the place on the screen, never outside of it */
	FVector2D GetPanelPos() const;
	FVector2D ClampToScreen(FVector2D P, FVector2D Screen) const;
	void UpdateVisibility();

	TAttribute<FLinearColor> Accent;
	TAttribute<float> BgOpacity;
	FVector2D Pos = FVector2D(-1.0, -1.0);
	TFunction<void(FVector2D)> OnMoved;
	bool bShown = false;
	bool bPlacing = false;
	bool bDragging = false;
	FVector2D DragStartMouse = FVector2D::ZeroVector;
	FVector2D DragStartPos = FVector2D::ZeroVector;

	TSharedPtr<SWidget> Panel;
	TSharedPtr<SWidget> Hint;
	TSharedPtr<STextBlock> TitleText;
	TSharedPtr<STextBlock> TierText;
	TSharedPtr<SWidget> Body;
	TSharedPtr<SWidget> InputBox;
	TSharedPtr<SWidget> OutputBox;
	TSharedPtr<SWidget> StatusBox;
	TSharedPtr<STextBlock> StatusText;
	TSharedPtr<class SImage> StatusDot;
	TArray<FRow> StatRows;
	TArray<FRow> InputRows;
	TArray<FRow> OutputRows;
};
