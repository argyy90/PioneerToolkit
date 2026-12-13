#include "UI/SPTChat.h"

#include "Framework/Application/SlateApplication.h"

#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Text/SMultiLineEditableText.h"

#include "PTSubsystem.h"
#include "PTPerf.h"
#include "UI/PTStyle.h"

using namespace PTStyle;

namespace
{
	constexpr double FadeSeconds = 3.0;
	constexpr float EdgeMargin = 24.f;
	constexpr float BottomMargin = 190.f; // above the hotbar
}

const FPTSettings* SPTChat::GetSet() const
{
	APTSubsystem* S = const_cast<APTSubsystem*>(Subsystem.Get());
	return S ? &S->GetSettings() : nullptr;
}

double SPTChat::GetShowSeconds() const
{
	const FPTSettings* Set = GetSet();
	const float Seconds = Set ? Set->ChatFadeSeconds : 12.f;
	return Seconds >= 61.f ? 1.0e9 : (double)Seconds; // 61 = always
}

bool SPTChat::IsLineFiltered(const FPTChatLine& Line) const
{
	const FPTSettings* Set = GetSet();
	return Set && Set->bChatHideSystem && Line.bSystem;
}

bool SPTChat::IsPreview() const
{
	const APTSubsystem* S = Subsystem.Get();
	return !bOpen && S && S->IsChatPreview();
}

bool SPTChat::CanDrag() const
{
	const FPTSettings* Set = GetSet();
	return Set && Set->ChatPosMode == 4 && !Set->bChatLocked;
}

