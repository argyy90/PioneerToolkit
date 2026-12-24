#include "UI/SPTAdminPanel.h"
#include "UI/PTTheme.h"

#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/SCanvas.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#include "PTLog.h"
#include "PTSubsystem.h"
#include "PTPermissions.h"
#include "UI/PTStyle.h"

#define LOCTEXT_NAMESPACE "PioneerToolkit"

using namespace PTStyle;

void SPTAdminPanel::Construct(const FArguments& InArgs)
{
	Subsystem = InArgs._Subsystem;
	SetVisibility(EVisibility::Collapsed);

	// left: the pages like the menu's sidebar (icon + name), Iris look last
	TSharedRef<SVerticalBox> Sidebar = SNew(SVerticalBox);
	for (int32 Page = 0; Page < PTPerm::NumPages; ++Page)
	{
		Sidebar->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)[MakePageButton(Page)];
	}
	// the panel's own key: here and not in the menu, only who may use the panel sees it
	Sidebar->AddSlot().FillHeight(1.f)[SNullWidget::NullWidget];
	Sidebar->AddSlot().AutoHeight()[MakeKeyBox()];

	SAssignNew(Pages, SWidgetSwitcher);
	for (int32 Page = 0; Page < PTPerm::NumPages; ++Page) Pages->AddSlot()[MakePage(Page)];

	auto SetAll = [this](bool bAllowed)
	{
		uint64 All = 0;
		if (!bAllowed) for (const PTPerm::FInfo& I : PTPerm::All()) All |= PTPerm::Bit(I.Perm);
		if (APTSubsystem* S = Subsystem.Get()) S->SetClientDenied(All);
	};

	TSharedRef<SWidget> Window =
		SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(WindowOutline)).Padding(1.f)
		.OnMouseButtonDown_Lambda([](const FGeometry&, const FPointerEvent&) { return FReply::Handled(); })
		[
			SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(ContentBg)).Padding(0.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[MakeTopLine()]
				// title line (drag to move): name, count, all buttons, close
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(FLinearColor::Transparent)).Padding(FMargin(16.f, 10.f, 12.f, 4.f))
					.Cursor(EMouseCursor::GrabHand)
					.OnMouseButtonDown_Lambda([this](const FGeometry&, const FPointerEvent& MouseEvent) { return StartDrag(MouseEvent); })
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 14.f, 0.f)
						[
							SNew(STextBlock).Font(Font(14, true)).ColorAndOpacity(FSlateColor(TextTitle)).Text(LOCTEXT("AdminTitle", "Player permissions (Admin Panel)"))
						]
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
						[
							SNew(STextBlock).Font(Font(12, true)).ColorAndOpacity_Lambda([this]() { return FSlateColor(Accent()); })
							.Text_Lambda([this]()
							{
								int32 Players = 0;
								for (const PTPerm::FInfo& I : PTPerm::All()) if (IsAllowed((uint8)I.Perm)) ++Players;
								return FText::Format(LOCTEXT("AdminCountPlayers", "{0} of {1} for players"), FText::AsNumber(Players), FText::AsNumber(PTPerm::All().Num()));
							})
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
						[
							MakeWideButton(LOCTEXT("AdminSetAll", "Set all: All"), [SetAll]() { SetAll(true); },
								LOCTEXT("AdminAllowAllTip", "Players who joined may use everything (like before 1.1.9)"))
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 12.f, 0.f)
						[
							MakeWideButton(LOCTEXT("AdminSetMe", "Set all: Only me"), [SetAll]() { SetAll(false); },
								LOCTEXT("AdminForbidAllTip", "Players who joined can only use what changes nothing in the world (HUD, bars, map, chat)"))
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							MakeCloseButton([this]() { if (APTSubsystem* S = Subsystem.Get()) S->CloseAdminPanel(); else Close(); }, LOCTEXT("AltClose", "Close"), FontSize::Title)
						]
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(16.f, 0.f, 16.f, 10.f)
				[
					SNew(STextBlock).Font(Font(FontSize::Small)).ColorAndOpacity(FSlateColor(TextMuted)).AutoWrapText(true)
					.Text(LOCTEXT("AdminInfo3", "Only me = only you (and server admins); the other players see it in purple. All = everyone who joined may use it too. Options that apply to everyone (time, weather, machines...) change the world for all players: there you choose who may change them. No cost on Only me: only you build for free."))
				]
				// pages | cards
				+ SVerticalBox::Slot().FillHeight(1.f).Padding(12.f, 0.f, 12.f, 12.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 12.f, 0.f)
					[
						SNew(SBox).WidthOverride(210.f)[Sidebar]
					]
					+ SHorizontalBox::Slot().FillWidth(1.f)
					[
						SNew(SScrollBox).ScrollBarThickness(FVector2D(5.f, 5.f))
						+ SScrollBox::Slot().Padding(0.f, 0.f, 8.f, 0.f)[Pages.ToSharedRef()]
					]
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

TSharedRef<SWidget> SPTAdminPanel::MakeKeyBox()
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(2.f, 0.f, 0.f, 4.f)
		[
			SNew(STextBlock).Font(Font(FontSize::Small)).ColorAndOpacity(FSlateColor(TextMuted))
			.Text(LOCTEXT("AdminKeyLabel", "Key for this panel"))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SBox).HeightOverride(30.f)
			[
				SNew(SButton)
				.ButtonStyle(&DarkButton())
				.ContentPadding(FMargin(6.f, 0.f))
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				.ToolTipText(LOCTEXT("AdminKeyTip", "Click, then press a key. Backspace / Delete: no key."))
				.OnClicked_Lambda([this]()
				{
					if (APTSubsystem* S = Subsystem.Get()) S->ToggleKeyCapture(PTBind::AdminPanel);
					return FReply::Handled().SetUserFocus(SharedThis(this), EFocusCause::SetDirectly);
				})
				[
					SNew(STextBlock).Font(Font(FontSize::Body, true))
					.ColorAndOpacity_Lambda([this]() { const APTSubsystem* S = Subsystem.Get(); return FSlateColor(S && S->IsCapturingKey(PTBind::AdminPanel) ? Accent() : TextTitle); })
					.Text_Lambda([this]()
					{
						const APTSubsystem* S = Subsystem.Get();
						return S ? S->GetKeyButtonText(PTBind::AdminPanel) : FText::GetEmpty();
					})
				]
			]
		]
		// "Y is already used by ..." for a few seconds
		+ SVerticalBox::Slot().AutoHeight().Padding(2.f, 3.f, 0.f, 0.f)
		[
			SNew(STextBlock).Font(Font(FontSize::Small)).ColorAndOpacity(FSlateColor(Warning)).AutoWrapText(true)
			.Visibility_Lambda([this]() { const APTSubsystem* S = Subsystem.Get(); return S && !S->GetKeyMessage(PTBind::AdminPanel).IsEmpty() ? EVisibility::Visible : EVisibility::Collapsed; })
			.Text_Lambda([this]() { const APTSubsystem* S = Subsystem.Get(); return S ? S->GetKeyMessage(PTBind::AdminPanel) : FText::GetEmpty(); })
		];
}

