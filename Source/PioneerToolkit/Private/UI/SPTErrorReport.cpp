#include "UI/SPTErrorReport.h"
#include "UI/PTTheme.h"

#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"
#include "HAL/PlatformApplicationMisc.h"
#include "HAL/PlatformProcess.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#include "PTErrorReport.h"
#include "PTLog.h"
#include "UI/PTStyle.h"

#define LOCTEXT_NAMESPACE "PioneerToolkit"

using namespace PTStyle;

void SPTErrorReport::Construct(const FArguments& InArgs)
{
	Accent = InArgs._Accent;
	OnClosed = InArgs._OnClosed;
	SetVisibility(EVisibility::Collapsed);

	auto AccentColor = [this]() { return FSlateColor(PTTheme::Readable(Accent.IsSet() ? Accent.Get() : DefaultAccent)); };

	SAssignNew(ReportBox, SMultiLineEditableTextBox).Style(&TextBoxStyle())
		.IsReadOnly(true)
		.AutoWrapText(false)
		.Font(FCoreStyle::GetDefaultFontStyle("Mono", FontSize::Small))
		.BackgroundColor(FSlateColor(ControlBg))
		.ForegroundColor(FSlateColor(TextNormal))
		.Padding(FMargin(8.f, 6.f));

	TSharedRef<SWidget> Window =
		SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(WindowOutline)).Padding(1.f)
		// clicks on the window stay here (not on the game or the menu below)
		.OnMouseButtonDown_Lambda([](const FGeometry&, const FPointerEvent&) { return FReply::Handled(); })
		[
			SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(ContentBg)).Padding(0.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[MakeTopLine()]
				// title line
				+ SVerticalBox::Slot().AutoHeight().Padding(16.f, 10.f, 12.f, 6.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(STextBlock).Font(Font(FontSize::Display, true)).ColorAndOpacity(FSlateColor(TextTitle))
						.Text_Lambda([this]() { return bCrash ? LOCTEXT("ErrReportTitleCrash", "Pioneer Toolkit crashed last time") : LOCTEXT("ErrReportTitle", "Pioneer Toolkit ran into an error"); })
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						MakeCloseButton([this]() { Close(); }, LOCTEXT("ErrReportClose", "Close"), FontSize::Title)
					]
				]
				// what to do with it
				+ SVerticalBox::Slot().AutoHeight().Padding(16.f, 0.f, 16.f, Spacing::Section)
				[
					SNew(STextBlock).Font(Font(FontSize::Body)).ColorAndOpacity(FSlateColor(TextNormal)).AutoWrapText(true)
					.Text(LOCTEXT("ErrReportBody", "Please copy this report and send it to the mod author: open an issue on GitHub and paste it there. A few words on what you were doing help a lot. Nothing is sent automatically."))
				]
				// the report
				+ SVerticalBox::Slot().AutoHeight().Padding(16.f, 0.f, 16.f, Spacing::Block)
				[
					SNew(SBox).HeightOverride(300.f)
					[
						ReportBox.ToSharedRef()
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(16.f, 0.f, 16.f, Spacing::Section)
				[
					SNew(STextBlock).Font(Font(FontSize::Tiny)).ColorAndOpacity(FSlateColor(TextDim)).AutoWrapText(true)
					.Text_Lambda([this]() { return SavedPath.IsEmpty() ? FText::GetEmpty() : FText::Format(LOCTEXT("ErrReportSaved", "Also saved as {0}"), FText::FromString(SavedPath)); })
					.Visibility_Lambda([this]() { return SavedPath.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
				]
				// buttons
				+ SVerticalBox::Slot().AutoHeight().Padding(16.f, 0.f, 16.f, 14.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 10.f, 0.f)
					[
						MakeWindowButton(FText::GetEmpty(), LOCTEXT("ErrReportCopyTip", "Puts the whole report on the clipboard (Ctrl+V to paste it)"), [this]() { return OnCopy(); },
							TAttribute<FText>::CreateLambda([this]() { return FPlatformTime::Seconds() - CopiedTime < 3.0 ? LOCTEXT("ErrReportCopied", "Copied!") : LOCTEXT("ErrReportCopy", "Copy report"); }))
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 10.f, 0.f)
					[
						MakeWindowButton(LOCTEXT("ErrReportIssues", "Open GitHub issues"), LOCTEXT("ErrReportIssuesTip", "Opens the mod's issue page in your browser"), []()
						{
							FPlatformProcess::LaunchURL(PTErrorReport::IssuesUrl(), nullptr, nullptr);
							return FReply::Handled();
						})
					]
					+ SHorizontalBox::Slot().FillWidth(1.f)
					+ SHorizontalBox::Slot().AutoWidth()
					[
						MakeWindowButton(LOCTEXT("ErrReportClose", "Close"), FText::GetEmpty(), [this]() { Close(); return FReply::Handled(); })
					]
				]
			]
		];

	ChildSlot
	.HAlign(HAlign_Center)
	.VAlign(VAlign_Center)
	[
		SNew(SBox).WidthOverride(720.f)
		[
			SNew(SOverlay)
			+ SOverlay::Slot()[Window]
			// thin accent line on the left, like the toolkit's toasts
			+ SOverlay::Slot().HAlign(HAlign_Left).Padding(1.f, 3.f, 0.f, 1.f)
			[
				SNew(SBox).WidthOverride(3.f)
				[
					SNew(SBorder).BorderImage(White()).BorderBackgroundColor_Lambda(AccentColor)
				]
			]
		]
	];
}

