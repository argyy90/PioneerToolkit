// Movement & Player page and its side panels: fly speed, hoverpack, creature filters.
// Part of SPTMenu: the menu is split by page, the window itself and the shared building blocks are in SPTMenu.cpp.
#include "UI/SPTMenuInternal.h"

#define LOCTEXT_NAMESPACE "PioneerToolkit"

using namespace PTStyle;
using namespace PTMenuUtil;

TSharedRef<SWidget> SPTMenu::MakeFlyPresetRow()
{
	TSharedRef<SWrapBox> Row = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(6.f, 6.f));
	APTSubsystem* S = Sub();
	if (!S) return Row;

	const TArray<FPTFlyPreset>& Presets = S->GetSettings().FlyPresets;
	for (int32 i = 0; i < Presets.Num(); ++i)
	{
		const FPTFlyPreset P = Presets[i];
		Row->AddSlot()
		[
			SNew(SButton)
			.ButtonStyle(&FlatButton())
			.OnClicked_Lambda([this, i]() { if (APTSubsystem* Sx = Sub()) Sx->SetFlyPresetIndex(i); return FReply::Handled(); })
			[
				SNew(SBorder)
				.BorderImage(White())
				.Padding(1.f)
				.BorderBackgroundColor_Lambda([this, i]()
				{
					const APTSubsystem* Sx = Sub();
					return FSlateColor(Sx && Sx->GetFlyPresetIndex() == i ? GetAccent() : ControlOutline);
				})
				[
					SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(ControlBg)).Padding(FMargin(10.f, 4.f))
					[
						SNew(STextBlock)
						.Text(P.GetDisplayLabel())
						.Font(Font(FontSize::Body, true))
						.ColorAndOpacity(FSlateColor(P.Color))
					]
				]
			]
		];
	}
	return Row;
}

TSharedRef<SWidget> SPTMenu::MakeFlySpeedPanel()
{
	// slider position 0..1 on a log scale: 1 m/s .. 1000 m/s, so slow speeds are as easy to set as fast ones
	const float LogMax = FMath::Loge(FPTFlyPreset::MaxSpeed / FPTFlyPreset::MinSpeed);
	auto ToSpeed = [LogMax](float T)
	{
		const float Raw = FPTFlyPreset::MinSpeed * FMath::Exp(FMath::Clamp(T, 0.f, 1.f) * LogMax);
		const float Step = Raw < 20.f ? 1.f : Raw < 100.f ? 5.f : Raw < 400.f ? 10.f : 50.f;
		return FMath::Clamp(FMath::RoundToFloat(Raw / Step) * Step, FPTFlyPreset::MinSpeed, FPTFlyPreset::MaxSpeed);
	};
	auto ToPos = [LogMax](float Speed) { return FMath::Loge(FMath::Max(Speed, FPTFlyPreset::MinSpeed) / FPTFlyPreset::MinSpeed) / LogMax; };

	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	if (const APTSubsystem* S = Sub())
	{
		const TArray<FPTFlyPreset>& Presets = S->GetSettings().FlyPresets;
		for (int32 i = 0; i < Presets.Num(); ++i)
		{
			const FPTFlyPreset P = Presets[i];
			auto GetSpeed = [this, i]() { const APTSubsystem* Sx = Sub(); return Sx && Sx->GetSettings().FlyPresets.IsValidIndex(i) ? Sx->GetSettings().FlyPresets[i].Speed : 0.f; };
			List->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Block)
			[
				SNew(SBox).Padding(FMargin(-21.f, 0.f, 0.f, 0.f)) // the slider indents like in a card, the panel does not
				[
					MakeSlider(P.GetDisplayLabel(), 0.f, 1.f,
						[GetSpeed, ToPos]() { return ToPos(GetSpeed()); },
						[this, i, ToSpeed](float T) { if (APTSubsystem* Sx = Sub()) Sx->SetFlyPresetSpeed(i, ToSpeed(T)); },
						[GetSpeed, P](float) { return FText::Format(LOCTEXT("FlySpeedValue", "{0} m/s  ·  sprint {1} m/s"),
							FText::AsNumber(FMath::RoundToInt(GetSpeed())), FText::AsNumber(FMath::RoundToInt(GetSpeed() * P.SprintMultiplier))); })
				]
			];
		}
	}

	return MakeSidePanel(LOCTEXT("FlySpeedPanelTitle", "Fly speeds"), LOCTEXT("FlySpeedPanelInfo", "Speed of each preset, saved right away.\nSprint: its speed is shown under each slider.\nMaximum: 1000 m/s, faster than that the game can not load the world in time."), [this]() { bFlySpeedPanelOpen = false; },
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().FillHeight(1.f)[SNew(SScrollBox) + SScrollBox::Slot()[List]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, Spacing::Block, 0.f, 0.f)
		[
			SNew(SBox).HeightOverride(28.f)[MakeButton(LOCTEXT("FlySpeedReset", "Default speeds"), [this]() { if (APTSubsystem* S = Sub()) S->ResetFlyPresetSpeeds(); })]
		]);
}