FReply SPTAdminPanel::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	APTSubsystem* S = Subsystem.Get();
	const FKey Key = InKeyEvent.GetKey();
	if (S && !InKeyEvent.IsRepeat() && (Key == EKeys::Escape || S->IsBindingFor(PTBind::Menu, FPTKeyCombo(Key, InKeyEvent.GetModifierKeys())) || S->IsBindingFor(PTBind::AdminPanel, FPTKeyCombo(Key, InKeyEvent.GetModifierKeys()))))
	{
		S->CloseAdminPanel(); // closes the menu too
	}
	return FReply::Handled();
}

FReply SPTAdminPanel::StartDrag(const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Handled();
	bDragging = true;
	DragStartCursor = FVector2D(MouseEvent.GetScreenSpacePosition());
	DragStartPos = AreaPos;
	return FReply::Handled();
}

FLinearColor SPTAdminPanel::Accent() const
{
	const APTSubsystem* S = Subsystem.Get();
	return PTTheme::Readable(S ? S->GetSettings().Accent : DefaultAccent);
}

bool SPTAdminPanel::IsAllowed(uint8 Perm) const
{
	const APTSubsystem* S = Subsystem.Get();
	return !S || (S->GetClientDenied() & PTPerm::Bit((EPTPerm)Perm)) == 0;
}

void SPTAdminPanel::SetAllowed(uint8 Perm, bool bAllowed)
{
	if (APTSubsystem* S = Subsystem.Get()) S->SetClientAllowed((EPTPerm)Perm, bAllowed);
}

TSharedRef<SWidget> SPTAdminPanel::MakeWideButton(const FText& Label, TFunction<void()> OnClick, const FText& Tooltip)
{
	return SNew(SBox).HeightOverride(28.f).MinDesiredWidth(110.f)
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
				SNew(STextBlock).Font(Font(11, true)).ColorAndOpacity(FSlateColor(TextNormal)).Text(Label)
			]
		];
}

