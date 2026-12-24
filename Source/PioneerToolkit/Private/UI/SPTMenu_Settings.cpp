// Settings page and its side panels: menu color, language (flag button at the top).
// Part of SPTMenu: the menu is split by page, the window itself and the shared building blocks are in SPTMenu.cpp.
#include "UI/SPTMenuInternal.h"
#include "PTProfiles.h"

#define LOCTEXT_NAMESPACE "PioneerToolkit"

using namespace PTStyle;
using namespace PTMenuUtil;

TSharedRef<SWidget> SPTMenu::MakeColorSwatch(const FLinearColor& Color, TFunction<void()> OnClick, const FText& Tooltip,
	TSharedPtr<SBorder>* OutOutline, TSharedPtr<SBorder>* OutFill)
{
	TSharedPtr<SBorder> Outline;
	TSharedPtr<SBorder> Fill;
	TSharedRef<SWidget> Result = SNew(SButton)
		.ButtonStyle(&FlatButton())
		.ToolTipText(Tooltip)
		.OnClicked_Lambda([OnClick]() { OnClick(); return FReply::Handled(); })
		[
			SAssignNew(Outline, SBorder)
			.BorderImage(White())
			.BorderBackgroundColor(FSlateColor(ControlOutline))
			.Padding(2.f)
			[
				SAssignNew(Fill, SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(Color)).Padding(0.f)
				[
					SNew(SBox).WidthOverride(22.f).HeightOverride(14.f)
				]
			]
		];
	if (OutOutline) *OutOutline = Outline;
	if (OutFill) *OutFill = Fill;
	return Result;
}

TSharedRef<SWidget> SPTMenu::MakeCustomSwatch(int32 Index)
{
	auto SavedColor = [this, Index](FLinearColor& Out)
	{
		const APTSubsystem* S = Sub();
		if (!S) return false;
		const TArray<FLinearColor>& Saved = const_cast<APTSubsystem*>(S)->GetSettings().CustomColors;
		if (!Saved.IsValidIndex(Index)) return false;
		Out = Saved[Index];
		return true;
	};
	TSharedPtr<SBorder> Outline;
	TSharedPtr<SBorder> Fill;
	TSharedRef<SWidget> Swatch = MakeColorSwatch(FLinearColor::Black, [this, SavedColor]()
	{
		FLinearColor C;
		if (!SavedColor(C)) return;
		if (APTSubsystem* S = Sub()) { S->GetSettings().Accent = C; S->SaveSettings(); }
		RefreshStateVisuals();
	}, LOCTEXT("ColorSavedTip", "Saved color: click to use it"), &Outline, &Fill);
	Swatch->SetVisibility(EVisibility::Collapsed); // shown by SyncCustomSwatches when this saved color exists

	FCustomSwatch& Entry = CustomSwatches.AddDefaulted_GetRef();
	Entry.Index = Index;
	Entry.Root = Swatch;
	Entry.Fill = Fill;
	// white outline while it is the menu color
	TWeakPtr<SBorder> WeakOutline = Outline;
	AddStateVisual([this, SavedColor]() { FLinearColor C; return SavedColor(C) && GetPickedAccent().Equals(C, 0.01f); }, [WeakOutline](bool bOn, const FLinearColor&)
	{
		if (TSharedPtr<SBorder> B = WeakOutline.Pin()) B->SetBorderBackgroundColor(FSlateColor(bOn ? IconBright : ControlOutline));
	});
	return Swatch;
}

void SPTMenu::SyncCustomSwatches()
{
	const APTSubsystem* S = Sub();
	const int32 Count = S ? const_cast<APTSubsystem*>(S)->GetSettings().CustomColors.Num() : 0;
	for (const FCustomSwatch& Entry : CustomSwatches)
	{
		TSharedPtr<SWidget> Root = Entry.Root.Pin();
		if (!Root.IsValid()) continue;
		const bool bUsed = S && Entry.Index < Count;
		Root->SetVisibility(bUsed ? EVisibility::Visible : EVisibility::Collapsed);
		if (bUsed)
		{
			if (TSharedPtr<SBorder> Fill = Entry.Fill.Pin()) Fill->SetBorderBackgroundColor(FSlateColor(const_cast<APTSubsystem*>(S)->GetSettings().CustomColors[Entry.Index]));
		}
	}
	if (CustomSwatchRow.IsValid()) CustomSwatchRow->SetVisibility(Count > 0 ? EVisibility::Visible : EVisibility::Collapsed);
	if (PickerSavedEmpty.IsValid()) PickerSavedEmpty->SetVisibility(Count > 0 ? EVisibility::Collapsed : EVisibility::Visible);
}

void SPTMenu::ApplyPickerColor(bool bSave)
{
	if (!PickerHsv.IsValid()) return;
	if (APTSubsystem* S = Sub())
	{
		S->GetSettings().Accent = PTColor::FromHsv(*PickerHsv);
		if (bSave) S->SaveSettings();
	}
	SyncPickerWidgets();
	// the rest of the menu follows in OnSlatePreTick (once per frame, not per mouse move)
	bAccentRefreshPending = true;
}

