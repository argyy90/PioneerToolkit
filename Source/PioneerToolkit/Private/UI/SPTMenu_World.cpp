// World page.
// Part of SPTMenu: the menu is split by page, the window itself and the shared building blocks are in SPTMenu.cpp.
#include "UI/SPTMenuInternal.h"

#define LOCTEXT_NAMESPACE "PioneerToolkit"

using namespace PTStyle;
using namespace PTMenuUtil;

TSharedRef<SWidget> SPTMenu::MakeWorldPage()
{
	// quick time buttons
	struct FTimePreset { const TCHAR* Icon; const TCHAR* Name; float Hours; };
	static const FTimePreset TimePresets[] =
	{
		{ TEXT("t_sunrise"), TEXT("Sunrise (6:00)"), 6.f },
		{ TEXT("w_clear"),   TEXT("Noon (12:00)"),   12.f },
		{ TEXT("t_sunset"),  TEXT("Sunset (18:00)"), 18.f },
		{ TEXT("t_moon"),    TEXT("Midnight (0:00)"), 0.f },
	};
	TSharedRef<SHorizontalBox> TimeButtons = SNew(SHorizontalBox);
	for (const FTimePreset& P : TimePresets)
	{
		const float Hours = P.Hours;
		TimeButtons->AddSlot().FillWidth(1.f).HAlign(HAlign_Center) // spread evenly over the card
		[
			SNew(SButton)
			.ButtonStyle(&FlatButton())
			.ContentPadding(0.f)
			.ToolTipText(FText::FromString(P.Name))
			.OnClicked_Lambda([this, Hours]() { if (APTSubsystem* S = Sub()) S->SetTimeOfDayHours(Hours); return FReply::Handled(); })
			[
				SNew(SBorder)
				.BorderImage(White())
				.Padding(1.f)
				.BorderBackgroundColor_Lambda([this, Hours]()
				{
					// highlight the preset the clock is at (within 30 minutes)
					const APTSubsystem* S = Sub();
					const float Now = S ? S->GetTimeOfDayHours() : -10.f;
					const float Distance = FMath::Abs(FMath::Fmod(Now - Hours + 36.f, 24.f) - 12.f); // hours, across midnight
					return FSlateColor(Distance < 0.5f ? GetAccent() : ControlOutline);
				})
				[
					SNew(SBorder)
					.BorderImage(White())
					.BorderBackgroundColor(FSlateColor(ControlBg))
					.Padding(5.f)
					[
						SNew(SImage).Image(Icon(P.Icon)).DesiredSizeOverride(FVector2D(28.f, 28.f)).ColorAndOpacity(FSlateColor(FLinearColor(0.85f, 0.85f, 0.85f)))
					]
				]
			]
		];
	}

	TSharedRef<SWidget> Time = MakeGroup(LOCTEXT("GrpTime", "Time"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeSlider(LOCTEXT("TimeOfDay", "Time of day"), 0.f, 23.99f,
				[this]() { const APTSubsystem* S = Sub(); return S ? S->GetTimeOfDayHours() : 12.f; },
				[this](float V) { if (APTSubsystem* S = Sub()) S->SetTimeOfDayHours(V); },
				[](float V)
				{
					const int32 TotalMinutes = FMath::FloorToInt(V * 60.f);
					return FText::FromString(FString::Printf(TEXT("%02d:%02d"), TotalMinutes / 60, TotalMinutes % 60));
				})
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(21.f, 6.f, 0.f, 4.f)[TimeButtons]
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("PauseTime", "Pause time of day"), PT_SUB_CALL(S->IsTimeOfDayPaused(), false), PT_SUB_SET(SetTimeOfDayPaused), LOCTEXT("TipSetTimeOfDayPaused", "The sun stops moving"))]);

	TSharedPtr<STextBlock> PauseGameLabel;
	TSharedRef<SWidget> Game = MakeGroup(LOCTEXT("GrpGame", "Game"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("PauseGame", "Pause game"), PT_SUB_CALL(S->IsGamePausedPT(), false), PT_SUB_SET(SetGamePausedPT), LOCTEXT("TipSetGamePausedPT", "Everything stops, you can still move"), &PauseGameLabel)]
		// Session statistics (2.0.1): on / off and the window
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				MakeToggle(LOCTEXT("StatsToggle", "Statistics"), PT_SUB_CALL(S->GetStatsOn(), true), PT_SUB_SET(SetStatsOn),
					LOCTEXT("StatsToggleTip", "Counts what you build, produce and sink, deaths and distance. Off: the toolkit tracks nothing"))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(80.f).HeightOverride(28.f)
				.IsEnabled_Lambda([this]() { const APTSubsystem* S = Sub(); return S && S->GetStatsOn(); })
				[
					MakeButton(LOCTEXT("StatsOpen", "Open"), [this]() { if (APTSubsystem* S = Sub()) { CloseSidePanels(); S->OpenSessionStats(); } })
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(21.f, 12.f, 0.f, 2.f)
		[
			SNew(STextBlock).Text(LOCTEXT("GrpGameSpeed", "Game speed")).Font(Font(FontSize::Body)).ColorAndOpacity(FSlateColor(TextNormal))
		]
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("GameSpeedOn", "Speed up the game"), PT_SUB_CALL(S->IsGameSpeedActive(), false), PT_SUB_SET(SetGameSpeedActive), LOCTEXT("TipSetGameSpeedActive", "Runs the whole game faster"))]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, Spacing::Block, 0.f, 0.f)
		[
			MakeSlider(LOCTEXT("GameSpeedValue", "Speed"), 1.f, 10.f,
				[this]() { const APTSubsystem* S = Sub(); return S ? S->GetGameSpeed() : 2.f; },
				[this](float V) { if (APTSubsystem* S = Sub()) S->SetGameSpeed(V); },
				[](float V) { return FText::FromString(FString::Printf(TEXT("%.1fx"), FMath::RoundToFloat(V * 2.f) / 2.f)); })
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, Spacing::Block, 0.f, 0.f)[MakeKeyRow(3, LOCTEXT("GameSpeedKey", "Toggle key"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("GameSpeedHud", "Show game speed on screen"), PT_SUB_CALL(S->GetShowGameSpeedHud(), true), PT_SUB_SET(SetShowGameSpeedHud), LOCTEXT("TipSetShowGameSpeedHud", "Game speed at the left of the screen"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("GameSpeedInfo", "Game speed: factories, day and night and creatures all run faster.\nKey: switches between 1x and this speed.\nStart: every game starts at 1x."))]);
	MarkHostOnly(PauseGameLabel); // multiplayer: only the host can pause the game

	TSharedRef<SWrapBox> WeatherButtons = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(6.f, 6.f));
	for (int32 i = 0; i < APTSubsystem::GetWeatherCount(); ++i)
	{
		TSharedPtr<SBorder> WeatherBox;
		TSharedPtr<SImage> WeatherImage;
		WeatherButtons->AddSlot()
		[
			SNew(SButton)
			.ButtonStyle(&FlatButton())
			.ContentPadding(0.f)
			.ToolTipText(FText::FromString(APTSubsystem::GetWeatherName(i)))
			.OnClicked_Lambda([this, i]() { if (APTSubsystem* S = Sub()) S->SetForcedWeather(i); RefreshStateVisuals(); return FReply::Handled(); })
			[
				SAssignNew(WeatherBox, SBorder)
				.BorderImage(White())
				.Padding(1.f)
				[
					SNew(SBorder)
					.BorderImage(White())
					.BorderBackgroundColor(FSlateColor(ControlBg))
					.Padding(6.f)
					[
						SAssignNew(WeatherImage, SImage)
						.Image(Icon(APTSubsystem::GetWeatherIcon(i)))
						.DesiredSizeOverride(FVector2D(34.f, 34.f))
					]
				]
			]
		];
		TWeakPtr<SBorder> WeakBox = WeatherBox;
		TWeakPtr<SImage> WeakImage = WeatherImage;
		AddStateVisual([this, i]() { const APTSubsystem* S = Sub(); return S && S->GetForcedWeather() == i; },
			[WeakBox, WeakImage](bool bOn, const FLinearColor& Accent)
			{
				if (TSharedPtr<SBorder> B = WeakBox.Pin()) B->SetBorderBackgroundColor(FSlateColor(bOn ? Accent : ControlOutline));
				if (TSharedPtr<SImage> I = WeakImage.Pin()) I->SetColorAndOpacity(FSlateColor(bOn ? Accent : FLinearColor(0.85f, 0.85f, 0.85f)));
			});
	}

	TSharedRef<SWidget> Weather = MakeGroup(LOCTEXT("GrpWeather", "Weather"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Block)[MakeToggle(LOCTEXT("NoFog", "No fog"), PT_SUB_CALL(S->GetNoFog(), false), PT_SUB_SET(SetNoFog), LOCTEXT("TipSetNoFog", "Removes the fog"))]
		+ SVerticalBox::Slot().AutoHeight()[WeatherButtons]
		+ SVerticalBox::Slot().AutoHeight().Padding(4.f, 8.f, 0.f, 0.f)
		[
			TrackAccent(SNew(STextBlock).Font(Font(FontSize::Body, true))
			.Text_Lambda([this]() { const APTSubsystem* S = Sub(); return FText::FromString(S ? APTSubsystem::GetWeatherName(S->GetForcedWeather()) : FString()); }))
		]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("WeatherInfo", "Weather: kept until you pick Game default.\nChange: fades in within a few seconds."))]);

	// creatures: the game's own settings, read from the game each time (the game's menus and this one show the same)
	HostilityOptions.Reset();
	for (int32 Mode = 0; Mode < 3; ++Mode) HostilityOptions.Add(MakeShared<int32>(Mode));
	auto HostilityLabel = [](int32 Mode)
	{
		switch (Mode)
		{
		case 1: return LOCTEXT("HostPassive", "Passive");
		case 2: return LOCTEXT("HostRetaliate", "Retaliate");
		default: return LOCTEXT("HostDefault", "Default");
		}
	};
	auto HostilityTip = [](int32 Mode)
	{
		switch (Mode)
		{
		case 1: return LOCTEXT("TipHostPassive", "Creatures ignore you");
		case 2: return LOCTEXT("TipHostRetaliate", "Creatures only fight back when you attack them");
		default: return LOCTEXT("TipHostDefault", "Creatures behave as normal");
		}
	};

	TSharedRef<SWidget> HostilityRow =
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(21.f, 0.f, 8.f, 0.f)
		[
			FitText(SNew(STextBlock).Text(LOCTEXT("CreatureHostility", "Creature hostility")).Font(Font(FontSize::Body)).ColorAndOpacity(FSlateColor(TextNormal)), HAlign_Left)
		]
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SBox).WidthOverride(150.f).HeightOverride(30.f)
			[
				SNew(SBorder).BorderImage(White()).Padding(1.f).BorderBackgroundColor(FSlateColor(ControlOutline))
				[
					SNew(SComboBox<TSharedPtr<int32>>)
					.OptionsSource(&HostilityOptions)
					.ButtonStyle(&DarkButton())
					.ContentPadding(FMargin(8.f, 0.f))
					.ToolTipText(LOCTEXT("TipCreatureHostility", "The game's option Creature Hostility (Options > Gameplay)"))
					.OnGenerateWidget_Lambda([HostilityLabel, HostilityTip](TSharedPtr<int32> Option) -> TSharedRef<SWidget>
					{
						const int32 Mode = Option.IsValid() ? *Option : 0;
						return SNew(SBox).Padding(FMargin(6.f, 3.f)).ToolTipText(HostilityTip(Mode))
						[
							SNew(STextBlock).Text(HostilityLabel(Mode)).Font(Font(FontSize::Body)).ColorAndOpacity(FSlateColor(TextNormal))
						];
					})
					.OnSelectionChanged_Lambda([this](TSharedPtr<int32> Option, ESelectInfo::Type Info)
					{
						if (Info == ESelectInfo::Direct || !Option.IsValid()) return;
						if (APTSubsystem* S = Sub()) S->SetCreatureHostility(*Option);
					})
					[
						// the value the game has right now (also when changed in the game's own options)
						TrackAccent(SNew(STextBlock).Font(Font(FontSize::Body, true))
						.Text_Lambda([this, HostilityLabel]() { const APTSubsystem* S = Sub(); return HostilityLabel(S ? S->GetCreatureHostility() : 0); }))
					]
				]
			]
		];

	TSharedRef<SWidget> Creatures = MakeGroup(LOCTEXT("GrpCreatures", "Creatures"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Block)[HostilityRow]
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("Arachnophobia", "Arachnophobia mode"), PT_SUB_CALL(S->GetArachnophobiaMode(), false), PT_SUB_SET(SetArachnophobiaMode), LOCTEXT("TipArachnophobia", "Stingers become cats, also their sounds"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("CreaturesInfo2", "These are the game's own options (Options > Gameplay): this menu changes them in the game, and changes made there show here.\nHostility: Default, creatures behave as normal. Passive: creatures ignore you. Retaliate: they only fight back.\nArachnophobia mode: Stingers are shown as cats and meow."))]);

	return MakeTwoColumns(
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Card)[Time]
		+ SVerticalBox::Slot().AutoHeight()[Weather],
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Card)[Game]
		+ SVerticalBox::Slot().AutoHeight()[Creatures]);
}

#undef LOCTEXT_NAMESPACE
