#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Styling/SlateTypes.h"
#include "PTSettings.h"

class APTSubsystem;
class SEditableTextBox;
class SScrollBox;
class SVerticalBox;
struct FPTChatLine;

/**
 * Toolkit chat window (bottom left). Closed: the newest lines fade out after a few seconds.
 * Open (Enter): dark window with the whole history, input line, Up/Down = previous inputs.
 */
class SPTChat : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPTChat) {}
		SLATE_ARGUMENT(APTSubsystem*, Subsystem)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual FReply OnPreviewKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

	void SetOpen(bool bInOpen);
	void FocusInput();
	TSharedRef<SWidget> GetInput() const;

private:
	void Rebuild();
	void ShowHistoryEntry(int32 Direction);
	FLinearColor GetAccent() const;
	const FPTSettings* GetSet() const;
	/** seconds a line stays in the closed chat (very large = always) */
	double GetShowSeconds() const;
	bool IsLineFiltered(const FPTChatLine& Line) const;
	/** preview from the menu (closed chat shown completely, with a frame) */
	bool IsPreview() const;
	bool CanDrag() const;
	FReply StartDrag(const FPointerEvent& MouseEvent);
	void AddLineRow(const FPTChatLine& Line, int32 Size, bool bTimestamps);

	TWeakObjectPtr<APTSubsystem> Subsystem;
	TSharedPtr<SEditableTextBox> Input;
	TSharedPtr<SScrollBox> Scroll;
	TSharedPtr<SVerticalBox> Lines;
	/** styles of the selectable message text (set in Rebuild) */
	FTextBlockStyle NormalTextStyle;
	FTextBlockStyle SystemTextStyle;
	int32 BuiltRevision = -1;
	bool bOpen = false;
	/** -1 = not browsing the history, otherwise index into the history */
	int32 HistoryIndex = -1;
	FText Draft;
	/** frames since opening: the opening key's character is removed from the input */
	int32 OpenFrames = 0;

	TSharedPtr<class SBox> ChatBox;
	/** top left of the chat on screen (local units) */
	FVector2D ScreenPos = FVector2D(24.f, 400.f);
	/** settings the rows were built with */
	int32 BuiltFontSize = -1;
	bool bBuiltTimestamps = true;
	bool bBuiltHideSystem = false;
	bool bBuiltPreview = false;
	/** some line is visible in the closed chat right now (for the background) */
	bool bAnyLineVisible = false;
	bool bDragging = false;
	FVector2D DragStartCursor = FVector2D::ZeroVector;
	FVector2D DragStartPos = FVector2D::ZeroVector;
};