void SPTMenu::SyncPickerWidgets()
{
	if (!PickerHsv.IsValid()) return;
	const FVector3f Hsv = *PickerHsv;
	const FLinearColor Color = PTColor::FromHsv(Hsv);
	for (const TSharedPtr<SPTColorBar>& Bar : PickerBars)
	{
		if (Bar.IsValid()) Bar->Redraw();
	}
	const int32 Numbers[3] = { FMath::RoundToInt(Hsv.X * 360.f) % 360, FMath::RoundToInt(Hsv.Y * 100.f), FMath::RoundToInt(Hsv.Z * 100.f) };
	for (int32 i = 0; i < 3; ++i)
	{
		if (PickerNumbers[i].IsValid()) PickerNumbers[i]->SetText(FText::AsNumber(Numbers[i]));
	}
	if (PickerPreview.IsValid()) PickerPreview->SetBorderBackgroundColor(FSlateColor(Color));
	// the code field is not changed while the player types into it
	if (PickerHexBox.IsValid() && !PickerHexBox->HasKeyboardFocus()) PickerHexBox->SetText(FText::AsCultureInvariant(PTColor::ToHex(Color)));
	if (PickerHexError.IsValid()) PickerHexError->SetVisibility(EVisibility::Collapsed);
}

void SPTMenu::SaveCurrentColor()
{
	if (APTSubsystem* S = Sub())
	{
		FPTSettings& Settings = S->GetSettings();
		const FString Code = PTColor::ToHex(Settings.Accent);
		const bool bAlready = Settings.CustomColors.ContainsByPredicate([&Code](const FLinearColor& C) { return PTColor::ToHex(C) == Code; });
		if (bAlready || Settings.CustomColors.Num() >= FPTSettings::MaxCustomColors) return;
		FLinearColor Clean;
		PTColor::ParseHex(Code, Clean); // stored exactly as its code
		Settings.CustomColors.Add(Clean);
		S->SaveSettings();
	}
	SyncCustomSwatches();
	RefreshStateVisuals();
}

void SPTMenu::RemoveCurrentColor()
{
	if (APTSubsystem* S = Sub())
	{
		FPTSettings& Settings = S->GetSettings();
		const FString Code = PTColor::ToHex(Settings.Accent);
		if (Settings.CustomColors.RemoveAll([&Code](const FLinearColor& C) { return PTColor::ToHex(C) == Code; }) == 0) return;
		S->SaveSettings(); // the menu keeps the color, it is only no longer in the saved list
	}
	SyncCustomSwatches();
	RefreshStateVisuals();
}

