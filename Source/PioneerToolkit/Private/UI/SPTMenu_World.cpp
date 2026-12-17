// World, Display & Map and Chat pages.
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

	TSharedRef<SWidget> Game = MakeGroup(LOCTEXT("GrpGame", "Game"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("PauseGame", "Pause game"), PT_SUB_CALL(S->IsGamePausedPT(), false), PT_SUB_SET(SetGamePausedPT), LOCTEXT("TipSetGamePausedPT", "Everything stops, you can still move"))]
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

TSharedRef<SWidget> SPTMenu::MakeDisplayPage()
{
	TSharedPtr<SBorder> TimeBarPartsBox;
	TSharedPtr<STextBlock> TimeBarPartsText;
	TSharedRef<SWidget> Screen = MakeGroup(LOCTEXT("GrpScreen", "On screen"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("ShowFps", "Show FPS"), PT_SUB_CALL(S->GetShowFps(), false), PT_SUB_SET(SetShowFps), LOCTEXT("TipSetShowFps", "Frames per second at the top right"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("OwnNotices", "Toolkit notifications"), PT_SUB_CALL(S->GetOwnNotices(), false), PT_SUB_SET(SetOwnNotices), LOCTEXT("TipOwnNotices", "The game's messages at the top left (power out, unlocks, autosave, ...) as toolkit toasts"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("StationInfo", "Station info"),
			[this]() { APTSubsystem* S = Sub(); return !S || S->GetSettings().bStationInfo; },
			[this](bool b) { if (APTSubsystem* S = Sub()) { S->GetSettings().bStationInfo = b; S->SaveSettings(); } },
			LOCTEXT("TipStationInfo", "Box above freight platform, truck station and train station windows: fill level, change per minute, fuel, trains with this stop"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeLabeledButton(LOCTEXT("NoticesPlace", "Notification position"), LOCTEXT("NoticesMove", "Move"),
			[this]() { if (APTSubsystem* S = Sub()) S->SetPlacingNotices(!S->IsPlacingNotices()); })]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				MakeToggle(LOCTEXT("ShowTimeBar", "Show time bar"), PT_SUB_CALL(S->GetShowTimeBar(), false), PT_SUB_SET(SetShowTimeBar), LOCTEXT("TipSetShowTimeBar", "Session, in-game and local time at the top"))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(80.f).HeightOverride(28.f)
				[
					SAssignNew(TimeBarPartsBox, SBorder)
					.BorderImage(White())
					.Padding(1.f)
					[
						SNew(SButton)
						.ButtonStyle(&DarkButton())
						.HAlign(HAlign_Center)
						.VAlign(VAlign_Center)
						.ContentPadding(0.f)
						.ToolTipText(LOCTEXT("TipTimeBarValues", "Choose which times the bar shows"))
						.OnClicked_Lambda([this]()
						{
							const bool bOpen = !bTimeBarPanelOpen; CloseSidePanels(); bTimeBarPanelOpen = bOpen; CloseInfoPopup();
							RefreshStateVisuals();
							return FReply::Handled();
						})
						[
							SAssignNew(TimeBarPartsText, STextBlock).Text(LOCTEXT("TimeBarValues", "Values")).Font(Font(FontSize::Body, true))
						]
					]
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeSlider(LOCTEXT("TimeBarBg", "Time bar background"), 0.f, 100.f,
				[this]() { APTSubsystem* S = Sub(); return S ? S->GetSettings().TimeBarBgOpacity * 100.f : 45.f; },
				[this](float V) { if (APTSubsystem* S = Sub()) { S->GetSettings().TimeBarBgOpacity = FMath::RoundToFloat(V) / 100.f; S->SaveSettings(); } },
				[](float V) { return FText::FromString(FString::Printf(TEXT("%d %%"), FMath::RoundToInt(V))); })
		]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("ScreenInfo2", "Toolkit notifications: the game's messages at the top left (power out, unlocks with what they unlock, autosave countdown, ...) show up as toasts in the toolkit's look, with the game's icon. Off by default, only changes your own screen.\nNotification position: Move shows a sample, drag it anywhere on screen. Right click puts it back to the default place, Move again finishes.\nTime bar: session (since the game started), in-game time and the time of your PC, at the top of the screen.\nValues: choose which of these times the bar shows.\nBackground: how dark the box behind the time bar is (0 % = text only).\nClick the time bar (cursor shown, e.g. while this menu is open) to see the playtime of this save."))]);

	TSharedPtr<SBorder> ResFilterBox, ColFilterBox;
	TSharedPtr<STextBlock> ResFilterText, ColFilterText;
	TSharedRef<SWidget> Map = MakeGroup(LOCTEXT("GrpMap", "Map"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[MakeConfirmButton(LOCTEXT("RevealMap", "Reveal the whole map"), LOCTEXT("RevealBtn", "Reveal"),
			[this]() { APTSubsystem* S = Sub(); return S ? S->RevealMap() : FText::GetEmpty(); }, nullptr)]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				MakeToggle(LOCTEXT("ShowResources", "Show all resources on map"), PT_SUB_CALL(S->GetShowResourcesOnMap(), false), PT_SUB_SET(SetShowResourcesOnMap), LOCTEXT("TipSetShowResourcesOnMap", "All resource nodes on the map"))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(80.f).HeightOverride(28.f)
				[
					SAssignNew(ResFilterBox, SBorder)
					.BorderImage(White())
					.Padding(1.f)
					[
						SNew(SButton)
						.ButtonStyle(&DarkButton())
						.HAlign(HAlign_Center)
						.VAlign(VAlign_Center)
						.ContentPadding(0.f)
						.OnClicked_Lambda([this]()
						{
							const bool bOpen = !bResourceFilterOpen; CloseSidePanels(); bResourceFilterOpen = bOpen; CloseInfoPopup();
							if (bResourceFilterOpen) RebuildResourceFilter(); // types of the world right now
							return FReply::Handled();
						})
						[
							SAssignNew(ResFilterText, STextBlock).Text(LOCTEXT("ResFilter", "Filter")).Font(Font(FontSize::Body, true))
						]
					]
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				MakeToggle(LOCTEXT("ShowCollectibles", "Show collectibles on map"), PT_SUB_CALL(S->GetShowCollectibles(), false), PT_SUB_SET(SetShowCollectibles), LOCTEXT("TipSetShowCollectibles", "Somersloops, mercer spheres, hard drives and power slugs on the map"))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(80.f).HeightOverride(28.f)
				[
					SAssignNew(ColFilterBox, SBorder)
					.BorderImage(White())
					.Padding(1.f)
					[
						SNew(SButton)
						.ButtonStyle(&DarkButton())
						.HAlign(HAlign_Center)
						.VAlign(VAlign_Center)
						.ContentPadding(0.f)
						.OnClicked_Lambda([this]()
						{
							const bool bOpen = !bCollectibleFilterOpen; CloseSidePanels(); bCollectibleFilterOpen = bOpen; CloseInfoPopup();
							if (bCollectibleFilterOpen) RebuildCollectibleFilter(); // item icons are loaded by now
							return FReply::Handled();
						})
						[
							SAssignNew(ColFilterText, STextBlock).Text(LOCTEXT("ColFilter", "Filter")).Font(Font(FontSize::Body, true))
						]
					]
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("MapInfo", "Reveal: no more fog of war on the map (click twice).\nFilter: which resources / collectibles are drawn."))]);

	AddAccentOnOff(TimeBarPartsBox, TimeBarPartsText, [this]() { return bTimeBarPanelOpen; });
	AddAccentOnOff(ResFilterBox, ResFilterText, [this]() { return bResourceFilterOpen; });
	AddAccentOnOff(ColFilterBox, ColFilterText, [this]() { return bCollectibleFilterOpen; });

	TSharedRef<SWidget> Stopwatch = MakeGroup(LOCTEXT("GrpStopwatch", "Stopwatch"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(21.f, 0.f, 12.f, 0.f)
			[
				SNew(SBox).MinDesiredWidth(110.f)
				[
					SNew(STextBlock).Font(Font(FontSize::Display, true))
					.Text_Lambda([this]() { const APTSubsystem* S = Sub(); return SPTStopwatchBar::FormatTime(S ? S->GetStopwatchSeconds() : 0.0); })
					.ColorAndOpacity_Lambda([this]() { const APTSubsystem* S = Sub(); return FSlateColor(S && S->IsStopwatchRunning() ? GetAccent() : TextTitle); })
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 6.f, 0.f)
			[
				SNew(SBox).HeightOverride(28.f)
				[
					SNew(SButton)
					.ButtonStyle(&DarkButton())
					.HAlign(HAlign_Center)
					.VAlign(VAlign_Center)
					.OnClicked_Lambda([this]() { if (APTSubsystem* S = Sub()) S->ToggleStopwatch(); return FReply::Handled(); })
					[
						SNew(STextBlock).Font(Font(FontSize::Body, true)).ColorAndOpacity(FSlateColor(TextNormal))
						.Text_Lambda([this]() { const APTSubsystem* S = Sub(); return S && S->IsStopwatchRunning() ? LOCTEXT("SwStop", "Stop") : LOCTEXT("SwStart", "Start"); })
					]
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SNew(SBox).HeightOverride(28.f)
				[
					MakeButton(LOCTEXT("SwReset", "Reset"), [this]() { if (APTSubsystem* S = Sub()) S->ResetStopwatch(); })
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, Spacing::Block, 0.f, 0.f)[MakeKeyRow(4, LOCTEXT("SwKey", "Start / stop key"))]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
		[
			MakeSlider(LOCTEXT("SwShow", "Show after stop"), 1.f, 61.f,
				[this]() { APTSubsystem* S = Sub(); return S ? S->GetSettings().StopwatchShowSeconds : 5.f; },
				[this](float V) { if (APTSubsystem* S = Sub()) { S->GetSettings().StopwatchShowSeconds = FMath::RoundToFloat(V); S->SaveSettings(); } },
				[](float V) { const int32 Sec = FMath::RoundToInt(V); return Sec >= 61 ? LOCTEXT("SwAlways", "Always") : FText::FromString(FString::Printf(TEXT("%d s"), Sec)); })
		]
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("SwLock", "Lock position"),
			[this]() { APTSubsystem* S = Sub(); return S && S->GetSettings().bStopwatchLocked; },
			[this](bool b) { if (APTSubsystem* S = Sub()) { S->GetSettings().bStopwatchLocked = b; S->SaveSettings(); } })]);

	TSharedRef<SWidget> Screenshots = MakeGroup(LOCTEXT("GrpScreenshots", "Screenshots"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("HideHud", "Hide HUD for screenshots"), PT_SUB_CALL(S->GetHideHudForShots(), false), PT_SUB_SET(SetHideHudForShots), LOCTEXT("TipHideHud", "Hides the game's HUD and everything of the toolkit on screen"))]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, Spacing::Block, 0.f, 0.f)[MakeKeyRow(7, LOCTEXT("HideHudKey", "Hide HUD key"))]
		+ SVerticalBox::Slot().AutoHeight().Padding(21.f, Spacing::Block, 0.f, 0.f)
		[
			SNew(SBox).HeightOverride(28.f)
			[
				MakeButton(LOCTEXT("OpenPhotoMode", "Open photo mode"), [this]() { if (APTSubsystem* S = Sub()) S->RequestPhotoMode(); })
			]
		]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("ScreenshotsInfo", "Photo mode: the toolkit's bars, time bar, FPS, stopwatch and chat hide on their own and come back afterwards.\nHide HUD: the game's HUD and the toolkit's widgets disappear until you switch it off again (key, or this menu). Esc still opens the game menu.\nOpen photo mode: closes this menu and starts the game's photo mode, like its own key."))]);

	return MakeTwoColumns(
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Card)[Screen]
		+ SVerticalBox::Slot().AutoHeight()[Stopwatch],
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Card)[Map]
		+ SVerticalBox::Slot().AutoHeight()[Screenshots]);
}

