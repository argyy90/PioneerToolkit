#include "UI/SPTActivityLog.h"
#include "UI/PTTheme.h"

#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"
#include "HAL/PlatformApplicationMisc.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SCanvas.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Views/STableRow.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"

#include "PTActivity.h"
#include "PTLog.h"
#include "PTSubsystem.h"
#include "UI/PTStyle.h"

#define LOCTEXT_NAMESPACE "PioneerToolkit"

using namespace PTStyle;

namespace
{
	constexpr double ActLog_ActivityRequestSeconds = 2.0;
	constexpr float ActLog_ColTime = 92.f;
	constexpr float ActLog_ColWho = 150.f;

	const FTableRowStyle& ActLog_ActivityRowStyle()
	{
		static FTableRowStyle Style = []()
		{
			FTableRowStyle S = FCoreStyle::Get().GetWidgetStyle<FTableRowStyle>("TableView.Row");
			const FSlateNoResource None;
			S.SetEvenRowBackgroundBrush(None).SetOddRowBackgroundBrush(None)
				.SetEvenRowBackgroundHoveredBrush(None).SetOddRowBackgroundHoveredBrush(None)
				.SetActiveBrush(None).SetActiveHoveredBrush(None).SetInactiveBrush(None).SetInactiveHoveredBrush(None)
				.SetSelectorFocusedBrush(None);
			return S;
		}();
		return Style;
	}

	/** the entry's time in this computer's time zone */
	FDateTime ActLog_LocalTime(int64 UnixUtc)
	{
		return FDateTime::FromUnixTimestamp(UnixUtc) + (FDateTime::Now() - FDateTime::UtcNow());
	}

	/** 21:34:05, or 19.12. 21:34 for another day */
	FString ActLog_TimeString(int64 UnixUtc)
	{
		const FDateTime T = ActLog_LocalTime(UnixUtc);
		const FDateTime Today = FDateTime::Now();
		if (T.GetYear() == Today.GetYear() && T.GetDayOfYear() == Today.GetDayOfYear())
		{
			return FString::Printf(TEXT("%02d:%02d:%02d"), T.GetHour(), T.GetMinute(), T.GetSecond());
		}
		return FString::Printf(TEXT("%02d.%02d. %02d:%02d"), T.GetDay(), T.GetMonth(), T.GetHour(), T.GetMinute());
	}

	FLinearColor ActLog_TypeColor(uint8 Type, const FLinearColor& Accent)
	{
		switch ((EPTActivity)Type)
		{
		case EPTActivity::Join: return Good;
		case EPTActivity::Leave: return TextDim;
		case EPTActivity::Death: return Danger;
		case EPTActivity::Build: return FicsitOrange;
		case EPTActivity::Dismantle: return Warning;
		case EPTActivity::Purchase: return Good;
		case EPTActivity::Toolkit: return Accent;
		case EPTActivity::Denied: return Danger;
		case EPTActivity::Admin: return HostOnly;
		default: return TextNormal;
		}
	}
}