TSharedRef<SWidget> SPTMenu::MakeColorPanel()
{
	PickerHsv = MakeShared<FVector3f>(PTColor::ToHsv(GetPickedAccent()));
	PickerBars.Reset();

	// one row per bar, same look as the rows of the other side panels: name left, value right, bar below
	auto MakeBarRow = [this](SPTColorBar::EKind Kind, int32 Axis, const FText& Name, const FText& Range)
	{
		TSharedPtr<SPTColorBar> Bar;
		TSharedRef<SWidget> Row = SNew(SBorder)
			.BorderImage(RowBox())
			.BorderBackgroundColor(FSlateColor(ControlBg))
			.Padding(FMargin(8.f, 5.f, 8.f, 7.f))
			.ToolTipText(Range)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						FitText(SNew(STextBlock).Text(Name).Font(Font(FontSize::Body)).ColorAndOpacity(FSlateColor(TextNormal)), HAlign_Left)
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SAssignNew(PickerNumbers[Axis], STextBlock).Font(Font(FontSize::Body, true)).ColorAndOpacity(FSlateColor(TextTitle))
					]
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBox).HeightOverride(16.f)
					[
						SAssignNew(Bar, SPTColorBar)
						.Kind(Kind)
						.Hsv(PickerHsv)
						.OnValue([this, Axis](float Value, bool bFinished)
						{
							if (!PickerHsv.IsValid()) return;
							(*PickerHsv)[Axis] = Value;
							ApplyPickerColor(bFinished);
						})
					]
				]
			];
		PickerBars.Add(Bar);
		return Row;
	};

	TSharedRef<SWrapBox> Saved = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(6.f, 6.f));
	for (int32 i = 0; i < FPTSettings::MaxCustomColors; ++i) Saved->AddSlot()[MakeCustomSwatch(i)];

	auto CanSave = [this]()
	{
		const APTSubsystem* S = Sub();
		if (!S) return false;
		const FPTSettings& Settings = const_cast<APTSubsystem*>(S)->GetSettings();
		const FString Code = PTColor::ToHex(Settings.Accent);
		return Settings.CustomColors.Num() < FPTSettings::MaxCustomColors
			&& !Settings.CustomColors.ContainsByPredicate([&Code](const FLinearColor& C) { return PTColor::ToHex(C) == Code; });
	};
	auto IsSaved = [this]()
	{
		const APTSubsystem* S = Sub();
		if (!S) return false;
		const FPTSettings& Settings = const_cast<APTSubsystem*>(S)->GetSettings();
		const FString Code = PTColor::ToHex(Settings.Accent);
		return Settings.CustomColors.ContainsByPredicate([&Code](const FLinearColor& C) { return PTColor::ToHex(C) == Code; });
	};
	TSharedRef<SWidget> SaveButton = MakeButton(LOCTEXT("ColorSave", "Save color"), [this]() { SaveCurrentColor(); });
	TSharedRef<SWidget> RemoveButton = MakeButton(LOCTEXT("ColorRemove", "Remove"), [this]() { RemoveCurrentColor(); });
	SaveButton->SetToolTipText(LOCTEXT("ColorSaveTip", "Keep this color under Saved colors (up to 12)"));
	RemoveButton->SetToolTipText(LOCTEXT("ColorRemoveTip", "Take the chosen color out of Saved colors"));

	TSharedRef<SWidget> Panel = MakeSidePanel(LOCTEXT("MenuColor", "Menu color"), LOCTEXT("ColorPanelInfo", "Drag the bars or click on them: hue, saturation and brightness, like the game's color picker. The menu shows the color right away.\nColor code: paste a code like #FF8800 and press Enter.\nSave color keeps the color under Saved colors (up to 12, also shown in the Menu card). Remove takes the chosen saved color out again."), [this]() { bColorPanelOpen = false; },
		SNew(SVerticalBox)
		// the three bars
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Row)
		[
			MakeBarRow(SPTColorBar::EKind::Hue, 0, LOCTEXT("ColorHue", "Hue"), LOCTEXT("ColorHueRange", "Hue: 0 - 360"))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Row)
		[
			MakeBarRow(SPTColorBar::EKind::Saturation, 1, LOCTEXT("ColorSaturation", "Saturation"), LOCTEXT("ColorSaturationRange", "Saturation: 0 - 100"))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Row)
		[
			MakeBarRow(SPTColorBar::EKind::Brightness, 2, LOCTEXT("ColorBrightness", "Brightness"), LOCTEXT("ColorBrightnessRange", "Brightness: 0 - 100"))
		]
		// preview + color code, same row look
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SBorder)
			.BorderImage(RowBox())
			.BorderBackgroundColor(FSlateColor(ControlBg))
			.Padding(FMargin(8.f, 5.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
				[
					SNew(SBorder).BorderImage(OutlineBox()).BorderBackgroundColor(FSlateColor(ControlOutline)).Padding(1.f)
					[
						SAssignNew(PickerPreview, SBorder).BorderImage(White()).Padding(0.f)
						[
							SNew(SBox).WidthOverride(34.f).HeightOverride(22.f)
						]
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SAssignNew(PickerHexBox, SEditableTextBox).Style(&TextBoxStyle())
					.Font(Font(FontSize::Body))
					.BackgroundColor(FSlateColor(ContentBg))
					.ForegroundColor(FSlateColor(TextTitle))
					.HintText(LOCTEXT("ColorHexHint", "#RRGGBB"))
					.ToolTipText(LOCTEXT("ColorHexTip", "Color code: paste or type a code like #FF8800 and press Enter"))
					.SelectAllTextWhenFocused(true)
					.OnTextCommitted_Lambda([this](const FText& Text, ETextCommit::Type Type)
					{
						if (Type == ETextCommit::OnCleared) { SyncPickerWidgets(); return; } // Esc: show the current code again
						FLinearColor Parsed;
						if (PTColor::ParseHex(Text.ToString(), Parsed))
						{
							*PickerHsv = PTColor::ToHsv(Parsed);
							ApplyPickerColor(true);
							if (PickerHexBox.IsValid()) PickerHexBox->SetText(FText::AsCultureInvariant(PTColor::ToHex(Parsed)));
						}
						else if (!Text.IsEmptyOrWhitespace() && PickerHexError.IsValid())
						{
							PickerHexError->SetVisibility(EVisibility::Visible);
						}
						else
						{
							SyncPickerWidgets();
						}
					})
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SAssignNew(PickerHexError, SBox)
			.Visibility(EVisibility::Collapsed)
			[
				SNew(STextBlock).Text(LOCTEXT("ColorHexInvalid", "Not a color code. Example: #FF8800")).Font(Font(FontSize::Small)).ColorAndOpacity(FSlateColor(Danger)).AutoWrapText(true)
			]
		]
		// saved colors: sub title like the other panels, swatches in a row box
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 12.f, 0.f, 6.f)
		[
			SNew(STextBlock).Text(LOCTEXT("ColorSavedTitle", "Saved colors")).Font(Font(FontSize::Body, true)).ColorAndOpacity(FSlateColor(TextTitle))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Row)
		[
			SNew(SBorder)
			.BorderImage(RowBox())
			.BorderBackgroundColor(FSlateColor(ControlBg))
			.Padding(FMargin(8.f, 7.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					Saved
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SAssignNew(PickerSavedEmpty, SBox)
					[
						SNew(STextBlock).Text(LOCTEXT("ColorSavedEmpty", "No saved colors yet.")).Font(Font(FontSize::Small)).ColorAndOpacity(FSlateColor(TextDim)).AutoWrapText(true)
					]
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, Spacing::Block, 0.f, 0.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 6.f, 0.f)
			[
				SNew(SBox).HeightOverride(28.f)[SaveButton]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SNew(SBox).HeightOverride(28.f)[RemoveButton]
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, Spacing::Block, 0.f, 0.f)
		[
			MakeNote(LOCTEXT("ColorNote", "Up to 12 saved colors. They are also shown in the Menu card."))
		]);

	// Save / Remove only when they can do something (follows the menu color and the saved list, no binding)
	TWeakPtr<SWidget> WeakSave = SaveButton;
	TWeakPtr<SWidget> WeakRemove = RemoveButton;
	AddStateVisual(CanSave, [WeakSave](bool bOn, const FLinearColor&) { if (TSharedPtr<SWidget> W = WeakSave.Pin()) W->SetEnabled(bOn); });
	AddStateVisual(IsSaved, [WeakRemove](bool bOn, const FLinearColor&) { if (TSharedPtr<SWidget> W = WeakRemove.Pin()) W->SetEnabled(bOn); });
	// menu color changed elsewhere (color square, saved color): the picker follows; its own changes are left alone
	AddStateVisual([]() { return false; }, [this](bool, const FLinearColor&)
	{
		if (!PickerHsv.IsValid()) return;
		const FLinearColor Accent = GetPickedAccent();
		if (PTColor::ToHex(PTColor::FromHsv(*PickerHsv)) != PTColor::ToHex(Accent)) *PickerHsv = PTColor::ToHsv(Accent);
		SyncPickerWidgets();
	});
	return Panel;
}

TSharedRef<SWidget> SPTMenu::MakeSettingsPage()
{
	TSharedRef<SWrapBox> Swatches = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(6.f, 6.f));
	// the first one is the color the menu theme starts with
	const FLinearColor Colors[] = { PTTheme::StartAccent((int32)PTTheme::Current()), Hex(149, 184, 6), Hex(255, 140, 26), Hex(230, 60, 70), Hex(166, 77, 255), Hex(240, 240, 240) };
	for (const FLinearColor& C : Colors)
	{
		TSharedPtr<SBorder> SwatchBox;
		Swatches->AddSlot()
		[
			MakeColorSwatch(C, [this, C]()
			{
				if (APTSubsystem* S = Sub()) { S->GetSettings().Accent = C; S->SaveSettings(); }
				RefreshStateVisuals();
			}, FText::GetEmpty(), &SwatchBox)
		];
		TWeakPtr<SBorder> WeakSwatch = SwatchBox;
		AddStateVisual([this, C]() { return GetPickedAccent().Equals(C, 0.01f); }, [WeakSwatch](bool bOn, const FLinearColor&)
		{
			if (TSharedPtr<SBorder> B = WeakSwatch.Pin()) B->SetBorderBackgroundColor(FSlateColor(bOn ? IconBright : ControlOutline));
		});
	}
	// "+": opens the color picker panel (outline in the menu color while it is open)
	if (!IsPanelInPage(TEXT("Color")))
	{
		TSharedPtr<SBorder> PlusOutline;
		TSharedPtr<STextBlock> PlusText;
		Swatches->AddSlot()
		[
			SNew(SButton)
			.ButtonStyle(&FlatButton())
			.ToolTipText(LOCTEXT("ColorCustomTip", "Own color: color picker, color code and saved colors"))
			.OnClicked_Lambda([this]()
			{
				const bool bOpen = !bColorPanelOpen;
				CloseSidePanels();
				bColorPanelOpen = bOpen;
				CloseInfoPopup();
				RefreshStateVisuals();
				return FReply::Handled();
			})
			[
				SAssignNew(PlusOutline, SBorder)
				.BorderImage(OutlineBox())
				.Padding(1.f)
				[
					SNew(SBorder).BorderImage(RowBox()).BorderBackgroundColor(FSlateColor(ControlBg)).Padding(0.f).HAlign(HAlign_Center).VAlign(VAlign_Center)
					[
						SNew(SBox).WidthOverride(24.f).HeightOverride(16.f).HAlign(HAlign_Center).VAlign(VAlign_Center)
						[
							SAssignNew(PlusText, STextBlock).Text(FText::AsCultureInvariant(FString(TEXT("+")))).Font(Font(FontSize::Large, true))
						]
					]
				]
			]
		];
		AddAccentOnOff(PlusOutline, PlusText, [this]() { return bColorPanelOpen; });
	}
	// saved colors (pool, hidden while unused)
	TSharedRef<SWrapBox> SavedSwatches = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(6.f, 6.f));
	for (int32 i = 0; i < FPTSettings::MaxCustomColors; ++i) SavedSwatches->AddSlot()[MakeCustomSwatch(i)];
	TSharedRef<SWidget> SavedRow = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f, 0.f, 6.f)
		[
			SNew(STextBlock).Text(LOCTEXT("ColorSavedTitle", "Saved colors")).Font(Font(FontSize::Body)).ColorAndOpacity(FSlateColor(TextNormal))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SavedSwatches
		];
	CustomSwatchRow = SavedRow;

	TSharedRef<SWidget> MenuGroup = MakeGroup(LOCTEXT("GrpMenu", "Menu"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(21.f, 0.f, 0.f, 6.f)
		[
			SNew(STextBlock).Text(LOCTEXT("MenuColor", "Menu color")).Font(Font(FontSize::Body)).ColorAndOpacity(FSlateColor(TextNormal))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(21.f, 0.f, 0.f, 0.f)
		[
			Swatches
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(21.f, 0.f, 0.f, 0.f)
		[
			SavedRow
		]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("MenuInfo", "Menu color: click a color, the whole menu follows right away.\n+: opens the color picker (hue, saturation, brightness, color code). Saved own colors (up to 12) show up here too."))]);

	TSharedRef<SWidget> Keys = MakeGroup(LOCTEXT("GrpKeys", "Key bindings"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[MakeKeyRow(0, LOCTEXT("KeyMenu", "Open menu"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeKeyRow(1, LOCTEXT("KeyNodeUpgrade", "Node Upgrade"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeKeyRow(2, LOCTEXT("KeyChat", "Open chat"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeKeyRow(3, LOCTEXT("KeyGameSpeed", "Game speed"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeKeyRow(4, LOCTEXT("KeyStopwatch", "Stopwatch"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeKeyRow(5, LOCTEXT("KeyHeal", "Heal me"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeKeyRow(7, LOCTEXT("KeyHideHud", "Hide HUD"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeKeyRow(11, LOCTEXT("KeyStats", "Session statistics"))]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, Spacing::Block, 0.f, 0.f)
		[
			MakeConfirmButton(LOCTEXT("KeysClearLabel", "All keys"), LOCTEXT("KeysClearAll", "Clear all"), [this]()
			{
				if (APTSubsystem* S = Sub()) S->ClearBindings(false);
				return LOCTEXT("KeysCleared", "Keys removed. Open menu, Node Upgrade and Open chat keep theirs.");
			}, &KeysClearStatus)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(21.f, 0.f, 0.f, 0.f)
		[
			SNew(STextBlock).Font(Font(FontSize::Small)).ColorAndOpacity(FSlateColor(TextDim)).WrapTextAt(330.f)
			.Visibility_Lambda([this]() { return KeysClearStatus.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
			.Text_Lambda([this]() { return KeysClearStatus; })
		]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("KeysInfo", "Change: click, then press the new key (Esc cancels, Backspace clears the key, except for Open menu, Node Upgrade and Open chat).\nCombinations: hold Ctrl, Shift or Alt (also several) and press a key, a mouse button or turn the wheel. 4 and Alt+4 can do different things.\nFly on / off and fly speeds: the keys are on the Movement page (\"Keys\" next to Fly).\nClear all: removes every key, also the ones on other pages. Open menu, Node Upgrade and Open chat keep theirs.\nSame key: if the key is already used, the other action loses it (no key). Keys of Open menu, Node Upgrade and Open chat are never taken away: change those first."))]);

	TSharedRef<SWidget> Perf = MakeGroup(LOCTEXT("GrpPerf", "Performance"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("PerfShow", "Show performance graph"),
			[this]() { const APTSubsystem* S = Sub(); return S && S->GetSettings().bPerfBarOn; },
			[this](bool b) { if (APTSubsystem* S = Sub()) { S->GetSettings().bPerfBarOn = b; if (b) PTPerf::GResetRequested = true; S->SaveSettings(); } },
			LOCTEXT("TipPerfShow", "Frame time graph with spikes and the cost of this toolkit, on screen"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("PerfLock", "Lock position"),
			[this]() { const APTSubsystem* S = Sub(); return S && S->GetSettings().bPerfBarLocked; },
			[this](bool b) { if (APTSubsystem* S = Sub()) { S->GetSettings().bPerfBarLocked = b; S->SaveSettings(); } },
			LOCTEXT("TipPerfLock", "Hide the drag strip"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("FastBuildSearch", "Faster build menu"),
			PT_SUB_CALL(S->GetFastBuildMenuSearch(), true), PT_SUB_SET(SetFastBuildMenuSearch),
			LOCTEXT("TipFastBuildSearch", "Build menu: opens faster and no stutter while typing in the search. Enter leaves the search bar, and the first click after a search counts.\nIdea and inspiration: the Snappy Build Menu mod by slyfox. With Snappy installed, Snappy does this instead."))]
		+ SVerticalBox::Slot().AutoHeight()[MakeLabeledButton(LOCTEXT("PerfStats", "Statistics"), LOCTEXT("PerfReset", "Reset"), []() { PTPerf::GResetRequested = true; })]
		+ SVerticalBox::Slot().AutoHeight()[MakeLabeledButton(LOCTEXT("PerfPos", "Position"), LOCTEXT("PerfPosReset", "Reset"), [this]()
			{
				if (APTSubsystem* S = Sub()) { S->GetSettings().PerfBarPos = FVector2D(40.f, 300.f); S->SaveSettings(); }
			})]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("PerfInfo",
			"Graph: time of every frame, newest on the right, lines at 60 and 30 fps. Red = spike (a frame over 40 ms, at low fps over twice the usual frame), grey = regular spike (same rhythm, e.g. every 2 s from the game itself), orange = below 30 fps, pink = time used by this toolkit.\n"
			"Game / Draw / GPU: time of the game thread, the render thread and the graphics card. The biggest one limits your fps (\"GPU bound\" = lower graphics settings help, \"CPU bound\" = big factories / many creatures).\n"
			"Toolkit: what this mod costs per frame (tick = its logic, ui = its overlays, hooks = its changes inside the game, summed over all threads). Normally well below 1 %.\n"
			"Log: while the graph is on, every spike (with what happened in that frame) and a summary every 10 s go to Saved/Logs/PioneerToolkit_Perf.log.\n"
			"Move: drag it by the colored strip on its left."))]);

	AddCard(TEXT("Keys"), EPTCardPlace::Left, Keys);
	AddCard(TEXT("Menu"), EPTCardPlace::Right, MenuGroup);
	AddCard(TEXT("Profiles"), EPTCardPlace::Right, MakeProfilesGroup());
	AddCard(TEXT("Performance"), EPTCardPlace::Left, Perf); // left: with all cards on the right the window is too low
	AddCard(TEXT("Layout"), EPTCardPlace::Right, MakeLayoutGroup());
	AddCard(TEXT("Theme"), EPTCardPlace::Right, MakeThemeGroup());
	return ArrangePage(BuildingPage);
}

// ---------------------------------------------------------------- Settings profiles (PTProfiles)

void SPTMenu::RefreshProfileOptions()
{
	ProfileOptions.Reset();
	for (int32 i = 0; i < PTProfiles::Num(); ++i) ProfileOptions.Add(MakeShared<int32>(i));
	if (ProfileCombo.IsValid()) ProfileCombo->RefreshOptions();
}

void SPTMenu::SetProfileStatus(uint8 Result, const FText& OkText)
{
	bProfileStatusError = Result != (uint8)PTProfiles::EResult::Ok;
	switch ((PTProfiles::EResult)Result)
	{
	case PTProfiles::EResult::Ok: ProfileStatus = OkText; break;
	case PTProfiles::EResult::NameEmpty: ProfileStatus = LOCTEXT("ProfileNameEmpty", "Type a name first."); break;
	case PTProfiles::EResult::NameUsed: ProfileStatus = LOCTEXT("ProfileNameUsed", "There is already a profile with this name."); break;
	case PTProfiles::EResult::TooMany: ProfileStatus = FText::Format(LOCTEXT("ProfileTooMany", "Up to {0} profiles."), FText::AsNumber(PTProfiles::MaxProfiles)); break;
	case PTProfiles::EResult::LastOne: ProfileStatus = LOCTEXT("ProfileLastOne", "The last profile can not be deleted."); break;
	case PTProfiles::EResult::FileLocked: ProfileStatus = LOCTEXT("ProfileFileLocked", "PioneerToolkit_Profiles.json could not be read: profiles are off until the next start."); break;
	default: ProfileStatus = FText::GetEmpty(); break;
	}
}

TSharedRef<SWidget> SPTMenu::MakeProfilesGroup()
{
	if (APTSubsystem* S = Sub()) PTProfiles::EnsureLoaded(S->GetSettings().GetOwn());
	RefreshProfileOptions();
	auto ProfileName = [](int32 Index) -> FText
	{
		return Index >= 0 && Index < PTProfiles::Num() ? FText::AsCultureInvariant(PTProfiles::GetName(Index)) : LOCTEXT("ProfileNone", "No profile");
	};

	TSharedRef<SWidget> ChooseRow =
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(21.f, 0.f, 8.f, 0.f)
		[
			FitText(SNew(STextBlock).Text(LOCTEXT("ProfileLabel", "Profile")).Font(Font(FontSize::Body)).ColorAndOpacity(FSlateColor(TextNormal)), HAlign_Left)
		]
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SBox).WidthOverride(180.f).HeightOverride(30.f)
			[
				SNew(SBorder).BorderImage(OutlineBox()).Padding(1.f).BorderBackgroundColor(FSlateColor(ControlOutline))
				[
					SAssignNew(ProfileCombo, SComboBox<TSharedPtr<int32>>)
					.OptionsSource(&ProfileOptions)
					.ButtonStyle(&DarkButton())
					.ContentPadding(FMargin(8.f, 0.f))
					.ToolTipText(LOCTEXT("TipProfileChoose2", "Switch to another profile: its settings are applied right away. Changes you did not save are dropped"))
					.OnGenerateWidget_Lambda([ProfileName](TSharedPtr<int32> Option) -> TSharedRef<SWidget>
					{
						return SNew(SBox).Padding(FMargin(6.f, 3.f))
						[
							SNew(STextBlock).Text(ProfileName(Option.IsValid() ? *Option : -1)).Font(Font(FontSize::Body)).ColorAndOpacity(FSlateColor(Fixed::TextNormal))
						];
					})
					.OnSelectionChanged_Lambda([this](TSharedPtr<int32> Option, ESelectInfo::Type Info)
					{
						if (Info == ESelectInfo::Direct || !Option.IsValid()) return;
						// the menu is built again in the next frame (all switches, sliders and colors show the profile)
						if (APTSubsystem* S = Sub()) S->SwitchSettingsProfile(*Option);
					})
					[
						// "*": changes that are not saved in the profile yet (Save button)
						TrackAccent(SNew(STextBlock).Font(Font(FontSize::Body, true))
						.Text_Lambda([this, ProfileName]()
						{
							const FText Name = ProfileName(PTProfiles::GetActive());
							const APTSubsystem* S = Sub();
							return S && PTProfiles::IsModified(S->GetSettings()) ? FText::Format(LOCTEXT("ProfileUnsaved", "{0} *"), Name) : Name;
						}))
					]
				]
			]
		];

	auto SmallButton = [this](const FText& Label, const FText& Tip, TFunction<void()> OnClick) -> TSharedRef<SWidget>
	{
		TSharedRef<SWidget> Button = MakeButton(Label, MoveTemp(OnClick));
		Button->SetToolTipText(Tip);
		return SNew(SBox).WidthOverride(80.f).HeightOverride(28.f)[Button];
	};
	TSharedRef<SWidget> NameRow =
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(21.f, 0.f, 6.f, 0.f)
		[
			SNew(SBox).HeightOverride(28.f)
			[
				SAssignNew(ProfileNameBox, SEditableTextBox).Style(&TextBoxStyle())
				.Font(Font(FontSize::Body))
				.BackgroundColor(FSlateColor(ContentBg))
				.ForegroundColor(FSlateColor(TextTitle))
				.HintText(LOCTEXT("ProfileNameHint", "Name"))
				.ToolTipText(LOCTEXT("TipProfileName", "Name for New or Rename"))
				.SelectAllTextWhenFocused(true)
			]
		]
		+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
		[
			SmallButton(LOCTEXT("ProfileNew", "New"), LOCTEXT("TipProfileNew", "New profile with the settings in use, under the name on the left"), [this]()
			{
				APTSubsystem* S = Sub();
				if (!S || !ProfileNameBox.IsValid()) return;
				const FString Name = PTProfiles::CleanName(ProfileNameBox->GetText().ToString());
				const uint8 Result = S->AddSettingsProfile(Name);
				SetProfileStatus(Result, FText::Format(LOCTEXT("ProfileAdded2", "Profile \"{0}\" created."), FText::AsCultureInvariant(Name)));
				if (Result == (uint8)PTProfiles::EResult::Ok) ProfileNameBox->SetText(FText::GetEmpty());
				RefreshProfileOptions();
			})
		]
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SmallButton(LOCTEXT("ProfileRename", "Rename"), LOCTEXT("TipProfileRename", "Give the active profile the name on the left"), [this]()
			{
				if (!ProfileNameBox.IsValid()) return;
				const FString Name = PTProfiles::CleanName(ProfileNameBox->GetText().ToString());
				const uint8 Result = (uint8)PTProfiles::Rename(PTProfiles::GetActive(), Name);
				SetProfileStatus(Result, FText::Format(LOCTEXT("ProfileRenamed", "Renamed to \"{0}\"."), FText::AsCultureInvariant(Name)));
				if (Result == (uint8)PTProfiles::EResult::Ok) ProfileNameBox->SetText(FText::GetEmpty());
				RefreshProfileOptions();
			})
		];

	TSharedRef<SWidget> SaveRow = MakeLabeledButton(LOCTEXT("ProfileSaveLabel", "Save changes in this profile"), LOCTEXT("ProfileSave", "Save"), [this]()
	{
		APTSubsystem* S = Sub();
		if (!S) return;
		SetProfileStatus((uint8)PTProfiles::StoreActive(S->GetSettings().GetOwn()), LOCTEXT("ProfileSaved", "Saved."));
	});

	TSharedRef<SWidget> DeleteRow = MakeConfirmButton(LOCTEXT("ProfileDeleteLabel", "Delete this profile"), LOCTEXT("ProfileDelete", "Delete"), [this]() -> FText
	{
		APTSubsystem* S = Sub();
		if (!S) return FText::GetEmpty();
		const uint8 Result = S->DeleteSettingsProfile();
		SetProfileStatus(Result, LOCTEXT("ProfileDeleted", "Profile deleted."));
		RefreshProfileOptions();
		return ProfileStatus;
	}, &ProfileStatus);

	return MakeGroup(LOCTEXT("GrpProfiles", "Profiles"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Block)[ChooseRow]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Row)[NameRow]
		+ SVerticalBox::Slot().AutoHeight()[SaveRow]
		+ SVerticalBox::Slot().AutoHeight()[DeleteRow]
		+ SVerticalBox::Slot().AutoHeight().Padding(21.f, 2.f, 0.f, 0.f)
		[
			SNew(STextBlock)
			.Font(Font(FontSize::Small))
			.AutoWrapText(true)
			.Text_Lambda([this]() { return ProfileStatus; })
			.ColorAndOpacity_Lambda([this]() { return FSlateColor(bProfileStatusError ? Danger : Good); })
			.Visibility_Lambda([this]() { return ProfileStatus.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
		]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("ProfilesInfo2",
			"Profiles: different sets of settings, e.g. one for building and one for exploring. Pick one in the list and its settings are used right away.\n"
			"Save: keeps the settings in use in the active profile. Only Save changes a profile: a * after the name means there are changes that are not saved, and switching drops them.\n"
			"New: a new profile with the settings in use (type a name first). Rename: gives the active profile the typed name. Delete: removes the active profile (click twice) and switches to the first one.\n"
			"Not part of a profile: language, key bindings, saved colors, flying right now, Iris found.\n"
			"Multiplayer: as a joined player, the world settings of a profile are kept for your own games; the server's stay in use."))]);
}

TSharedRef<SWidget> SPTMenu::MakeLayoutGroup()
{
	// three shapes of the same menu; a click builds it again before the next frame
	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	auto Add = [this, &Row](EPTMenuLayout Value, const FText& Label, const FText& Tip)
	{
		Row->AddSlot().FillWidth(1.f).Padding(3.f, 0.f)
		[
			MakeIrisChoiceButton(Label, Tip, [this, Value]() { return Layout == Value; }, [this, Value]() { if (APTSubsystem* S = Sub()) S->SetMenuLayout((int32)Value); })
		];
	};
	Add(EPTMenuLayout::Window, LOCTEXT("LayoutWindow", "Default"), LOCTEXT("LayoutWindowTip", "A window in the middle of the screen, can be moved"));
	Add(EPTMenuLayout::Ring, LOCTEXT("LayoutRing", "Ring"), LOCTEXT("LayoutRingTip", "The pages on a ring, their options left and right of it"));
	Add(EPTMenuLayout::Edge, LOCTEXT("LayoutEdge", "Side bar"), LOCTEXT("LayoutEdgeTip", "A bar at the left or right edge of the screen, the game stays visible"));
	return MakeGroup(LOCTEXT("GrpLayout", "Menu layout"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Row]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("LayoutInfo", "Default: the menu in the middle of the screen, drag it anywhere.\nRing: pages on a ring, their options left and right of it.\nSide bar: at the left or right edge of the screen, \"Switch side\" changes the side, \"Collapse\" leaves only the icons.\nAll layouts have the same options. The layout is the same in every profile."))]);
}

TSharedRef<SWidget> SPTMenu::MakeLanguageButton()
{
	// flag of the language shown now; click opens / closes the language panel
	return SNew(SButton)
		.ButtonStyle(&FlatButton())
		.ContentPadding(FMargin(2.f))
		.ToolTipText(LOCTEXT("LanguageTip", "Language"))
		.OnClicked_Lambda([this]()
		{
			const bool bOpen = !bLanguagePanelOpen;
			CloseSidePanels();
			bLanguagePanelOpen = bOpen;
			CloseInfoPopup();
			return FReply::Handled();
		})
		[
			SNew(SBorder)
			.BorderImage(White())
			.Padding(1.f)
			.BorderBackgroundColor_Lambda([this]() { return FSlateColor(bLanguagePanelOpen ? GetAccent() : FLinearColor::Transparent); })
			[
				SNew(SImage)
				.Image_Lambda([]() { const PTLoc::FLanguage* L = PTLoc::FindLanguage(PTLoc::GetActiveCode()); return Icon(L ? L->FlagIcon : FString(TEXT("flag_en"))); })
				.DesiredSizeOverride(FVector2D(24.f, 16.f))
			]
		];
}

TSharedRef<SWidget> SPTMenu::MakeLanguageRow(const FString& Setting, const FString& FlagIcon, TAttribute<FText> Name)
{
	auto IsChosen = [this, Setting]() { const APTSubsystem* S = Sub(); return S && S->GetLanguageSetting() == Setting; };
	// Auto row: the flag of the game's language
	TSharedRef<SImage> Flag = SNew(SImage).DesiredSizeOverride(FVector2D(30.f, 20.f));
	if (FlagIcon.IsEmpty())
	{
		Flag->SetImage(TAttribute<const FSlateBrush*>::CreateLambda([]() { const PTLoc::FLanguage* L = PTLoc::FindLanguage(PTLoc::GetGameLanguageCode()); return Icon(L ? L->FlagIcon : FString(TEXT("flag_en"))); }));
	}
	else
	{
		Flag->SetImage(Icon(FlagIcon));
	}
	return SNew(SBox).HeightOverride(34.f)
	[
		SNew(SBorder)
		.BorderImage(OutlineBox())
		.Padding(1.f)
		.BorderBackgroundColor_Lambda([this, IsChosen]() { return FSlateColor(IsChosen() ? GetAccent() : ControlOutline); })
		[
			SNew(SButton)
			.ButtonStyle(&DarkButton())
			.ContentPadding(FMargin(8.f, 0.f))
			.VAlign(VAlign_Center)
			.OnClicked_Lambda([this, Setting]() { if (APTSubsystem* S = Sub()) S->SetLanguage(Setting); return FReply::Handled(); })
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
				[
					SNew(SBox).WidthOverride(30.f).HeightOverride(20.f)
					[
						Flag
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text(Name).Font(Font(FontSize::Body, true))
					.ColorAndOpacity_Lambda([this, IsChosen]() { return FSlateColor(IsChosen() ? GetAccent() : TextNormal); })
				]
			]
		]
	];
}

TSharedRef<SWidget> SPTMenu::MakeLanguagePanel()
{
	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	// Auto: follows the game's language (English when the toolkit does not have it)
	List->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Section)
	[
		// the flag in front shows which language the game runs in
		MakeLanguageRow(TEXT("auto"), FString(), LOCTEXT("LanguageAuto", "Auto"))
	];
	for (const PTLoc::FLanguage& L : PTLoc::GetLanguages())
	{
		List->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Block)[MakeLanguageRow(L.Code, L.FlagIcon, L.NativeName)];
	}

	return MakeSidePanel(LOCTEXT("LanguageTitle", "Language"), LOCTEXT("LanguageInfo", "Auto: the toolkit uses the language the game runs in (English if the toolkit does not have it).\nFlag: the toolkit always uses this language, whatever the game uses."), [this]() { bLanguagePanelOpen = false; },
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SNew(SScrollBox)
			+ SScrollBox::Slot()
			[
				List
			]
		]);
}

#undef LOCTEXT_NAMESPACE