FReply SPTChat::StartDrag(const FPointerEvent& MouseEvent)
{
	const FPTSettings* Set = GetSet();
	if (!Set || !CanDrag() || MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
	bDragging = true;
	DragStartCursor = FVector2D(MouseEvent.GetScreenSpacePosition());
	DragStartPos = Set->ChatPos;
	return FReply::Handled();
}

FLinearColor SPTChat::GetAccent() const
{
	const APTSubsystem* S = Subsystem.Get();
	return S ? const_cast<APTSubsystem*>(S)->GetSettings().Accent : Hex(0, 210, 225);
}

void SPTChat::Construct(const FArguments& InArgs)
{
	Subsystem = InArgs._Subsystem;
	// switched off in the menu: the game's own chat is used, ours shows nothing at all
	SetVisibility(TAttribute<EVisibility>::CreateLambda([this]()
	{
		const APTSubsystem* S = Subsystem.Get();
		return S && S->GetOwnChat() ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed;
	}));

	// thin multicolor line like the menu
	TSharedRef<SHorizontalBox> TopLine = SNew(SHorizontalBox);
	const FLinearColor LineColors[] = { Hex(55, 177, 218), Hex(140, 110, 210), Hex(204, 90, 167), Hex(215, 160, 90), Hex(204, 227, 53) };
	for (const FLinearColor& C : LineColors)
	{
		TopLine->AddSlot().FillWidth(1.f)
		[
			SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(C)).Padding(0)
			[
				SNew(SBox).HeightOverride(2.f)
			]
		];
	}

	auto MakeFrameLine = [this](bool bHorizontal) -> TSharedRef<SWidget>
	{
		TSharedRef<SBox> Line = SNew(SBox)
			.Visibility_Lambda([this]() { return IsPreview() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
			[
				SNew(SImage).Image(White()).ColorAndOpacity_Lambda([this]() { return FSlateColor(GetAccent()); })
			];
		if (bHorizontal) Line->SetHeightOverride(FOptionalSize(1.f)); else Line->SetWidthOverride(FOptionalSize(1.f));
		return Line;
	};

	ChildSlot
	.HAlign(HAlign_Left)
	.VAlign(VAlign_Top)
	[
		SAssignNew(ChatBox, SBox)
		.WidthOverride_Lambda([this]() -> FOptionalSize { const FPTSettings* Set = GetSet(); return Set ? Set->ChatWidth : 620.f; })
		.Visibility_Lambda([this]() { return bOpen || (IsPreview() && CanDrag()) ? EVisibility::Visible : EVisibility::HitTestInvisible; })
		.RenderTransform_Lambda([this]() { return FSlateRenderTransform(FVector2f(ScreenPos)); })
		[
			SNew(SOverlay)
			+ SOverlay::Slot()
			[
			SNew(SBorder)
			.BorderImage(White())
			.BorderBackgroundColor_Lambda([this]() { return FSlateColor(bOpen ? WindowOutline : FLinearColor::Transparent); })
			.Padding(1.f)
			.Cursor_Lambda([this]() -> TOptional<EMouseCursor::Type> { return IsPreview() && CanDrag() ? EMouseCursor::GrabHand : EMouseCursor::Default; })
			.OnMouseButtonDown_Lambda([this](const FGeometry&, const FPointerEvent& MouseEvent)
			{
				// preview (menu open, free position): drag the whole chat
				return IsPreview() ? StartDrag(MouseEvent) : FReply::Unhandled();
			})
			[
				SNew(SBorder)
				.BorderImage(White())
				.BorderBackgroundColor_Lambda([this]()
				{
					if (bOpen) return FSlateColor(WindowBg.CopyWithNewOpacity(0.94f));
					const FPTSettings* Set = GetSet();
					return FSlateColor((bAnyLineVisible || IsPreview()) && Set && Set->ChatBgOpacity > 0.f ? WindowBg.CopyWithNewOpacity(Set->ChatBgOpacity) : FLinearColor::Transparent);
				})
				.Padding(0.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SBox).Visibility_Lambda([this]() { return bOpen ? EVisibility::Visible : EVisibility::Collapsed; })
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()[TopLine]
							+ SVerticalBox::Slot().AutoHeight()
							[
							SNew(SBorder)
							.BorderImage(White())
							.BorderBackgroundColor(FLinearColor::Transparent)
							.Padding(FMargin(10.f, 6.f, 10.f, 2.f))
							.Cursor_Lambda([this]() -> TOptional<EMouseCursor::Type> { return CanDrag() ? EMouseCursor::GrabHand : EMouseCursor::Default; })
							.OnMouseButtonDown_Lambda([this](const FGeometry&, const FPointerEvent& MouseEvent)
							{
								// free position: drag the chat by its title line (follows the global cursor in Tick)
								return StartDrag(MouseEvent);
							})
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().FillWidth(1.f)
								[
									SNew(STextBlock).Font(Font(11, true)).ColorAndOpacity(FSlateColor(TextTitle))
									.Text_Lambda([this]()
									{
										const FPTSettings* Set = GetSet();
										return FText::FromString(Set && Set->ChatPosMode == 4 && !Set->bChatLocked ? TEXT("Chat  (drag here)") : TEXT("Chat"));
									})
								]
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
								[
									SNew(STextBlock)
									.Text(FText::FromString(TEXT("Enter send   ·   ↑ ↓ last inputs   ·   Esc close")))
									.Font(Font(8)).ColorAndOpacity(FSlateColor(TextDim))
								]
							]
							]
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(10.f, 4.f, 4.f, 4.f)
					[
						SNew(SBox)
						.MaxDesiredHeight_Lambda([this]() -> FOptionalSize { const FPTSettings* Set = GetSet(); return Set ? Set->ChatHeight : 300.f; })
						.MinDesiredHeight_Lambda([this]() -> FOptionalSize { const FPTSettings* Set = GetSet(); return IsPreview() && Set ? FOptionalSize(Set->ChatHeight) : FOptionalSize(); })
						[
							SAssignNew(Scroll, SScrollBox)
							.ScrollBarThickness(FVector2D(4.f, 4.f))
							+ SScrollBox::Slot()
							[
								SAssignNew(Lines, SVerticalBox)
							]
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(8.f, 2.f, 8.f, 8.f)
					[
						SNew(SBox).Visibility_Lambda([this]() { return bOpen ? EVisibility::Visible : EVisibility::Collapsed; })
						[
							SNew(SBorder)
							.BorderImage(White())
							.BorderBackgroundColor_Lambda([this]() { return FSlateColor(GetAccent()); })
							.Padding(1.f)
							[
								SAssignNew(Input, SEditableTextBox)
								.Font_Lambda([this]() { const FPTSettings* Set = GetSet(); return Font(Set ? Set->ChatFontSize : 11); })
								.HintText(FText::FromString(TEXT("Message or command (e.g. !fly m)")))
								.BackgroundColor(FSlateColor(ControlBg))
								.ForegroundColor(FSlateColor(TextTitle))
								.ClearKeyboardFocusOnCommit(false)
								.SelectAllTextWhenFocused(false)
								.RevertTextOnEscape(false)
							]
						]
					]
				]
			]
			]
			// preview frame: four 1 px lines, nothing in between (the background setting stays visible)
			+ SOverlay::Slot().VAlign(VAlign_Top)[MakeFrameLine(true)]
			+ SOverlay::Slot().VAlign(VAlign_Bottom)[MakeFrameLine(true)]
			+ SOverlay::Slot().HAlign(HAlign_Left)[MakeFrameLine(false)]
			+ SOverlay::Slot().HAlign(HAlign_Right)[MakeFrameLine(false)]
		]
	];
}

TSharedRef<SWidget> SPTChat::GetInput() const
{
	return Input.ToSharedRef();
}

void SPTChat::FocusInput()
{
	if (Input.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().SetAllUserFocus(Input, EFocusCause::SetDirectly);
	}
}

void SPTChat::SetOpen(bool bInOpen)
{
	bOpen = bInOpen;
	OpenFrames = 0;
	HistoryIndex = -1;
	Draft = FText::GetEmpty();
	if (Input.IsValid()) Input->SetText(FText::GetEmpty());
	if (Scroll.IsValid()) Scroll->ScrollToEnd();
}

void SPTChat::Rebuild()
{
	const APTSubsystem* S = Subsystem.Get();
	const FPTSettings* Set = GetSet();
	if (!S || !Set || !Lines.IsValid()) return;
	BuiltRevision = S->GetChatRevision();
	BuiltFontSize = Set->ChatFontSize;
	bBuiltTimestamps = Set->bChatTimestamps;
	bBuiltHideSystem = Set->bChatHideSystem;
	bBuiltPreview = IsPreview();
	Lines->ClearChildren();

	// message text: read-only text you can select with the mouse (Ctrl+C)
	for (int32 i = 0; i < 2; ++i)
	{
		FTextBlockStyle& Style = i == 0 ? NormalTextStyle : SystemTextStyle;
		Style = FTextBlockStyle()
			.SetFont(Font(Set->ChatFontSize))
			.SetColorAndOpacity(FSlateColor(i == 0 ? TextTitle : FLinearColor(0.78f, 0.82f, 0.86f)))
			.SetShadowOffset(FVector2D(1.f, 1.f))
			.SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.9f))
			.SetSelectedBackgroundColor(FSlateColor(GetAccent().CopyWithNewOpacity(0.45f)))
			.SetHighlightColor(GetAccent());
	}

	int32 Shown = 0;
	for (const FPTChatLine& Line : S->GetChatLines())
	{
		if (IsLineFiltered(Line)) continue;
		AddLineRow(Line, Set->ChatFontSize, Set->bChatTimestamps);
		++Shown;
	}
	if (bBuiltPreview && Shown < 6)
	{
		// sample text so size and font can be judged with an empty chat
		const FString Now = FDateTime::Now().ToString(TEXT("%H:%M"));
		auto Demo = [&](const TCHAR* Sender, const TCHAR* Text, bool bSystem)
		{
			FPTChatLine Line;
			Line.Sender = FText::FromString(Sender);
			Line.Text = FText::FromString(Text);
			Line.SenderColor = Hex(120, 200, 255);
			Line.TimeText = Now;
			Line.bSystem = bSystem;
			if (!IsLineFiltered(Line)) AddLineRow(Line, Set->ChatFontSize, Set->bChatTimestamps);
		};
		Demo(TEXT("Preview"), TEXT("This is how chat messages look with the current settings."), false);
		Demo(TEXT(""), TEXT("Game speed: 2x"), true);
		Demo(TEXT("Preview"), TEXT("A longer message wraps into the next line when it does not fit into the width of the chat window anymore."), false);
		Demo(TEXT(""), TEXT("Teleported to HUB"), true);
	}
	if (Scroll.IsValid()) Scroll->ScrollToEnd();
}