void SPTActivityLog::Construct(const FArguments& InArgs)
{
	Subsystem = InArgs._Subsystem;
	SetVisibility(EVisibility::Collapsed);

	SAssignNew(List, SListView<FItem>)
		.ListItemsSource(&Items)
		.SelectionMode(ESelectionMode::None)
		.OnGenerateRow(this, &SPTActivityLog::MakeRow);

	FMargin SearchPadding = FCoreStyle::Get().GetWidgetStyle<FEditableTextBoxStyle>("NormalEditableTextBox").Padding;
	SAssignNew(SearchBox, SEditableTextBox).Style(&TextBoxStyle())
		.HintText(LOCTEXT("ActSearch", "Search player or text"))
		.Font(Font(FontSize::Body))
		.Padding(SearchPadding)
		.BackgroundColor(FSlateColor(ControlBg))
		.ForegroundColor(FSlateColor(TextTitle))
		.OnTextChanged_Lambda([this](const FText& T)
		{
			Search = T.ToString().TrimStartAndEnd();
			bDirty = true;
		});

	const bool bHost = Subsystem.IsValid() && !Subsystem->IsJoinedClient();

	TSharedRef<SHorizontalBox> Toolbar = SNew(SHorizontalBox);
	Toolbar->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)[MakeFilterButton(FilterAll, LOCTEXT("ActFilterAll", "All"))];
	Toolbar->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)[MakeFilterButton(FilterPlayers, LOCTEXT("ActFilterPlayers", "Players"))];
	Toolbar->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)[MakeFilterButton(FilterBuilding, LOCTEXT("ActFilterBuilding", "Building"))];
	Toolbar->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)[MakeFilterButton(FilterToolkit, LOCTEXT("ActFilterToolkit", "Toolkit"))];
	Toolbar->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 12.f, 0.f)[MakeFilterButton(FilterAdmin, LOCTEXT("ActFilterAdmin", "Admin"))];
	Toolbar->AddSlot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, 0.f, 12.f, 0.f)[SNew(SBox).HeightOverride(26.f)[SearchBox.ToSharedRef()]];
	Toolbar->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, bHost ? 12.f : 0.f, 0.f)
	[
		SNew(SBox).MinDesiredWidth(70.f)
		[
			MakeSmallButton(LOCTEXT("ActCopy", "Copy"), LOCTEXT("ActCopyTip", "Copy the shown lines to the clipboard"), [this]() { CopyShown(); })
		]
	];
	if (bHost)
	{
		// the host's own settings (activityLog, activityLogBuild); on a dedicated server they are in its PioneerToolkit.json
		Toolbar->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)
		[
			MakeSmallButton(LOCTEXT("ActRecord", "Record"), LOCTEXT("ActRecordTip", "Record what the players do (saved in Saved/Logs/PioneerToolkit_Activity.log)"),
				[this]() { if (APTSubsystem* S = Subsystem.Get()) S->SetActivityLogEnabled(!S->GetSettings().bActivityLog); },
				[this]() { const APTSubsystem* S = Subsystem.Get(); return S && S->GetSettings().bActivityLog; })
		];
		Toolbar->AddSlot().AutoWidth().VAlign(VAlign_Center)
		[
			MakeSmallButton(LOCTEXT("ActRecordBuild", "Building"), LOCTEXT("ActRecordBuildTip", "Also record building and dismantling (summed up per player and building)"),
				[this]() { if (APTSubsystem* S = Subsystem.Get()) S->SetActivityLogBuild(!S->GetSettings().bActivityLogBuild); },
				[this]() { const APTSubsystem* S = Subsystem.Get(); return S && S->GetSettings().bActivityLogBuild; })
		];
	}

	const auto HeaderLabel = [](const FText& Text)
	{
		return SNew(STextBlock).Font(Font(FontSize::Small, true)).ColorAndOpacity(FSlateColor(TextMuted)).Text(Text);
	};

	TSharedRef<SWidget> Window =
		SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(WindowOutline)).Padding(1.f)
		.OnMouseButtonDown_Lambda([](const FGeometry&, const FPointerEvent&) { return FReply::Handled(); })
		[
			SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(ContentBg)).Padding(0.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[MakeTopLine()]
				// title line (drag to move): name, number of lines, state, close
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(FLinearColor::Transparent)).Padding(FMargin(16.f, 10.f, 12.f, 6.f))
					.Cursor(EMouseCursor::GrabHand)
					.OnMouseButtonDown_Lambda([this](const FGeometry&, const FPointerEvent& MouseEvent) { return StartDrag(MouseEvent); })
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
						[
							SNew(STextBlock).Font(Font(14, true)).ColorAndOpacity(FSlateColor(TextTitle)).Text(LOCTEXT("ActTitle", "Activity log"))
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 14.f, 0.f)
						[
							SNew(STextBlock).Font(Font(14, true))
							.ColorAndOpacity_Lambda([this]() { return FSlateColor(Accent()); })
							.Text_Lambda([this]() { return FText::AsNumber(Items.Num()); })
						]
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
						[
							SNew(STextBlock).Font(Font(FontSize::Small)).ColorAndOpacity(FSlateColor(Warning)).AutoWrapText(true)
							.Text_Lambda([this]() { return StatusText(); })
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							MakeCloseButton([this]() { if (APTSubsystem* S = Subsystem.Get()) S->CloseActivityLog(); else Close(); }, LOCTEXT("AltClose", "Close"), FontSize::Title)
						]
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(16.f, 0.f, 16.f, Spacing::Section)[Toolbar]
				// column titles
				+ SVerticalBox::Slot().AutoHeight().Padding(16.f, 0.f, 16.f, Spacing::Row)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(11.f, 0.f, 0.f, 0.f)[SNew(SBox).WidthOverride(ActLog_ColTime)[HeaderLabel(LOCTEXT("ActColTime", "Time"))]]
					+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(ActLog_ColWho)[HeaderLabel(LOCTEXT("ActColPlayer", "Player"))]]
					+ SHorizontalBox::Slot().FillWidth(1.f)[HeaderLabel(LOCTEXT("ActColWhat", "What happened"))]
				]
				+ SVerticalBox::Slot().FillHeight(1.f).Padding(16.f, 0.f, 16.f, 0.f)
				[
					SNew(SOverlay)
					+ SOverlay::Slot()[List.ToSharedRef()]
					+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
					[
						SNew(STextBlock).Font(Font(FontSize::Body)).ColorAndOpacity(FSlateColor(TextMuted))
						.Visibility_Lambda([this]() { return Items.Num() == 0 ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
						.Text_Lambda([this]() { return TotalShown > 0 ? LOCTEXT("ActNoMatch", "No line matches the filter.") : LOCTEXT("ActEmpty", "Nothing recorded yet."); })
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(16.f, Spacing::Block, 16.f, 12.f)
				[
					SNew(STextBlock).Font(Font(FontSize::Small)).ColorAndOpacity(FSlateColor(TextMuted)).AutoWrapText(true)
					.Text(LOCTEXT("ActInfo", "Recorded on the host or server while other players are in the game: joining, leaving, deaths, building, purchases, toolkit options of the players (also refused ones) and admin panel changes. The file is Saved/Logs/PioneerToolkit_Activity.log there."))
				]
			]
		];

	ChildSlot
	[
		SNew(SCanvas)
		.Visibility(EVisibility::SelfHitTestInvisible)
		+ SCanvas::Slot()
		.Position(TAttribute<FVector2D>::CreateLambda([this]() { return AreaPos; }))
		.Size(TAttribute<FVector2D>::CreateLambda([this]() { return AreaSize; }))
		[
			Window
		]
	];
}

FLinearColor SPTActivityLog::Accent() const
{
	const APTSubsystem* S = Subsystem.Get();
	return PTTheme::Readable(S ? S->GetSettings().Accent : DefaultAccent);
}

FText SPTActivityLog::StatusText() const
{
	if (CopiedUntil > FPlatformTime::Seconds()) return LOCTEXT("ActCopied", "Copied to the clipboard");
	const APTSubsystem* S = Subsystem.Get();
	if (!S) return FText::GetEmpty();
	if (bNoServerMod) return LOCTEXT("PlayerListNoServerModShort", "The server does not have Pioneer Toolkit");
	if (S->IsJoinedClient()) return FText::GetEmpty();
	if (!S->GetSettings().bActivityLog) return LOCTEXT("ActOffNote", "Recording is off");
	const UWorld* World = S->GetWorld();
	const AGameStateBase* GS = World ? World->GetGameState() : nullptr;
	if (GS && GS->PlayerArray.Num() <= 1) return LOCTEXT("ActAloneNote", "Recording starts when another player joins");
	return FText::GetEmpty();
}

TSharedRef<SWidget> SPTActivityLog::MakeFilterButton(int32 InFilter, const FText& Label)
{
	return MakeSmallButton(Label, FText::GetEmpty(), [this, InFilter]() { Filter = InFilter; bDirty = true; }, [this, InFilter]() { return Filter == InFilter; });
}

TSharedRef<SWidget> SPTActivityLog::MakeSmallButton(const FText& Label, const FText& Tooltip, TFunction<void()> OnClick, TFunction<bool()> IsOn)
{
	return SNew(SBox).HeightOverride(26.f)
		[
			SNew(SButton)
			.ButtonStyle(&DarkButton())
			.IsFocusable(false)
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			.ContentPadding(FMargin(10.f, 0.f))
			.ToolTipText(Tooltip)
			.OnClicked_Lambda([OnClick]() { OnClick(); return FReply::Handled(); })
			[
				SNew(STextBlock).Font(Font(FontSize::Small, true)).Text(Label)
				.ColorAndOpacity_Lambda([this, IsOn]() { return FSlateColor(IsOn && IsOn() ? Accent() : TextNormal); })
			]
		];
}

bool SPTActivityLog::Matches(const FPTActivityEntry& E) const
{
	switch (Filter)
	{
	case FilterPlayers: if (E.Type != (uint8)EPTActivity::Join && E.Type != (uint8)EPTActivity::Leave && E.Type != (uint8)EPTActivity::Death) return false; break;
	case FilterBuilding: if (E.Type != (uint8)EPTActivity::Build && E.Type != (uint8)EPTActivity::Dismantle && E.Type != (uint8)EPTActivity::Purchase) return false; break;
	case FilterToolkit: if (E.Type != (uint8)EPTActivity::Toolkit) return false; break;
	case FilterAdmin: if (E.Type != (uint8)EPTActivity::Denied && E.Type != (uint8)EPTActivity::Admin) return false; break;
	default: break;
	}
	if (Search.IsEmpty()) return true;
	return E.Who.Contains(Search) || PTActivity::Describe(E).ToString().Contains(Search);
}

void SPTActivityLog::Rebuild()
{
	bDirty = false;
	SeenRevision = PTActivity::GetRevision();
	const TArray<FPTActivityEntry>& All = PTActivity::GetShown();
	TotalShown = All.Num();
	Items.Reset();
	// newest first
	for (int32 i = All.Num() - 1; i >= 0; --i)
	{
		if (Matches(All[i])) Items.Add(MakeShared<FPTActivityEntry>(All[i]));
	}
	if (List.IsValid()) List->RequestListRefresh();
}

TSharedRef<ITableRow> SPTActivityLog::MakeRow(FItem Item, const TSharedRef<STableViewBase>& Owner)
{
	if (!Item.IsValid()) return SNew(STableRow<FItem>, Owner).Style(&ActLog_ActivityRowStyle()).ShowSelection(false)[SNullWidget::NullWidget];
	const FPTActivityEntry& E = *Item;
	const FLinearColor Color = ActLog_TypeColor(E.Type, Accent());
	const bool bBad = E.Type == (uint8)EPTActivity::Denied || E.Type == (uint8)EPTActivity::Death;
	return SNew(STableRow<FItem>, Owner)
		.Style(&ActLog_ActivityRowStyle())
		.ShowSelection(false)
		.Padding(FMargin(0.f, 0.f, 0.f, 1.f))
		[
			SNew(SBorder).BorderImage(RowBox()).BorderBackgroundColor(FSlateColor(ControlBg)).Padding(FMargin(0.f, 4.f, 8.f, 4.f))
			[
				SNew(SHorizontalBox)
				// kind of the line
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)
				[
					SNew(SBox).WidthOverride(3.f)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(Color))]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SBox).WidthOverride(ActLog_ColTime)
					[
						SNew(STextBlock).Font(Font(FontSize::Small)).ColorAndOpacity(FSlateColor(TextMuted)).Text(FText::FromString(ActLog_TimeString(E.Time)))
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SBox).WidthOverride(ActLog_ColWho).Padding(FMargin(0.f, 0.f, 8.f, 0.f))
					[
						SNew(STextBlock).Font(Font(FontSize::Body, true)).ColorAndOpacity(FSlateColor(TextTitle)).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
						.Text(FText::FromString(E.Who)).ToolTipText(FText::FromString(E.Who))
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Font(Font(FontSize::Body)).AutoWrapText(true)
					.ColorAndOpacity(FSlateColor(bBad ? Color : TextNormal))
					.Text(PTActivity::Describe(E))
				]
			]
		];
}

