// Iris page (test 19.12.2026, before: side panel next to the window): Iris in the game, player model, equipment, wings.
// Part of SPTMenu: the menu is split by page, the window itself and the shared building blocks are in SPTMenu.cpp.
#include "UI/SPTMenuInternal.h"
#include "UI/SPTIrisBuddy.h"

#define LOCTEXT_NAMESPACE "PioneerToolkit"

using namespace PTStyle;
using namespace PTMenuUtil;

TSharedRef<SWidget> SPTMenu::MakeIrisChoiceButton(const FText& Label, const FText& Tip, TFunction<bool()> IsOn, TFunction<void()> OnClick)
{
	// one button of a choice row (player model, wings): readable text that wraps to a second line instead of shrinking
	TSharedPtr<SBorder> Box;
	TSharedPtr<STextBlock> Text;
	TSharedRef<SWidget> Result = SNew(SBox).HeightOverride(34.f)
	[
		SAssignNew(Box, SBorder)
		.BorderImage(White())
		.Padding(1.f)
		[
			SNew(SButton)
			.ButtonStyle(&DarkButton())
			.HAlign(HAlign_Fill)
			.VAlign(VAlign_Center)
			.ContentPadding(FMargin(3.f, 0.f))
			.ToolTipText(Tip)
			.OnClicked_Lambda([this, OnClick]() { OnClick(); RefreshStateVisuals(); return FReply::Handled(); })
			[
				SAssignNew(Text, STextBlock).Text(Label).Font(Font(FontSize::Body, true))
				.Justification(ETextJustify::Center).AutoWrapText(true)
			]
		]
	];
	AddAccentOnOff(Box, Text, IsOn);
	return Result;
}

TSharedRef<SWidget> SPTMenu::MakeIrisPlaceRow()
{
	// where Iris stands in the game: "Place" shows a frame to drag (lit while on), "Default" puts her back
	auto Buddy = [this]() -> SPTIrisBuddy* { APTSubsystem* S = Sub(); return S ? S->GetIrisBuddy() : nullptr; };
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 3.f, 0.f)
		[
			MakeIrisChoiceButton(LOCTEXT("IrisPlace", "Place on screen"),
				LOCTEXT("IrisPlaceTip", "Shows a frame for the room she needs: drag it where she should stand. Click again to finish."),
				[Buddy]() { const SPTIrisBuddy* B = Buddy(); return B && B->IsPlacing(); },
				[Buddy]() { if (SPTIrisBuddy* B = Buddy()) B->SetPlacing(!B->IsPlacing()); })
		]
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(3.f, 0.f, 0.f, 0.f)
		[
			MakeIrisChoiceButton(LOCTEXT("IrisPlaceReset", "Default place"),
				LOCTEXT("IrisPlaceResetTip", "Back to where she stands at first"),
				[]() { return false; },
				[this]() { if (APTSubsystem* S = Sub()) S->ResetIrisSpot(); })
		];
}

