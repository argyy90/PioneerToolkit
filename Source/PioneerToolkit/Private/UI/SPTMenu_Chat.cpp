// Chat page.
// Part of SPTMenu: the menu is split by page, the window itself and the shared building blocks are in SPTMenu.cpp.
#include "UI/SPTMenuInternal.h"

#define LOCTEXT_NAMESPACE "PioneerToolkit"

using namespace PTStyle;
using namespace PTMenuUtil;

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