void SPTActivityLog::CopyShown()
{
	FString Text;
	for (const FItem& Item : Items)
	{
		if (!Item.IsValid()) continue;
		const FDateTime T = ActLog_LocalTime(Item->Time);
		Text += FString::Printf(TEXT("%04d-%02d-%02d %02d:%02d:%02d\t%s\t%s\r\n"), T.GetYear(), T.GetMonth(), T.GetDay(), T.GetHour(), T.GetMinute(), T.GetSecond(),
			*Item->Who, *PTActivity::Describe(*Item).ToString());
	}
	FPlatformApplicationMisc::ClipboardCopy(*Text);
	CopiedUntil = FPlatformTime::Seconds() + 2.0;
	UE_LOG(LogPioneerToolkit, Display, TEXT("Activity log: %d lines copied"), Items.Num());
}

void SPTActivityLog::Open()
{
	bOpen = true;
	NextRequest = 0.0;
	bNoServerMod = false;
	bDirty = true;
	SetVisibility(EVisibility::SelfHitTestInvisible); // only the window takes clicks
	UE_LOG(LogPioneerToolkit, Display, TEXT("Activity log: opened (%d entries)"), PTActivity::GetShown().Num());
}

void SPTActivityLog::Close()
{
	if (!bOpen) return;
	bOpen = false;
	bDragging = false;
	SetVisibility(EVisibility::Collapsed);
	Items.Reset();
	if (List.IsValid()) List->RequestListRefresh();
	if (SearchBox.IsValid() && FSlateApplication::IsInitialized() && SearchBox->HasAnyUserFocusOrFocusedDescendants()) FSlateApplication::Get().ClearAllUserFocus();
}