TSharedRef<SWidget> SPTMenu::MakeFlyKeysPanel()
{
	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	// rows indent like in a card, the panel does not
	auto Add = [&List](TSharedRef<SWidget> Row) { List->AddSlot().AutoHeight()[SNew(SBox).Padding(FMargin(-21.f, 0.f, 0.f, 0.f))[Row]]; };
	Add(MakeKeyRow(PTBind::Fly, LOCTEXT("KeyFly", "Fly on / off")));
	if (const APTSubsystem* S = Sub())
	{
		const TArray<FPTFlyPreset>& Presets = S->GetSettings().FlyPresets;
		for (int32 i = 0; i < FMath::Min(Presets.Num(), PTBind::NumFlySpeeds); ++i) Add(MakeKeyRow(PTBind::FlySpeed1 + i, Presets[i].GetDisplayLabel()));
	}
	Add(MakeKeyRow(PTBind::FlyNext, LOCTEXT("FlyNextKey", "Next")));
	Add(MakeKeyRow(PTBind::FlyPrevious, LOCTEXT("FlyPreviousKey", "Previous")));

	return MakeSidePanel(LOCTEXT("FlyKeysTitle", "Fly keys"), LOCTEXT("FlyKeysInfo", "Change: click, then press the new key (Esc cancels, Backspace clears it). Also with Ctrl, Shift, Alt, mouse buttons and the wheel.\nSpeeds: one key for each speed, or next / previous.\nClear all: removes only the keys in this list."), [this]() { bFlyKeysPanelOpen = false; },
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().FillHeight(1.f)[SNew(SScrollBox) + SScrollBox::Slot()[List]]
		+ SVerticalBox::Slot().AutoHeight().Padding(-21.f, Spacing::Block, 0.f, 0.f)
		[
			MakeConfirmButton(LOCTEXT("KeysClearLabel", "All keys"), LOCTEXT("KeysClearAll", "Clear all"), [this]()
			{
				if (APTSubsystem* S = Sub()) S->ClearBindings(true);
				return FText::GetEmpty();
			}, nullptr)
		]);
}