TSharedRef<SWidget> SPTErrorReport::MakeWindowButton(const FText& Label, const FText& Tooltip, TFunction<FReply()> OnClick, TAttribute<FText> DynamicLabel)
{
	return SNew(SBox).HeightOverride(30.f).MinDesiredWidth(150.f)
		[
			SNew(SButton)
			.ButtonStyle(&DarkButton())
			.IsFocusable(false)
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			.ContentPadding(FMargin(12.f, 0.f))
			.ToolTipText(Tooltip)
			.OnClicked_Lambda([OnClick]() { return OnClick(); })
			[
				SNew(STextBlock).Font(Font(FontSize::Large, true)).ColorAndOpacity(FSlateColor(TextTitle))
				.Text(DynamicLabel.IsSet() ? DynamicLabel : TAttribute<FText>(Label))
			]
		];
}

void SPTErrorReport::Open(const FString& InReport, bool bInCrash)
{
	bOpen = true;
	bCrash = bInCrash;
	CopiedTime = -100.0;
	SetReport(InReport);
	SetVisibility(EVisibility::SelfHitTestInvisible); // only the window takes clicks
}

void SPTErrorReport::SetReport(const FString& InReport)
{
	Report = InReport;
	SavedPath = PTErrorReport::SaveToFile(Report);
	if (ReportBox.IsValid()) ReportBox->SetText(FText::FromString(Report));
}

void SPTErrorReport::Close()
{
	if (!bOpen) return;
	bOpen = false;
	SetVisibility(EVisibility::Collapsed);
	OnClosed.ExecuteIfBound();
}

FReply SPTErrorReport::OnCopy()
{
	FPlatformApplicationMisc::ClipboardCopy(*Report);
	CopiedTime = FPlatformTime::Seconds();
	UE_LOG(LogPioneerToolkit, Display, TEXT("Error report: copied to the clipboard"));
	return FReply::Handled();
}

FReply SPTErrorReport::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::Escape)
	{
		Close();
		return FReply::Handled();
	}
	// Ctrl+C with nothing selected: the whole report
	if (InKeyEvent.GetKey() == EKeys::C && InKeyEvent.IsControlDown()) return OnCopy();
	return FReply::Handled(); // keys stay here (no game actions while the window is up)
}

bool SPTErrorReport::OwnsInput() const
{
	if (!bOpen || !FSlateApplication::IsInitialized()) return false;
	if (HasAnyUserFocusOrFocusedDescendants()) return true;
	const TSharedPtr<FSlateUser> User = FSlateApplication::Get().GetCursorUser();
	int32 Guard = 0;
	for (TSharedPtr<SWidget> W = User.IsValid() ? User->GetCursorCaptor() : nullptr; W.IsValid() && Guard++ < 64; W = W->GetParentWidget())
	{
		if (W.Get() == this) return true;
	}
	return false;
}

#undef LOCTEXT_NAMESPACE