void SPTChat::AddLineRow(const FPTChatLine& Line, int32 Size, bool bTimestamps)
{
	const double Arrival = Line.Arrival;
	auto Opacity = [this, Arrival]()
	{
		if (bOpen || IsPreview()) return 1.f;
		const double Age = FPlatformTime::Seconds() - Arrival;
		return (float)FMath::Clamp((GetShowSeconds() + FadeSeconds - Age) / FadeSeconds, 0.0, 1.0);
	};

	const FLinearColor SenderColor = Line.bSystem && Line.Sender.IsEmpty() ? GetAccent() : Line.SenderColor;
	const FText SenderText = Line.Sender.IsEmpty() ? FText::FromString(TEXT("»")) : FText::Format(FText::FromString(TEXT("{0}:")), Line.Sender);

	Lines->AddSlot().AutoHeight().Padding(0.f, 1.f)
	[
		SNew(SBox)
		.Visibility_Lambda([this, Arrival]()
		{
			if (bOpen || IsPreview()) return EVisibility::Visible;
			return FPlatformTime::Seconds() - Arrival < GetShowSeconds() + FadeSeconds ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
		})
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
			[
				SNew(STextBlock)
				.Visibility(bTimestamps && !Line.TimeText.IsEmpty() ? EVisibility::Visible : EVisibility::Collapsed)
				.Text(FText::FromString(Line.TimeText))
				.Font(Font(FMath::Max(7, Size - 2)))
				.ColorAndOpacity_Lambda([Opacity]() { return FSlateColor(TextDim.CopyWithNewOpacity(Opacity())); })
				.ShadowOffset(FVector2D(1.f, 1.f))
				.ShadowColorAndOpacity_Lambda([Opacity]() { return FLinearColor(0.f, 0.f, 0.f, 0.9f * Opacity()); })
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
			[
				SNew(STextBlock)
				.Text(SenderText)
				.Font(Font(Size, true))
				.ColorAndOpacity_Lambda([Opacity, SenderColor]() { return FSlateColor(SenderColor.CopyWithNewOpacity(Opacity())); })
				.ShadowOffset(FVector2D(1.f, 1.f))
				.ShadowColorAndOpacity_Lambda([Opacity]() { return FLinearColor(0.f, 0.f, 0.f, 0.9f * Opacity()); })
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				// fades as a whole (text and shadow); selectable while the chat is open
				SNew(SBorder)
				.BorderImage(FCoreStyle::Get().GetBrush("NoBorder"))
				.Padding(0.f)
				.ColorAndOpacity_Lambda([Opacity]() { return FLinearColor(1.f, 1.f, 1.f, Opacity()); })
				// only the open chat takes the mouse (the preview is dragged, the closed chat lets clicks through)
				.Visibility_Lambda([this]() { return bOpen ? EVisibility::Visible : EVisibility::HitTestInvisible; })
				[
					SNew(SMultiLineEditableText)
					.Text(Line.Text)
					.TextStyle(Line.bSystem ? &SystemTextStyle : &NormalTextStyle)
					.IsReadOnly(true)
					.AutoWrapText(true)
					.AllowContextMenu(false) // a right click menu took the focus, closed the chat and left the input stuck
					.SelectAllTextWhenFocused(false)
					.ClearTextSelectionOnFocusLoss(true)
				]
			]
		]
	];
}