TSharedRef<SWidget> SPTMenu::MakeHoverpackPanel()
{
	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	// slider position 0..1 between Min (read live: the search radius starts at the game's) and Max, in steps
	auto AddSlider = [this, &List](const FText& Label, EPTHoverValue Value, TFunction<float()> Min, float Max, float Step, TFunction<FText(float)> Format)
	{
		auto GetValue = [this, Value]() { const APTSubsystem* S = Sub(); return S ? S->GetHoverpackValue(Value) : 0.f; };
		List->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Block)
		[
			SNew(SBox).Padding(FMargin(-21.f, 0.f, 0.f, 0.f)) // the slider indents like in a card, the panel does not
			[
				MakeSlider(Label, 0.f, 1.f,
					[GetValue, Min, Max]() { return FMath::Clamp((GetValue() - Min()) / FMath::Max(Max - Min(), 1.f), 0.f, 1.f); },
					[this, Value, Min, Max, Step](float T)
					{
						const float V = FMath::RoundToFloat(FMath::Lerp(Min(), Max, T) / Step) * Step;
						if (APTSubsystem* S = Sub()) S->SetHoverpackValue(Value, FMath::Clamp(V, Min(), Max));
					},
					[GetValue, Format](float) { return Format(GetValue()); })
			]
		];
	};
	auto Number = [](float V)
	{
		FNumberFormattingOptions Opt;
		Opt.SetMinimumFractionalDigits(0).SetMaximumFractionalDigits(1);
		return FText::AsNumber(V, &Opt);
	};
	auto Speed = [Number](float V) { return FText::Format(LOCTEXT("HoverSpeedValue", "{0} m/s"), Number(V)); };
	auto One = []() { return 1.f; };

	AddSlider(LOCTEXT("HoverSpeed", "Speed"), EPTHoverValue::Speed, One, FPTHoverpack::MaxSpeed, 1.f, Speed);
	AddSlider(LOCTEXT("HoverSprintSpeed", "Sprint speed"), EPTHoverValue::SprintSpeed, One, FPTHoverpack::MaxSprintSpeed, 1.f, Speed);
	AddSlider(LOCTEXT("HoverAcceleration", "Acceleration"), EPTHoverValue::Acceleration, One, FPTHoverpack::MaxAcceleration, 1.f,
		[Number](float V) { return FText::Format(LOCTEXT("HoverAccelerationValue", "{0} m/s²"), Number(V)); });
	auto FrictionText = [Number](float V) { return V >= FPTHoverpack::StopAtOnce ? LOCTEXT("HoverStopAtOnce", "stops at once") : Number(V); };
	auto Zero = []() { return 0.f; };
	AddSlider(LOCTEXT("HoverFriction", "Friction"), EPTHoverValue::Friction, Zero, FPTHoverpack::StopAtOnce, 0.1f, FrictionText);
	AddSlider(LOCTEXT("HoverVerticalFriction", "Friction up / down"), EPTHoverValue::VerticalFriction, Zero, FPTHoverpack::StopAtOnce, 0.1f, FrictionText);
	AddSlider(LOCTEXT("HoverSearchRadius", "Search radius"), EPTHoverValue::SearchRadius,
		[this]() { const APTSubsystem* S = Sub(); return S ? S->GetHoverpackGameRadius() : 62.f; }, FPTHoverpack::MaxRadius, 10.f,
		[Number](float V) { return FText::Format(LOCTEXT("PlayerListMeters", "{0} m"), Number(V)); });
	// only while the speed that was set can not be reached
	List->AddSlot().AutoHeight()
	[
		SNew(STextBlock)
		.Font(Font(FontSize::Small))
		.ColorAndOpacity(FSlateColor(Warning))
		.AutoWrapText(true)
		.Text_Lambda([this]()
		{
			const APTSubsystem* S = Sub();
			if (!S) return FText::GetEmpty();
			const float Reach = S->GetHoverpackReachableSpeed();
			if (Reach >= S->GetHoverpackValue(EPTHoverValue::SprintSpeed)) return FText::GetEmpty();
			return FText::Format(LOCTEXT("HoverReach", "With this acceleration and friction you reach about {0} m/s."), FText::AsNumber(FMath::RoundToInt(Reach)));
		})
	];

	return MakeSidePanel(LOCTEXT("Hoverpack", "Hoverpack"), LOCTEXT("HoverpackPanelInfo", "Used while \"Hoverpack\" is on, saved right away.\nAcceleration: how quickly you get to the speed, also up and down.\nFriction: low = you glide on for longer, high = you stop sooner. All the way to the right you stop at once.\nFriction up / down: the same for rising and sinking.\nSearch radius: how far away the power connection or railway can be."), [this]() { bHoverpackPanelOpen = false; },
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().FillHeight(1.f)[SNew(SScrollBox) + SScrollBox::Slot()[List]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, Spacing::Block, 0.f, 0.f)
		[
			SNew(SBox).HeightOverride(28.f)[MakeButton(LOCTEXT("IrisMomentsReset", "Default values"), [this]() { if (APTSubsystem* S = Sub()) S->ResetHoverpackValues(); })]
		]);
}