TSharedRef<SWidget> SPTAdminPanel::MakePageButton(int32 Page)
{
	return SNew(SBox).HeightOverride(34.f)
		[
			SNew(SButton)
			.ButtonStyle(&FlatButton())
			.IsFocusable(false)
			.ContentPadding(0.f)
			.OnClicked_Lambda([this, Page]()
			{
				ActivePage = Page;
				if (Pages.IsValid()) Pages->SetActiveWidgetIndex(Page);
				return FReply::Handled();
			})
			[
				SNew(SBorder).BorderImage(RowBox()).Padding(FMargin(8.f, 0.f))
				.BorderBackgroundColor_Lambda([this, Page]() { return FSlateColor(ActivePage == Page ? SidebarSelected : ControlBg); })
				.VAlign(VAlign_Center)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
					[
						SNew(SImage).Image(Icon(PTPerm::PageIcon(Page))).DesiredSizeOverride(FVector2D(20.f, 20.f))
						// the icons are white: text color, so a light theme shows them too. Iris is a colored picture
						.ColorAndOpacity_Lambda([this, Page]() { return FSlateColor(PTPerm::PageIcon(Page) == TEXT("iris") ? FLinearColor::White : ActivePage == Page ? Accent() : TextNormal); })
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(STextBlock).Font(Font(FontSize::Body, true)).Text(PTPerm::PageName(Page))
						.ColorAndOpacity_Lambda([this, Page]() { return FSlateColor(ActivePage == Page ? Accent() : TextNormal); })
					]
					// how many of this page are "only me"
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(STextBlock).Font(Font(FontSize::Small, true)).ColorAndOpacity(FSlateColor(HostOnly))
						.Text_Lambda([this, Page]()
						{
							int32 Off = 0;
							for (const PTPerm::FInfo& I : PTPerm::All()) if (I.Page == Page && !IsAllowed((uint8)I.Perm)) ++Off;
							return Off > 0 ? FText::Format(LOCTEXT("AdminPageOnlyMe", "{0} only me"), FText::AsNumber(Off)) : FText::GetEmpty();
						})
					]
				]
			]
		];
}

TSharedRef<SWidget> SPTAdminPanel::MakeScopeButton(uint8 Perm, bool bPlayers, const FText& Tooltip)
{
	// one half of the "Only me | Players" switch: filled while chosen (players: accent, only me: purple)
	auto Chosen = [this, Perm, bPlayers]() { return IsAllowed(Perm) == bPlayers; };
	return SNew(SBox).HeightOverride(24.f).WidthOverride(92.f)
		[
			SNew(SButton)
			.ButtonStyle(&FlatButton())
			.IsFocusable(false)
			.ContentPadding(0.f)
			.ToolTipText(Tooltip)
			.OnClicked_Lambda([this, Perm, bPlayers]() { SetAllowed(Perm, bPlayers); return FReply::Handled(); })
			[
				SNew(SBorder).BorderImage(RowBox()).Padding(0.f).HAlign(HAlign_Center).VAlign(VAlign_Center)
				.BorderBackgroundColor_Lambda([this, Chosen, bPlayers]()
				{
					return FSlateColor(Chosen() ? (bPlayers ? Accent() : HostOnly) : ControlBg);
				})
				[
					SNew(STextBlock).Font(Font(FontSize::Small, true))
					.Text(bPlayers ? LOCTEXT("AdminScopeAll", "All") : LOCTEXT("AdminScopeMe", "Only me"))
					.ColorAndOpacity_Lambda([this, Chosen, bPlayers]() { return FSlateColor(Chosen() ? PTTheme::OnAccent(bPlayers ? Accent() : HostOnly) : TextMuted); })
				]
			]
		];
}