void SPTChat::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	PTPerf::FScope PerfScope(PTPerf::Chat);
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	APTSubsystem* S = Subsystem.Get();
	if (!S) return;
	FPTSettings& Set = S->GetSettings();

	if (S->GetChatRevision() != BuiltRevision || Set.ChatFontSize != BuiltFontSize || Set.bChatTimestamps != bBuiltTimestamps || Set.bChatHideSystem != bBuiltHideSystem || IsPreview() != bBuiltPreview)
	{
		Rebuild();
	}
	if (bOpen && OpenFrames < 3)
	{
		++OpenFrames;
		if (Input.IsValid() && Input->GetText().ToString().Len() <= 1 && HistoryIndex == -1) Input->SetText(FText::GetEmpty());
	}

	// any line visible in the closed chat (the optional background only shows then)
	bAnyLineVisible = false;
	const double Now = FPlatformTime::Seconds();
	for (const FPTChatLine& Line : S->GetChatLines())
	{
		if (!IsLineFiltered(Line) && Now - Line.Arrival < GetShowSeconds() + FadeSeconds) { bAnyLineVisible = true; break; }
	}

	// dragging (free position)
	if (bDragging && FSlateApplication::IsInitialized())
	{
		FSlateApplication& App = FSlateApplication::Get();
		if (!App.GetPressedMouseButtons().Contains(EKeys::LeftMouseButton))
		{
			bDragging = false;
			S->SaveSettings();
		}
		else
		{
			const float Scale = FMath::Max(AllottedGeometry.Scale, 0.01f);
			Set.ChatPos = DragStartPos + (FVector2D(App.GetCursorPos()) - DragStartCursor) / Scale;
		}
	}

	// position from the chosen mode
	const FVector2D Screen = FVector2D(AllottedGeometry.GetLocalSize());
	const FVector2D Size = ChatBox.IsValid() ? FVector2D(ChatBox->GetDesiredSize()) : FVector2D(Set.ChatWidth, 200.f);
	switch (Set.ChatPosMode)
	{
	case 1: ScreenPos = FVector2D(EdgeMargin, (Screen.Y - Size.Y) * 0.5f); break;
	case 2: ScreenPos = FVector2D(Screen.X - EdgeMargin - Size.X, Screen.Y - BottomMargin - Size.Y); break;
	case 3: ScreenPos = FVector2D(Screen.X - EdgeMargin - Size.X, (Screen.Y - Size.Y) * 0.5f); break;
	case 4: ScreenPos = Set.ChatPos; break;
	case 5:
	{
		// where the game's own chat sits: same left edge, same bottom edge (the chat grows upwards)
		FVector2D GamePos, GameSize;
		if (S->GetGameChatRect(Screen, GamePos, GameSize))
		{
			ScreenPos = GameSize.Y >= 40.f ? FVector2D(GamePos.X, GamePos.Y + GameSize.Y - Size.Y) : GamePos;
		}
		else
		{
			ScreenPos = FVector2D(EdgeMargin, Screen.Y * 0.62f - Size.Y);
		}
		break;
	}
	default: ScreenPos = FVector2D(EdgeMargin, Screen.Y - BottomMargin - Size.Y); break;
	}
	if (Screen.X > 10.f && Screen.Y > 10.f)
	{
		ScreenPos.X = FMath::Clamp(ScreenPos.X, 0.0, FMath::Max(0.0, Screen.X - Size.X));
		ScreenPos.Y = FMath::Clamp(ScreenPos.Y, 0.0, FMath::Max(0.0, Screen.Y - Size.Y));
	}
}