TSharedRef<SWidget> SPTMenu::MakeMovementPage()
{
	auto MakeFlyBarToggle = [this](const FText& Label, bool FPTSettings::* Member)
	{
		return MakeToggle(Label,
			[this, Member]() { APTSubsystem* S = Sub(); return S ? S->GetSettings().*Member : false; },
			[this, Member](bool b) { if (APTSubsystem* S = Sub()) { S->GetSettings().*Member = b; S->SaveSettings(); } });
	};

	// button at the right of a row (opens a side panel), same size as "Types" / "Filter" in the other cards
	auto PanelButton = [this](const FText& Label, const FText& Tip, TFunction<void()> OnClick, TFunction<bool()> IsOn) -> TSharedRef<SWidget>
	{
		TSharedPtr<SBorder> Box;
		TSharedPtr<STextBlock> Text;
		TSharedRef<SWidget> Result = SNew(SBox).WidthOverride(80.f).HeightOverride(28.f).Visibility(IsPanelInPage(TEXT("FlySpeeds")) ? EVisibility::Collapsed : EVisibility::Visible)
		[
			SAssignNew(Box, SBorder)
			.BorderImage(ControlFrame())
			.Padding(1.f)
			[
				SNew(SButton)
				.ButtonStyle(&DarkButton())
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				.ContentPadding(FMargin(4.f, 0.f))
				.ToolTipText(Tip)
				.OnClicked_Lambda([this, OnClick]() { OnClick(); RefreshStateVisuals(); return FReply::Handled(); })
				[
					FitText(SAssignNew(Text, STextBlock).Text(Label).Font(Font(FontSize::Body, true)))
				]
			]
		];
		AddAccentOnOff(Box, Text, IsOn);
		return Result;
	};
	// "Fly speed" + Edit (like "Heal me" + Heal), the preset buttons and the speed of the active one, all at the text column
	auto FlySpeedBlock = [this, PanelButton]() -> TSharedRef<SWidget>
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(21.f, 0.f, 8.f, 0.f)
				[
					FitText(SNew(STextBlock).Text(LOCTEXT("FlySpeed", "Fly speed")).Font(Font(FontSize::Body)).ColorAndOpacity(FSlateColor(TextNormal)), HAlign_Left)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					PanelButton(LOCTEXT("FlySpeedEdit", "Edit"), LOCTEXT("FlySpeedEditTip", "Change the speed of each preset"),
						[this]() { const bool bOpen = !bFlySpeedPanelOpen; CloseSidePanels(); bFlySpeedPanelOpen = bOpen; CloseInfoPopup(); },
						[this]() { return bFlySpeedPanelOpen; })
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(21.f, 4.f, 0.f, 4.f)[MakeFlyPresetRow()]
			+ SVerticalBox::Slot().AutoHeight().Padding(21.f, 0.f, 0.f, 0.f)
			[
				SNew(STextBlock)
				.Font(Font(FontSize::Small))
				.ColorAndOpacity(FSlateColor(TextDim))
				.Text_Lambda([this]()
				{
					const APTSubsystem* S = Sub();
					const FPTFlyPreset* P = S ? S->GetActiveFlyPreset() : nullptr;
					if (!P) return FText::GetEmpty();
					return FText::Format(LOCTEXT("FlySpeedInfo", "{0} m/s  ·  sprint {1} m/s"),
						FText::AsNumber(FMath::RoundToInt(P->Speed)), FText::AsNumber(FMath::RoundToInt(P->Speed * P->SprintMultiplier)));
				})
			];
	};
	auto FlyToggle = [this]() { return MakeToggle(LOCTEXT("Fly", "Fly"), PT_SUB_CALL(S->IsFlyEnabled(), false), PT_SUB_SET(SetFly), LOCTEXT("TipSetFly", "Fly freely (double-tap Space after landing)")); };
	auto NoClipToggle = [this]() { return MakeToggle(LOCTEXT("NoClip", "No clip"), PT_SUB_CALL(S->IsNoClip(), false), PT_SUB_SET(SetNoClip), LOCTEXT("TipSetNoClip", "Fly through walls and terrain (only while flying)")); };
	auto FlyHudToggle = [this]() { return MakeToggle(LOCTEXT("ShowFlyHud", "Show fly indicator"), PT_SUB_CALL(S->GetShowFlyHud(), false), PT_SUB_SET(SetShowFlyHud), LOCTEXT("TipSetShowFlyHud", "Fly state and speed at the left of the screen")); };
	auto FlyBarToggles = [this, MakeFlyBarToggle]() -> TSharedRef<SWidget>
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f)[MakeFlyBarToggle(LOCTEXT("FlyBarShow", "Show"), &FPTSettings::bFlyBarVisible)]
			+ SHorizontalBox::Slot().FillWidth(1.f)[MakeFlyBarToggle(LOCTEXT("FlyBarLock", "Lock"), &FPTSettings::bFlyBarLocked)]
			+ SHorizontalBox::Slot().FillWidth(1.f)[MakeFlyBarToggle(LOCTEXT("FlyBarVertical", "Vertical"), &FPTSettings::bFlyBarVertical)];
	};

	// Fly: switches first, then the speed (same order as the other cards: switches, then rows with a button)
	TSharedRef<SWidget> Fly = MakeGroup(LOCTEXT("GrpFly", "Fly"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[FlyToggle()]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				MakePanelButton(LOCTEXT("FlySpeedKeys", "Keys"), LOCTEXT("FlyKeysTip", "Set keys for fly on / off and the fly speeds"), &bFlyKeysPanelOpen)
			]
		]
		+ SVerticalBox::Slot().AutoHeight()[NoClipToggle()]
		+ SVerticalBox::Slot().AutoHeight()[FlyHudToggle()]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, Spacing::Block, 0.f, 0.f)[FlySpeedBlock()]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("FlyHint", "Fly again: after landing, double-tap Space.\nNo clip: fly through walls and terrain. Only works while flying, on its own it does nothing (you would fall through the floor).\nKeys: the \"Keys\" button sets keys for fly on / off and the fly speeds.\nChat: !fly, !fly on/off, !fly <s|m|f|vf>, !flyspeeds"))]);

	// Fly bar: its own card, built like "Teleport bar"
	TSharedRef<SWidget> FlyBar = MakeGroup(LOCTEXT("GrpFlyBar", "Fly bar"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[FlyBarToggles()]
		+ SVerticalBox::Slot().AutoHeight()[MakeBarSizeSliders(&FPTSettings::FlyBarWidth, &FPTSettings::FlyBarHeight)]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("FlyBarInfo", "Fly bar: fly on/off and speed buttons on screen.\nMove: drag it by the colored strip."))]);


	// slider for one of the game's own options (PTGameSliders.cpp): range and decimals from the game's slider.
	// Not found: FOV falls back to 70..120, any other is left out
	auto GameSlider = [this](const FText& Label, const FText& Tip, const FString& Id, bool bDegrees) -> TSharedRef<SWidget>
	{
		float Min = 70.f, Max = 120.f;
		int32 Digits = 0;
		const APTSubsystem* Sx = Sub();
		const bool bFound = Sx && Sx->GetGameSliderRange(Id, Min, Max, Digits);
		if (!bFound && !bDegrees) return SNullWidget::NullWidget;
		const float Fallback = bDegrees ? 90.f : Min;
		return SNew(SBox).Padding(FMargin(0.f, Spacing::Block, 0.f, 0.f)).ToolTipText(Tip)
		[
			MakeSlider(Label, Min, Max,
				[this, Id, Fallback]() { const APTSubsystem* S = Sub(); return S ? S->GetGameSlider(Id, Fallback) : Fallback; },
				[this, Id](float V) { if (APTSubsystem* S = Sub()) S->SetGameSlider(Id, V); },
				[Digits, bDegrees](float V)
				{
					FNumberFormattingOptions Opt;
					Opt.SetMinimumFractionalDigits(Digits).SetMaximumFractionalDigits(Digits);
					const FText Num = FText::AsNumber(V, &Opt);
					return bDegrees ? FText::Format(LOCTEXT("FovValue", "{0}°"), Num) : Num;
				})
		];
	};
	TSharedRef<SWidget> Player = MakeGroup(LOCTEXT("GrpPlayer", "Player"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("Invincible", "Invincible"), PT_SUB_CALL(S->IsGod(), false), PT_SUB_SET(SetGod), LOCTEXT("TipSetGod", "You take no damage at all"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeLabeledButton(LOCTEXT("Heal", "Heal me"), LOCTEXT("HealBtn", "Heal"), [this]() { if (APTSubsystem* S = Sub()) S->HealPlayer(); })]
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("NoFallDamage", "No fall damage"), PT_SUB_CALL(S->GetNoFallDamage(), false), PT_SUB_SET(SetNoFallDamage), LOCTEXT("TipSetNoFallDamage", "Falling never hurts"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("NoRadiation", "No radiation"), PT_SUB_CALL(S->GetNoRadiation(), false), PT_SUB_SET(SetNoRadiation), LOCTEXT("TipSetNoRadiation", "Radiation does not damage you"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("ThirdPerson", "Third person"), PT_SUB_CALL(S->IsThirdPerson(), false), PT_SUB_SET(SetThirdPerson), LOCTEXT("TipSetThirdPerson", "See your pioneer from behind. Off = the normal first person view"))]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				MakeToggle(LOCTEXT("Hoverpack", "Hoverpack"), PT_SUB_CALL(S->GetHoverpack(), false), PT_SUB_SET(SetHoverpack), LOCTEXT("TipSetHoverpack", "The hoverpack uses your own values. By default: power connection up to 500 m away and stopping at once instead of gliding on. \"Edit\" changes them"))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				MakePanelButton(LOCTEXT("FlySpeedEdit", "Edit"), LOCTEXT("HoverpackEditTip", "Change speed, sprint speed, acceleration, friction and search radius"), &bHoverpackPanelOpen)
			]
		]
		// field of view and first person equipment scale: the game's own options (Options > Video), so both menus show the same value
		+ SVerticalBox::Slot().AutoHeight()[GameSlider(LOCTEXT("Fov", "Field of view"),
			LOCTEXT("FovTip", "How wide you see. The same setting as Field of view in the game's options (Video), saved there."), TEXT("FG.FOV"), true)]
		+ SVerticalBox::Slot().AutoHeight()[GameSlider(LOCTEXT("FpEquipScale", "First person equipment scale"),
			LOCTEXT("FpEquipScaleTip", "How big your tools and hands look in first person. The same setting as in the game's options (Video), saved there."), TEXT("FG.FirstPersonFOVModifier"), false)]
);

	// toggle + "Filter" button, like "Show all resources on map"
	auto CreatureRow = [this](bool bPassive, TSharedRef<SWidget> Toggle) -> TSharedRef<SWidget>
	{
		const int32 Index = bPassive ? 1 : 0;
		TSharedPtr<SBorder> FilterBox;
		TSharedPtr<STextBlock> FilterText;
		TSharedRef<SWidget> Row = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Toggle]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(80.f).HeightOverride(28.f)
				[
					SAssignNew(FilterBox, SBorder)
					.BorderImage(ControlFrame())
					.Padding(1.f)
					[
						SNew(SButton)
						.ButtonStyle(&DarkButton())
						.HAlign(HAlign_Center)
						.VAlign(VAlign_Center)
						.ContentPadding(0.f)
						.OnClicked_Lambda([this, Index, bPassive]()
						{
							const bool bOpen = !bCreatureFilterOpen[Index];
							CloseSidePanels();
							bCreatureFilterOpen[Index] = bOpen;
							if (bOpen) RebuildCreatureFilter(bPassive);
							RefreshStateVisuals();
							return FReply::Handled();
						})
						[
							SAssignNew(FilterText, STextBlock).Text(LOCTEXT("CreatureFilter", "Filter")).Font(Font(FontSize::Body, true))
						]
					]
				]
			];
		AddAccentOnOff(FilterBox, FilterText, [this, Index]() { return bCreatureFilterOpen[Index]; });
		return Row;
	};

	TSharedRef<SWidget> Combat = MakeGroup(LOCTEXT("GrpCombat", "Combat"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("OneHitKill", "One hit kill (creatures)"), PT_SUB_CALL(S->GetOneHitKill(), false), PT_SUB_SET(SetOneHitKill), LOCTEXT("TipSetOneHitKill", "Creatures die from your first hit"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("NoAmmo", "No ammo"), PT_SUB_CALL(S->GetNoAmmo(), false), PT_SUB_SET(SetNoAmmo), LOCTEXT("TipSetNoAmmo", "Rifle, rebar gun and nobelisk never run out, reloading works as usual"))]
		+ SVerticalBox::Slot().AutoHeight()[CreatureRow(false, MakeToggle(LOCTEXT("ShowEnemyHealth", "Show enemy health"), PT_SUB_CALL(S->GetShowEnemyHealth(), false), PT_SUB_SET(SetShowEnemyHealth), LOCTEXT("TipSetShowEnemyHealth", "Health bar above creatures that attack")))]
		+ SVerticalBox::Slot().AutoHeight()[CreatureRow(true, MakeToggle(LOCTEXT("ShowFriendlyHealth", "Show passive creature health"), PT_SUB_CALL(S->GetShowFriendlyHealth(), false), PT_SUB_SET(SetShowFriendlyHealth), LOCTEXT("TipSetShowFriendlyHealth", "Pink health bar above passive creatures")))]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("EnemyHealthInfo", "No ammo: rifle, rebar gun and nobelisk never run out.\nHealth bars: creatures within 120 m, pink = passive.\nFilter: which creatures, name and numbers."))]);

	AddCard(TEXT("Fly"), EPTCardPlace::Left, Fly);
	AddCard(TEXT("FlyBar"), EPTCardPlace::Left, FlyBar);
	AddCard(TEXT("Player"), EPTCardPlace::Right, Player);
	AddCard(TEXT("Combat"), EPTCardPlace::Right, Combat);
	return ArrangePage(BuildingPage);
}

