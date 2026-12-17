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
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual ~SPTNotices() override;

	void Push(const FPTNotice& Notice);
	/** all toasts go at once (switched off, world ends) */
	void ClearAll();

private:
	struct FEntry
	{
		TSharedPtr<SWidget> Widget;
		TSharedPtr<STextBlock> Title;
		TSharedPtr<STextBlock> Body;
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