TSharedRef<SWidget> SPTAdminPanel::MakeRow(uint8 Perm, const FText& Label, bool bWorld)
{
	// option name (purple while only the admin may use it), a "whole world" note, and the Only me | Players switch
	const FText MeTip = bWorld
		? LOCTEXT("AdminScopeMeWorldTip", "Only you (and server admins) may switch it. It still changes the world for everyone.")
		: (Perm == (uint8)EPTPerm::NoCost
			? LOCTEXT("AdminScopeMeCostTip", "Only you (and server admins) build for free. The players pay normally.")
			: LOCTEXT("AdminScopeMeTip", "Only you (and server admins) can use it. The players see it in purple."));
	return SNew(SBox).Padding(FMargin(0.f, 3.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Font(Font(FontSize::Body)).Text(Label)
				.ColorAndOpacity_Lambda([this, Perm]() { return FSlateColor(IsAllowed(Perm) ? TextTitle : HostOnly); })
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 10.f, 0.f)
			[
				SNew(STextBlock).Font(Font(FontSize::Small)).ColorAndOpacity(FSlateColor(TextMuted))
				.Text(bWorld ? LOCTEXT("AdminWorldWho", "Applies to everyone. Who may change it:") : LOCTEXT("AdminWhoUse", "Who may use it:"))
				.ToolTipText(bWorld ? LOCTEXT("AdminWorldTagTip", "Changes the world for everyone (machines, nodes, research, time...), it cannot be on for one player only.") : FText::GetEmpty())
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBorder).BorderImage(OutlineBox()).Padding(1.f).BorderBackgroundColor(FSlateColor(ControlOutline))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()[MakeScopeButton(Perm, false, MeTip)]
					+ SHorizontalBox::Slot().AutoWidth()[MakeScopeButton(Perm, true, LOCTEXT("AdminScopePlayersTip", "Everyone who joined may use it too."))]
				]
			]
		];
}

TSharedRef<SWidget> SPTAdminPanel::MakePage(int32 Page)
{
	// cards in the menu's order, one per card title of the menu
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	TSharedPtr<SVerticalBox> Card;
	FString LastGroup;
	for (const PTPerm::FInfo& I : PTPerm::All())
	{
		if (I.Page != Page) continue;
		const FString Group = I.Group.ToString();
		if (!Card.IsValid() || Group != LastGroup)
		{
			LastGroup = Group;
			Card = SNew(SVerticalBox);
			Box->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Card)
			[
				SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(GroupOutline)).Padding(1.f)
				[
					SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(GroupBg)).Padding(FMargin(14.f, 8.f, 14.f, 12.f))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Section)
						[
							SNew(STextBlock).Text(I.Group).Font(Font(FontSize::Body, true)).ColorAndOpacity(FSlateColor(TextTitle))
						]
						+ SVerticalBox::Slot().AutoHeight()[Card.ToSharedRef()]
					]
				]
			];
		}
		Card->AddSlot().AutoHeight()[MakeRow((uint8)I.Perm, I.Label, I.bWorld)];
	}
	if (Page == PTPerm::PageIris)
	{
		Box->AddSlot().AutoHeight()
		[
			SNew(STextBlock).Font(Font(FontSize::Small)).ColorAndOpacity(FSlateColor(TextMuted)).AutoWrapText(true)
			.Text(LOCTEXT("AdminIrisInfo", "Off: the others see that player as the normal pioneer. The player still sees the own choice."))
		];
	}
	return Box;
}

void SPTAdminPanel::Open()
{
	bOpen = true;
	SetVisibility(EVisibility::SelfHitTestInvisible); // only the window takes clicks
	UE_LOG(LogPioneerToolkit, Display, TEXT("Admin panel: opened"));
}

void SPTAdminPanel::Close()
{
	if (!bOpen) return;
	bOpen = false;
	bDragging = false;
	if (APTSubsystem* S = Subsystem.Get()) S->StopKeyCapture();
	SetVisibility(EVisibility::Collapsed);
}

bool SPTAdminPanel::OwnsInput() const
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

void SPTAdminPanel::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	if (!bOpen) return;
	APTSubsystem* S = Subsystem.Get();
	if (!S || !S->IsMenuOpen()) { Close(); return; } // Escape / menu key: closes with the toolkit menu
	if (!S->CanEditPermissions()) { S->CloseAdminPanel(); return; }
	// about the size of the alternate recipes window; centered until the player moves it by its title line
	const FVector2D Screen = AllottedGeometry.GetLocalSize();
	AreaSize = FVector2D(FMath::Min(1180.f, Screen.X * 0.95f), FMath::Min(640.f, Screen.Y * 0.9f));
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
	// keep the title line on the screen
	AreaPos.X = FMath::Clamp(AreaPos.X, 80.f - AreaSize.X, FMath::Max(0.f, Screen.X - 80.f));
	AreaPos.Y = FMath::Clamp(AreaPos.Y, 0.f, FMath::Max(0.f, Screen.Y - 60.f));
}

#undef LOCTEXT_NAMESPACE