void SPTActivityLog::AskSoon()
{
	NextRequest = FMath::Min(NextRequest, FPlatformTime::Seconds() + 0.3);
}

bool SPTActivityLog::OwnsInput() const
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

FReply SPTActivityLog::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	APTSubsystem* S = Subsystem.Get();
	const FKey Key = InKeyEvent.GetKey();
	if (S && !InKeyEvent.IsRepeat() && (Key == EKeys::Escape || S->IsBindingFor(PTBind::Menu, FPTKeyCombo(Key, InKeyEvent.GetModifierKeys()))))
	{
		S->RequestCloseMenu(); // the window closes with the menu
	}
	return FReply::Handled();
}

FReply SPTActivityLog::StartDrag(const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Handled();
	bDragging = true;
	DragStartCursor = FVector2D(MouseEvent.GetScreenSpacePosition());
	DragStartPos = AreaPos;
	return FReply::Handled();
}

void SPTActivityLog::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	if (!bOpen) return;
	APTSubsystem* S = Subsystem.Get();
	if (!S || !S->IsMenuOpen() || !S->CanEditPermissions()) { if (S) S->CloseActivityLog(); else Close(); return; } // closes with the toolkit menu

	// server admin: new entries every 2 s (only what came after the last one); host: the buffer itself
	const double Now = FPlatformTime::Seconds();
	if (Now >= NextRequest)
	{
		NextRequest = Now + ActLog_ActivityRequestSeconds;
		bNoServerMod = !S->RequestActivity();
	}
	if (bDirty || PTActivity::GetRevision() != SeenRevision) Rebuild();

	// centered until the player moves it by its title line
	const FVector2D Screen = AllottedGeometry.GetLocalSize();
	AreaSize = FVector2D(FMath::Min(980.f, Screen.X * 0.95f), FMath::Min(640.f, Screen.Y * 0.9f));
	if (bDragging && FSlateApplication::IsInitialized())
	{
		FSlateApplication& App = FSlateApplication::Get();
		if (!App.GetPressedMouseButtons().Contains(EKeys::LeftMouseButton)) bDragging = false;
		else
		{
			const float Scale = FMath::Max(AllottedGeometry.Scale, 0.01f);
			AreaPos = DragStartPos + (FVector2D(App.GetCursorPos()) - DragStartCursor) / Scale;
			bPlaced = true;
		}
	}
	if (!bPlaced) AreaPos = FVector2D(FMath::RoundToFloat((Screen.X - AreaSize.X) * 0.5f), FMath::RoundToFloat((Screen.Y - AreaSize.Y) * 0.5f));
	AreaPos.X = FMath::Clamp(AreaPos.X, 80.f - AreaSize.X, FMath::Max(0.f, Screen.X - 80.f));
	AreaPos.Y = FMath::Clamp(AreaPos.Y, 0.f, FMath::Max(0.f, Screen.Y - 60.f));
}

#undef LOCTEXT_NAMESPACE