TSharedRef<SWidget> SPTMenu::MakeCreatureOptionButton(int32 Kind, bool bNames, const FText& Label)
{
	auto IsOn = [this, Kind, bNames]() { const APTSubsystem* S = Sub(); return S && (bNames ? S->GetSettings().bCreatureNames[Kind] : S->GetSettings().bCreatureNumbers[Kind]); };
	return SNew(SBox).HeightOverride(28.f)
	[
		SNew(SBorder)
		.BorderImage(White())
		.Padding(1.f)
		.BorderBackgroundColor_Lambda([this, IsOn]() { return FSlateColor(IsOn() ? GetAccent() : ControlOutline); })
		[
			SNew(SButton)
			.ButtonStyle(&DarkButton())
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			.ContentPadding(0.f)
			.OnClicked_Lambda([this, Kind, bNames]()
			{
				if (APTSubsystem* S = Sub())
				{
					bool& Value = bNames ? S->GetSettings().bCreatureNames[Kind] : S->GetSettings().bCreatureNumbers[Kind];
					Value = !Value;
					S->SaveSettings();
				}
				return FReply::Handled();
			})
			[
				SNew(STextBlock).Text(Label).Font(Font(FontSize::Small, true))
				.ColorAndOpacity_Lambda([this, IsOn]() { return FSlateColor(IsOn() ? GetAccent() : TextDim); })
			]
		]
	];
}