TSharedRef<SWidget> SPTMenu::MakeIrisPage()
{
	// Iris settings (for everyone) as cards. Left: Iris (in the game on / off and her moments), Rose (once found).
	// Right: where she stands, player model, wings, equipment. (Animation test buttons: dev tools, SPTMenu_Dev.cpp)
	// public text, short: the rose and its tricks are only explained in the rose part, once found
	const FText Info = LOCTEXT("IrisInfo", "While you play, Iris shows up now and then:\n• tips\n• cheers for milestones, research and the Space Elevator\n• walks, tired late at night, a trip on fall damage\nNot while a menu is open. Below you choose how often and what she reacts to.");
	// a nudge for those who have not found the easter egg yet (alex, 18.12.2026: Shift may be named here)
	const FText EggHint = LOCTEXT("IrisEggHint", "Surprise: hold Shift and click the logo (top left) 5 times quickly.");
	// where she stands in the game: its own card at the top right
	TSharedRef<SWidget> PlaceCard = MakeGroup(LOCTEXT("GrpIrisPlace", "Where she stands"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[MakeIrisPlaceRow()]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("IrisPlaceInfo", "Place on screen: a frame shows the room she needs, drag it where she should stand. Click again or leave this page to finish.\nDefault place: back to where she stood at first."))]);

	// Iris as the player model (PTPlayerModel.cpp): only the look on this PC, saved. -1 = the normal pioneer
	auto Model = [this](const FText& Label, const FText& Tip, int32 Value) -> TSharedRef<SWidget>
	{
		return MakeIrisChoiceButton(Label, Tip,
			[this, Value]() { const APTSubsystem* S = Sub(); return S && S->GetIrisPlayerModel() == Value; },
			[this, Value]() { if (APTSubsystem* S = Sub()) S->SetIrisPlayerModel(Value); });
	};
	TSharedRef<SWidget> ModelCard = MakeGroup(LOCTEXT("IrisModelTitle", "Player model"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 3.f, 0.f)
			[
				Model(LOCTEXT("IrisModelPioneer", "Pioneer"), LOCTEXT("IrisModelPioneerTip", "The normal pioneer of the game"), -1)
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(3.f, 0.f, 3.f, 0.f)
			[
				Model(LOCTEXT("IrisModelSmallBtn", "Small"), LOCTEXT("IrisModelSmallTip", "You play as little Iris (third person and your arms)."), 0)
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(3.f, 0.f, 0.f, 0.f)
			[
				Model(LOCTEXT("IrisModelAdultBtn", "Grown-up"), LOCTEXT("IrisModelAdultTip", "You play as grown-up Iris (third person and your arms)."), 1)
			]
		]
		// more outfits of grown-up Iris (Astra's skins), second row
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 3.f, 0.f)
			[
				Model(LOCTEXT("IrisModelExoBtn", "Exo"), LOCTEXT("IrisModelExoTip", "You play as Iris in her Exo suit (third person and your arms)."), 2)
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(3.f, 0.f, 0.f, 0.f)
			[
				Model(LOCTEXT("IrisModelScarletBtn", "Scarlet"), LOCTEXT("IrisModelScarletTip", "You play as Iris in her Scarlet outfit (third person and your arms)."), 3)
			]
		]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("IrisModelInfo", "Pioneer: the normal look of the game.\nSmall / Grown-up / Exo / Scarlet: you play as Iris, in third person and with her arms in first person.\nMultiplayer: the others see your look too, if the host allows it (Admin Panel)."))]);

	// equipment on the character (with or without Iris): off = not shown, it still works
	auto Equipment = [this](const FText& Label, const FText& Tip, int32 Slot) -> TSharedRef<SWidget>
	{
		return MakeToggle(Label, [this, Slot]() { const APTSubsystem* S = Sub(); return !S || !S->GetHideEquipment(Slot); },
			[this, Slot](bool b) { if (APTSubsystem* S = Sub()) S->SetHideEquipment(Slot, !b); }, Tip);
	};
	TSharedRef<SWidget> EquipCard = MakeGroup(LOCTEXT("IrisEquipTitle", "Show equipment"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeToggle(LOCTEXT("IrisPioneerMask", "Pioneer mask"), [this]() { const APTSubsystem* S = Sub(); return S && S->GetIrisPioneerMask(); },
				[this](bool b) { if (APTSubsystem* S = Sub()) S->SetIrisPioneerMask(b); },
				LOCTEXT("IrisPioneerMaskTip", "Only with Iris: the pioneer's helmet over her head. Off: you see her face."))
		]
		+ SVerticalBox::Slot().AutoHeight()[Equipment(LOCTEXT("IrisGasMask", "Gas mask"),
			LOCTEXT("IrisGasMaskTip", "Off: the gas mask (or other head equipment) is not shown on your character. Only the look, it still protects you."), 0)]
		+ SVerticalBox::Slot().AutoHeight()[Equipment(LOCTEXT("IrisBackEquip", "Jetpack / hoverpack"),
			LOCTEXT("IrisBackEquipTip", "Off: the jetpack, hoverpack (or other back equipment) is not shown on your character. Only the look, it still works."), 1)]
		+ SVerticalBox::Slot().AutoHeight()[Equipment(LOCTEXT("IrisLegEquip", "Blade Runners"),
			LOCTEXT("IrisLegEquipTip", "Off: the Blade Runners (or other leg equipment) are not shown on your character. Only the look, they still work."), 2)]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("IrisEquipInfo", "Off: the piece is not shown on your character. Only the look, it still works.\nPioneer mask: only with Iris, the pioneer's helmet over her head.\nJetpack / hoverpack off also hides the wings.\nMultiplayer: the others see it like you."))]);

	// wings instead of the jetpack / hoverpack on the back (PTIrisWings.h), with or without Iris, seen by the others.
	// Two rows of three so the names stay readable.
	const FText WingsTip = LOCTEXT("IrisWingsTip", "Wings on your back while a jetpack or hoverpack is equipped, instead of its look. Flying works as before. The other players see them too. \"Jetpack / hoverpack\" off hides them as well.");
	auto Wing = [this, WingsTip](const FText& Label, int32 Style) -> TSharedRef<SWidget>
	{
		return MakeIrisChoiceButton(Label, WingsTip,
			[this, Style]() { const APTSubsystem* S = Sub(); return S && S->GetIrisWings() == Style; },
			[this, Style]() { if (APTSubsystem* S = Sub()) S->SetIrisWings(Style); });
	};
	TSharedRef<SWidget> WingsCard = MakeGroup(LOCTEXT("IrisWingsTitle", "Wings"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 3.f, 0.f)[Wing(LOCTEXT("IrisWingsOff", "Off"), 0)]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(3.f, 0.f, 3.f, 0.f)[Wing(LOCTEXT("IrisWingsAngel", "Angel"), 1)]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(3.f, 0.f, 0.f, 0.f)[Wing(LOCTEXT("IrisWingsDevil", "Devil"), 2)]
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			// names of Astra's designs, the same in every language
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 3.f, 0.f)[Wing(LOCTEXT("IrisWingsVector", "Vector"), 3)]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(3.f, 0.f, 3.f, 0.f)[Wing(LOCTEXT("IrisWingsPrism", "Prism"), 4)]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(3.f, 0.f, 0.f, 0.f)[SNew(SSpacer)]
		]
		+ SVerticalBox::Slot().AutoHeight()[MakeInfo(LOCTEXT("IrisWingsInfo", "Wings on your back instead of the jetpack or hoverpack, only while one is equipped. Flying works as before.\nWith or without Iris as the player model.\nMultiplayer: the others see them too."))]);

	// her moments in the game (PTIris.cpp): how often, how long she waits, what she reacts to. Saved, defaults = her old values
	enum class EUnit { Minutes, Hours, Percent };
	auto Moment = [this](const FText& Label, const FText& Tip, float FPTSettings::* Member, float Max, float Step, EUnit Unit, bool bOffAtZero, int32 Timer) -> TSharedRef<SWidget>
	{
		return SNew(SBox).ToolTipText(Tip)
		[
			MakeSlider(Label, 0.f, Max,
				[this, Member]() { APTSubsystem* S = Sub(); return S ? S->GetSettings().*Member : 0.f; },
				[this, Member, Step, Timer](float V)
				{
					APTSubsystem* S = Sub();
					if (!S) return;
					V = FMath::RoundToFloat(V / Step) * Step;
					if (FMath::IsNearlyEqual(S->GetSettings().*Member, V)) return;
					S->GetSettings().*Member = V;
					S->OnIrisMomentsChanged(Timer == 1, Timer == 2); // saves
				},
				[Unit, bOffAtZero](float V)
				{
					if (bOffAtZero && V <= 0.f) return LOCTEXT("IrisMomentOff", "Never");
					FNumberFormattingOptions Opt;
					Opt.SetMaximumFractionalDigits(Unit == EUnit::Hours ? 1 : 0);
					const FText Num = FText::AsNumber(V, &Opt);
					switch (Unit)
					{
					case EUnit::Hours: return FText::Format(LOCTEXT("IrisMomentHours", "{0} h"), Num);
					case EUnit::Percent: return FText::Format(LOCTEXT("IrisMomentPercent", "{0} %"), Num);
					default: return FText::Format(LOCTEXT("IrisMomentMinutes", "{0} min"), Num);
					}
				})
		];
	};
	auto MomentToggle = [this](const FText& Label, const FText& Tip, bool FPTSettings::* Member) -> TSharedRef<SWidget>
	{
		return MakeToggle(Label, [this, Member]() { APTSubsystem* S = Sub(); return S && S->GetSettings().*Member; },
			[this, Member](bool b) { if (APTSubsystem* S = Sub()) { S->GetSettings().*Member = b; S->SaveSettings(); } }, Tip);
	};
	// everything below the switch only matters while she shows up in the game: dimmed while it is off
	auto InGameOn = [this]() { const APTSubsystem* S = Sub(); return S && S->GetIrisInGame(); };
	TSharedRef<SVerticalBox> MomentsBox = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Block)
		[
			MakeToggle(LOCTEXT("IrisInGameToggle", "Iris shows up while you play"), InGameOn,
				[this](bool b) { if (APTSubsystem* S = Sub()) S->SetIrisInGame(b); },
				LOCTEXT("IrisInGameToggleTip", "On: now and then Iris appears on your screen while you play (tips, walks, joy, tired). Off: none of the moments below."))
		];
	// how she talks (PTIris.cpp): four buttons like the wings, below them a sample line that changes on click
	auto Personality = [this](const FText& Label, const FText& Tip, int32 Value) -> TSharedRef<SWidget>
	{
		return MakeIrisChoiceButton(Label, Tip,
			[this, Value]() { const APTSubsystem* S = Sub(); return S && S->GetIrisPersonality() == Value; },
			[this, Value]() { if (APTSubsystem* S = Sub()) S->SetIrisPersonality(Value); });
	};
	MomentsBox->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Block)
	[
		SNew(SVerticalBox).IsEnabled_Lambda(InGameOn)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)
		[
			SNew(STextBlock).Font(Font(FontSize::Body, true)).ColorAndOpacity(FSlateColor(TextMuted)).Text(LOCTEXT("IrisPersonalityTitle", "Personality"))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 3.f, 0.f)[Personality(LOCTEXT("IrisPersFriendly", "Friendly"),
				LOCTEXT("IrisPersFriendlyTip", "Warm and cheerful, the way she always was"), 0)]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(3.f, 0.f, 0.f, 0.f)[Personality(LOCTEXT("IrisPersSarcastic", "Sarcastic"),
				LOCTEXT("IrisPersSarcasticTip", "Dry jokes and a raised eyebrow, but she still likes you"), 1)]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 3.f, 0.f)[Personality(LOCTEXT("IrisPersCalm", "Calm"),
				LOCTEXT("IrisPersCalmTip", "Quiet and relaxed, nothing gets her worked up"), 2)]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(3.f, 0.f, 0.f, 0.f)[Personality(LOCTEXT("IrisPersChaotic", "Chaotic"),
				LOCTEXT("IrisPersChaoticTip", "Loud, excited and a little bit sassy"), 3)]
		]
		// sample: the same moment in every personality (a milestone)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(STextBlock).Font(Font(FontSize::Body, false)).ColorAndOpacity(FSlateColor(TextNormal)).AutoWrapText(true)
			.Text_Lambda([this]()
			{
				const APTSubsystem* S = Sub();
				return FText::Format(LOCTEXT("IrisPersSample", "Example: \"{0}\""), APTSubsystem::IrisPersonalitySample(S ? S->GetIrisPersonality() : 0));
			})
		]
	];
	TSharedRef<SVerticalBox> MomentsList = SNew(SVerticalBox).IsEnabled_Lambda(InGameOn)
		+ SVerticalBox::Slot().AutoHeight()[Moment(LOCTEXT("IrisTipEvery", "Tip about every"),
			LOCTEXT("IrisTipEveryTip", "How often she gives a tip (a bit random around this). Far left: never."), &FPTSettings::IrisTipMinutes, 120.f, 5.f, EUnit::Minutes, true, 1)]
		+ SVerticalBox::Slot().AutoHeight()[Moment(LOCTEXT("IrisWalkEvery", "Walk about every"),
			LOCTEXT("IrisWalkEveryTip", "How often she takes a walk along the bottom of the screen (a bit random around this). Far left: never."), &FPTSettings::IrisWalkMinutes, 120.f, 5.f, EUnit::Minutes, true, 2)]
		+ SVerticalBox::Slot().AutoHeight()[Moment(LOCTEXT("IrisWalkTrip", "A walk ends with a trip"),
			LOCTEXT("IrisWalkTripTip", "Chance that she trips at the end of a walk"), &FPTSettings::IrisTripChance, 100.f, 1.f, EUnit::Percent, false, 0)]
		+ SVerticalBox::Slot().AutoHeight()[Moment(LOCTEXT("IrisWalkDoor", "A walk starts at a door"),
			LOCTEXT("IrisWalkDoorTip", "Chance that she comes out of a door for a walk"), &FPTSettings::IrisDoorChance, 100.f, 1.f, EUnit::Percent, false, 0)]
		+ SVerticalBox::Slot().AutoHeight()[Moment(LOCTEXT("IrisSceneGap", "Pause between her scenes"),
			LOCTEXT("IrisSceneGapTip", "At least this long between two tips, walks or tired scenes"), &FPTSettings::IrisSceneGapMinutes, 15.f, 1.f, EUnit::Minutes, false, 0)]
		+ SVerticalBox::Slot().AutoHeight()[Moment(LOCTEXT("IrisAway", "Sits down when you are away"),
			LOCTEXT("IrisAwayTip", "No mouse or keyboard for this long: she sits down and waits for you. Far left: never."), &FPTSettings::IrisAwayMinutes, 30.f, 1.f, EUnit::Minutes, true, 0)]
		+ SVerticalBox::Slot().AutoHeight()[Moment(LOCTEXT("IrisLongSession", "Tired after playing"),
			LOCTEXT("IrisLongSessionTip", "After this much play since loading she gets tired (again every time it passes). Far left: never."), &FPTSettings::IrisLongSessionHours, 6.f, 0.5f, EUnit::Hours, true, 0)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, Spacing::Block, 0.f, 0.f)[MomentToggle(LOCTEXT("IrisJoy", "Joy over milestones and research"),
			LOCTEXT("IrisJoyTip", "Milestones, MAM research, alternate recipes and Space Elevator phases"), &FPTSettings::bIrisJoy)]
		+ SVerticalBox::Slot().AutoHeight()[MomentToggle(LOCTEXT("IrisLateNight", "Tired after midnight"),
			LOCTEXT("IrisLateNightTip", "Once per session between midnight and 4 am (your clock)"), &FPTSettings::bIrisLateNight)]
		+ SVerticalBox::Slot().AutoHeight()[MomentToggle(LOCTEXT("IrisFallTrip", "Trips on fall damage"),
			LOCTEXT("IrisFallTripTip", "When you take fall damage (at most every 5 minutes)"), &FPTSettings::bIrisFallTrip)]
		+ SVerticalBox::Slot().AutoHeight()[MomentToggle(LOCTEXT("IrisDeaths", "Comments on deaths"),
			LOCTEXT("IrisDeathsTip", "After you respawn she says something and counts your deaths in this save (the same number as in the session statistics)"), &FPTSettings::bIrisDeaths)]
		+ SVerticalBox::Slot().AutoHeight()[MomentToggle(LOCTEXT("IrisBigMoments", "Power outage and game completed"),
			LOCTEXT("IrisBigMomentsTip", "Fright when a fuse blows, celebration when the game is completed. These two come even while a menu is open."), &FPTSettings::bIrisBigMoments)];
	// "Default values": small, in the card's title line left of the i button
	// same size and look as the other small buttons of the menu (side panel buttons: 28 high, outline, bold text)
	TSharedRef<SWidget> ResetButton = SNew(SBox).WidthOverride(110.f).HeightOverride(28.f)
		[
			SNew(SBorder)
			.BorderImage(White())
			.BorderBackgroundColor(FSlateColor(ControlOutline))
			.Padding(1.f)
			[
				SNew(SButton)
				.ButtonStyle(&DarkButton())
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				.ContentPadding(FMargin(4.f, 0.f))
				.ToolTipText(LOCTEXT("IrisMomentsResetTip", "All of Iris' moments back to their default values"))
				.OnClicked_Lambda([this]()
				{
					if (APTSubsystem* S = Sub()) { S->GetSettings().ResetIrisMoments(); S->OnIrisMomentsChanged(true, true); }
					return FReply::Handled();
				})
				[
					FitText(SNew(STextBlock).Text(LOCTEXT("IrisMomentsReset", "Default values")).Font(Font(FontSize::Body, true)).ColorAndOpacity(FSlateColor(TextNormal)))
				]
			]
		];
	MomentsBox->AddSlot().AutoHeight()[MomentsList];
	MomentsBox->AddSlot().AutoHeight()[MakeInfo(FText::Join(FText::FromString(TEXT("\n\n")), Info, EggHint))];
	TSharedRef<SWidget> MomentsCard = MakeGroup(LOCTEXT("GrpIris", "Iris"), MomentsBox, ResetButton);
	// easter egg reward (transparency, Iris next to the window, rose look ...): only once the rose was found
	TSharedRef<SWidget> RoseCard = MakeRoseSettings();


	// more than fits the window: the page scrolls
	return SNew(SScrollBox).ScrollBarThickness(FVector2D(4.f, 4.f))
		+ SScrollBox::Slot()
		[
			MakeTwoColumns(
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[MomentsCard]
				// collapsed (with its gap) until the rose was found
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, Spacing::Card, 0.f, 0.f)[RoseCard],
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Card)[PlaceCard]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Card)[ModelCard]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Card)[WingsCard]
				+ SVerticalBox::Slot().AutoHeight()[EquipCard])
		];
}

#undef LOCTEXT_NAMESPACE
