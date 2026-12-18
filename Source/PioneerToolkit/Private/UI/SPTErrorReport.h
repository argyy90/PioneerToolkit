#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class SMultiLineEditableTextBox;

/**
 * Error report popup (PTErrorReport.h): centered window above everything of the toolkit, with the report
 * (read only, selectable), "Copy report", "Open GitHub issues" and close. Collapsed while closed.
 * Input (cursor, focus) is handled by APTSubsystem::ShowErrorReport / OnErrorReportClosed.
 */
class SPTErrorReport : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPTErrorReport) {}
		SLATE_ATTRIBUTE(FLinearColor, Accent)
		/** X, Close button or Escape */
		SLATE_EVENT(FSimpleDelegate, OnClosed)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	void Open(const FString& Report, bool bCrash);
	/** new text while open (more errors came in) */
	void SetReport(const FString& Report);
	void Close();
	bool IsOpen() const { return bOpen; }
	bool IsCrash() const { return bCrash; }
	/** keyboard focus or mouse capture in this window: the menu must not take its input back */
	bool OwnsInput() const;

	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

private:
	FReply OnCopy();
	TSharedRef<SWidget> MakeWindowButton(const FText& Label, const FText& Tooltip, TFunction<FReply()> OnClick, TAttribute<FText> DynamicLabel = TAttribute<FText>());

	TAttribute<FLinearColor> Accent;
	FSimpleDelegate OnClosed;
	TSharedPtr<SMultiLineEditableTextBox> ReportBox;
	FString Report;
	FString SavedPath;
	bool bOpen = false;
	bool bCrash = false;
	double CopiedTime = -100.0;
};