TSharedRef<SWidget> SPTMenu::MakeChatPage()
{
	auto MakeSettingToggle = [this](const FText& Label, bool FPTSettings::* Member)
	{
		return MakeToggle(Label,
			[this, Member]() { APTSubsystem* S = Sub(); return S && S->GetSettings().*Member; },
			[this, Member](bool b) { if (APTSubsystem* S = Sub()) { S->GetSettings().*Member = b; S->SaveSettings(); } });
	};
	auto MakeFloatSlider = [this](const FText& Label, float Min, float Max, float FPTSettings::* Member, TFunction<FText(float)> Format, float Step)
	{
		return MakeSlider(Label, Min, Max,
			[this, Member]() { APTSubsystem* S = Sub(); return S ? S->GetSettings().*Member : 0.f; },
			[this, Member, Step](float V) { if (APTSubsystem* S = Sub()) { S->GetSettings().*Member = FMath::RoundToFloat(V / Step) * Step; S->SaveSettings(); } },
			Format);
	};

	// position presets, two rows of three
	struct FPos { FText Label; int32 Mode; };
	const FPos Positions[] = {
		{ LOCTEXT("ChatPosOriginal", "Original"), 5 }, { LOCTEXT("ChatPosBottomLeft", "Bottom left"), 0 }, { LOCTEXT("ChatPosMiddleLeft", "Middle left"), 1 },
		{ LOCTEXT("ChatPosFree", "Free"), 4 }, { LOCTEXT("ChatPosBottomRight", "Bottom right"), 2 }, { LOCTEXT("ChatPosMiddleRight", "Middle right"), 3 } };
	TSharedRef<SVerticalBox> PosGrid = SNew(SVerticalBox);
	TSharedPtr<SHorizontalBox> PosRow;
	for (int32 i = 0; i < UE_ARRAY_COUNT(Positions); ++i)
	{
		if (i % 3 == 0)
		{
			PosRow = SNew(SHorizontalBox);
			PosGrid->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)[PosRow.ToSharedRef()];
		}
		const int32 Mode = Positions[i].Mode;
		TSharedPtr<SBorder> PosBox;
		TSharedPtr<STextBlock> PosText;
		PosRow->AddSlot().FillWidth(1.f).Padding(2.f, 0.f)
		[
			SNew(SBox).HeightOverride(28.f)
			[
				SAssignNew(PosBox, SBorder)
				.BorderImage(White())
				.Padding(1.f)
				[
					SNew(SButton)
					.ButtonStyle(&DarkButton())
					.HAlign(HAlign_Center)
					.VAlign(VAlign_Center)
					.ContentPadding(FMargin(4.f, 0.f))
					.OnClicked_Lambda([this, Mode]()
					{
						if (APTSubsystem* S = Sub())
						{
							S->GetSettings().ChatPosMode = Mode;
							S->SaveSettings();
						}
						RefreshStateVisuals();
						return FReply::Handled();
					})
					[
						FitText(SAssignNew(PosText, STextBlock).Text(Positions[i].Label).Font(Font(FontSize::Body, true)))
					]
				]
			]
		];
		AddAccentOnOff(PosBox, PosText, [this, Mode]() { APTSubsystem* S = Sub(); return S && S->GetSettings().ChatPosMode == Mode; });
	}

	// live preview of the closed chat while the menu is open
	TSharedPtr<SBorder> PreviewBox;
	TSharedPtr<STextBlock> PreviewText;
	TSharedRef<SWidget> PreviewButton =
		SNew(SBox).HeightOverride(28.f)
		[
			SAssignNew(PreviewBox, SBorder)
			.BorderImage(White())
			.Padding(1.f)
			[
				SNew(SButton)
				.ButtonStyle(&DarkButton())
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				.ContentPadding(FMargin(4.f, 0.f))
				.IsEnabled_Lambda([this]() { APTSubsystem* S = Sub(); return S && S->GetOwnChat(); })
				.OnClicked_Lambda([this]()
				{
					if (APTSubsystem* S = Sub()) S->SetChatPreview(!S->IsChatPreview());
					RefreshStateVisuals();
					return FReply::Handled();
				})
				[
					SAssignNew(PreviewText, STextBlock).Font(Font(FontSize::Body, true))
				]
			]
		];
	{
		TWeakPtr<SBorder> WeakBox = PreviewBox;
		TWeakPtr<STextBlock> WeakText = PreviewText;
		AddStateVisual([this]() { APTSubsystem* S = Sub(); return S && S->IsChatPreview(); },
			[WeakBox, WeakText](bool bOn, const FLinearColor& Accent)
			{
				if (TSharedPtr<SBorder> B = WeakBox.Pin()) B->SetBorderBackgroundColor(FSlateColor(bOn ? Accent : ControlOutline));
				if (TSharedPtr<STextBlock> T = WeakText.Pin())
				{
					T->SetText(bOn ? LOCTEXT("ChatPreviewOff", "Hide chat preview") : LOCTEXT("ChatPreviewOn", "Show chat preview"));
					T->SetColorAndOpacity(FSlateColor(bOn ? Accent : TextNormal));
				}
			});
	}

	TSharedRef<SWidget> ChatWindowCard = MakeGroup(LOCTEXT("GrpChatWindow", "Chat window"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(17.f, 0.f, 2.f, 8.f)[PreviewButton]
		+ SVerticalBox::Slot().AutoHeight().Padding(21.f, 0.f, 0.f, 4.f)
		[
			SNew(STextBlock).Text(LOCTEXT("ChatPos", "Position")).Font(Font(FontSize::Body)).ColorAndOpacity(FSlateColor(TextNormal))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(15.f, 0.f, 0.f, 0.f)[PosGrid]
		+ SVerticalBox::Slot().AutoHeight()[MakeSettingToggle(LOCTEXT("ChatLock", "Lock position"), &FPTSettings::bChatLocked)]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("ChatFreeInfo", "Free: drag the chat preview, or the open chat by its title."))]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)
		[
			MakeFloatSlider(LOCTEXT("ChatWidth", "Width"), 300.f, 1200.f, &FPTSettings::ChatWidth,
				[](float V) { return FText::FromString(FString::Printf(TEXT("%d px"), FMath::RoundToInt(V / 10.f) * 10)); }, 10.f)
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeFloatSlider(LOCTEXT("ChatHeight", "Height"), 100.f, 700.f, &FPTSettings::ChatHeight,
				[](float V) { return FText::FromString(FString::Printf(TEXT("%d px"), FMath::RoundToInt(V / 10.f) * 10)); }, 10.f)
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeSlider(LOCTEXT("ChatFont", "Font size"), 8.f, 18.f,
				[this]() { APTSubsystem* S = Sub(); return S ? (float)S->GetSettings().ChatFontSize : 11.f; },
				[this](float V) { if (APTSubsystem* S = Sub()) { S->GetSettings().ChatFontSize = FMath::RoundToInt(V); S->SaveSettings(); } },
				[](float V) { return FText::AsNumber(FMath::RoundToInt(V)); })
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeFloatSlider(LOCTEXT("ChatBg", "Background (closed chat)"), 0.f, 0.95f, &FPTSettings::ChatBgOpacity,
				[](float V) { const int32 P = FMath::RoundToInt(V * 20.f) * 5; return P == 0 ? LOCTEXT("ChatBgNone", "Text only") : FText::FromString(FString::Printf(TEXT("%d %%"), P)); }, 0.05f)
		]);

	TSharedRef<SWidget> Behaviour = MakeGroup(LOCTEXT("GrpChat", "Chat"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[MakeToggle(LOCTEXT("OwnChat", "Toolkit chat window"), PT_SUB_CALL(S->GetOwnChat(), false), PT_SUB_SET(SetOwnChat), LOCTEXT("TipSetOwnChat", "Use the toolkit chat instead of the game chat"))]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeFloatSlider(LOCTEXT("ChatFade", "New messages visible for"), 3.f, 61.f, &FPTSettings::ChatFadeSeconds,
				[](float V) { const int32 Sec = FMath::RoundToInt(V); return Sec >= 61 ? LOCTEXT("ChatAlways", "Always") : FText::FromString(FString::Printf(TEXT("%d s"), Sec)); }, 1.f)
		]
		+ SVerticalBox::Slot().AutoHeight()[MakeSettingToggle(LOCTEXT("ChatTime", "Show time stamps"), &FPTSettings::bChatTimestamps)]
		+ SVerticalBox::Slot().AutoHeight()[MakeSettingToggle(LOCTEXT("ChatHideSys", "Hide system messages"), &FPTSettings::bChatHideSystem)]
		+ SVerticalBox::Slot().AutoHeight()[MakeSettingToggle(LOCTEXT("ChatSaveLog", "Keep chat after restart (last 100 lines)"), &FPTSettings::bChatSaveLog)]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("OwnChatInfo", "Chat key: opens the chat.\nEnter: sends.\nEsc: closes.\nPage Up / Down: scrolls.\nArrow Up / Down: brings back your last 10 inputs."))]);

	TSharedRef<SWidget> Commands = MakeGroup(LOCTEXT("GrpCommands", "Commands"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[MakeNote(LOCTEXT("CmdFly", "!fly  -  toggle fly,   !fly on / off"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeNote(LOCTEXT("CmdFlySpeed", "!fly s | m | f | vf  -  fly speed,   !flyspeeds  -  list"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeNote(LOCTEXT("CmdMenu", "!menu  -  opens this menu"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeNote(LOCTEXT("CmdTp", "!tp <name>  -  teleport,   !tp  -  list,   !tp back"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeNote(LOCTEXT("CmdSpeed", "!speed <1-10>  -  game speed,   !speed off"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeNote(LOCTEXT("CmdTime", "!day,  !night,  !time <hh> or <hh:mm>"))]
		+ SVerticalBox::Slot().AutoHeight()[MakeNote(LOCTEXT("CmdSml", "/help  -  commands of SML and other mods"))]);

	return MakeTwoColumns(
		SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight()[ChatWindowCard],
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Card)[Behaviour]
		+ SVerticalBox::Slot().AutoHeight()[Commands]);
}

#undef LOCTEXT_NAMESPACE