void SPTChat::ShowHistoryEntry(int32 Direction)
{
	const APTSubsystem* S = Subsystem.Get();
	if (!S || !Input.IsValid()) return;
	const TArray<FString>& History = S->GetChatHistory();
	if (History.Num() == 0) return;

	if (Direction < 0) // up = older
	{
		if (HistoryIndex == -1)
		{
			Draft = Input->GetText();
			HistoryIndex = History.Num() - 1;
		}
		else
		{
			HistoryIndex = FMath::Max(0, HistoryIndex - 1);
		}
		Input->SetText(FText::FromString(History[HistoryIndex]));
	}
	else // down = newer, past the newest = back to what was typed
	{
		if (HistoryIndex == -1) return;
		++HistoryIndex;
		if (HistoryIndex >= History.Num())
		{
			HistoryIndex = -1;
			Input->SetText(Draft);
		}
		else
		{
			Input->SetText(FText::FromString(History[HistoryIndex]));
		}
	}
	Input->GoTo(ETextLocation::EndOfDocument);
}

FReply SPTChat::OnPreviewKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (!bOpen) return FReply::Unhandled();
	APTSubsystem* S = Subsystem.Get();
	const FKey Key = InKeyEvent.GetKey();

	if (Key == EKeys::Enter)
	{
		const FString Text = Input.IsValid() ? Input->GetText().ToString() : FString();
		if (S)
		{
			S->CloseChat();
			S->SendChat(Text);
		}
		return FReply::Handled();
	}
	if (Key == EKeys::Escape)
	{
		if (S) S->CloseChat();
		return FReply::Handled();
	}
	if (Key == EKeys::Up)
	{
		ShowHistoryEntry(-1);
		return FReply::Handled();
	}
	if (Key == EKeys::Down)
	{
		ShowHistoryEntry(+1);
		return FReply::Handled();
	}
	if (Key == EKeys::PageUp && Scroll.IsValid())
	{
		Scroll->SetScrollOffset(FMath::Max(0.f, Scroll->GetScrollOffset() - 200.f));
		return FReply::Handled();
	}
	if (Key == EKeys::PageDown && Scroll.IsValid())
	{
		Scroll->SetScrollOffset(Scroll->GetScrollOffset() + 200.f);
		return FReply::Handled();
	}
	// a message was clicked (to select / copy text): typing goes back into the input line
	if (Input.IsValid() && !Input->HasKeyboardFocus() && !InKeyEvent.IsControlDown() && !InKeyEvent.IsCommandDown()
		&& !Key.IsModifierKey() && !Key.IsMouseButton())
	{
		FocusInput();
	}
	return FReply::Unhandled();
}