void SPTMenu::RebuildCreatureFilter(bool bPassive)
{
	const int32 Index = bPassive ? 1 : 0;
	APTSubsystem* S = Sub();
	if (!S || !CreatureFilterList[Index].IsValid()) return;
	CreatureFilterList[Index]->ClearChildren();
	CreatureBrushes[Index].Reset();

	const TArray<FPTCreatureType> Types = S->GetCreatureTypes(bPassive);
	if (Types.Num() == 0)
	{
		CreatureFilterList[Index]->AddSlot().AutoHeight()[MakeNote(LOCTEXT("CreatureNone", "No creatures found."))];
		return;
	}
	for (const FPTCreatureType& Type : Types)
	{
		TSharedPtr<FSlateBrush> Brush = MakeShared<FSlateBrush>();
		Brush->SetResourceObject(Type.Icon);
		Brush->ImageSize = FVector2D(26.f, 26.f);
		CreatureBrushes[Index].Add(Brush);
		const FString ClassName = Type.ClassName;
		auto IsShown = [this, ClassName]() { const APTSubsystem* Sx = Sub(); return Sx && Sx->IsCreatureTypeShown(ClassName); };

		CreatureFilterList[Index]->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Row)
		[
			SNew(SButton)
			.ButtonStyle(&FlatButton())
			.ContentPadding(0.f)
			.OnClicked_Lambda([this, ClassName, IsShown]() { if (APTSubsystem* Sx = Sub()) Sx->SetCreatureTypeShown(ClassName, !IsShown()); return FReply::Handled(); })
			[
				SNew(SBorder)
				.BorderImage(White())
				.BorderBackgroundColor(FSlateColor(ControlBg))
				.Padding(FMargin(8.f, 3.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
					[
						SNew(SBorder)
						.BorderImage(White())
						.Padding(1.f)
						.BorderBackgroundColor(FSlateColor(ControlOutline))
						[
							SNew(SBorder)
							.BorderImage(White())
							.BorderBackgroundColor_Lambda([this, IsShown]() { return FSlateColor(IsShown() ? GetAccent() : ControlBg); })
							[
								SNew(SBox).WidthOverride(10.f).HeightOverride(10.f)
							]
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
					[
						SNew(SBox).WidthOverride(26.f).HeightOverride(26.f)
						[
							SNew(SImage).Image(Brush.Get())
							.Visibility(Type.Icon ? EVisibility::Visible : EVisibility::Hidden)
							.ColorAndOpacity_Lambda([IsShown]() { return FSlateColor(FLinearColor(1.f, 1.f, 1.f, IsShown() ? 1.f : 0.35f)); })
						]
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(STextBlock).Text(Type.Name).Font(Font(FontSize::Body))
						.ColorAndOpacity_Lambda([IsShown]() { return FSlateColor(IsShown() ? TextTitle : TextDim); })
					]
				]
			]
		];
	}
}

TSharedRef<SWidget> SPTMenu::MakeCreatureFilterPanel(bool bPassive)
{
	const int32 Index = bPassive ? 1 : 0;
	SAssignNew(CreatureFilterList[Index], SVerticalBox);

	return MakeSidePanel(bPassive ? LOCTEXT("CreatureFilterPassive", "Passive creature health") : LOCTEXT("CreatureFilterEnemy", "Enemy health"), FText::GetEmpty(), [this, Index]() { bCreatureFilterOpen[Index] = false; },
		SNew(SVerticalBox)
		// shown over the bar
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Section)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 4.f, 0.f)[MakeCreatureOptionButton(Index, true, LOCTEXT("CreatureNames", "Name"))]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(4.f, 0.f, 0.f, 0.f)[MakeCreatureOptionButton(Index, false, LOCTEXT("CreatureNumbers", "Health numbers"))]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Section)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 4.f, 0.f)
			[
				SNew(SBox).HeightOverride(28.f)[MakeButton(LOCTEXT("CreatureAll", "All"), [this, bPassive]() { if (APTSubsystem* S = Sub()) S->SetAllCreatureTypesShown(bPassive, true); })]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(4.f, 0.f, 0.f, 0.f)
			[
				SNew(SBox).HeightOverride(28.f)[MakeButton(LOCTEXT("CreatureNoneBtn", "None"), [this, bPassive]() { if (APTSubsystem* S = Sub()) S->SetAllCreatureTypesShown(bPassive, false); })]
			]
		]
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SNew(SScrollBox)
			.ScrollBarThickness(FVector2D(4.f, 4.f))
			+ SScrollBox::Slot()
			[
				CreatureFilterList[Index].ToSharedRef()
			]
		]);
}

#undef LOCTEXT_NAMESPACE
