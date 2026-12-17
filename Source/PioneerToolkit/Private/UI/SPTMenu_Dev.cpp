// Developer / test tools in the menu: only for the mod author (PTDev::IsDeveloper, see Dev/PTDev.h).
// Put every test button here, not in the normal pages, so it is all gated in one place.
// This file can be deleted before a release: it registers itself (SPTMenu::DevTools), nothing else calls into it.
// The menu shows it in its own window, opened by a click on the player name (developer only).
#include "UI/SPTMenuInternal.h"
#include "UI/SPTIrisBuddy.h"
#include "Dev/PTDev.h"

#define LOCTEXT_NAMESPACE "PioneerToolkit"

using namespace PTStyle;
using namespace PTMenuUtil;

struct FPTMenuDev
{
	static TSharedRef<SWidget> Tools(SPTMenu& Menu);
	static TSharedRef<SWidget> IrisButtons(SPTMenu& Menu);
};

namespace
{
	struct FRegisterDevTools
	{
		FRegisterDevTools() { SPTMenu::DevTools = &FPTMenuDev::Tools; }
	} GRegisterDevTools;
}

TSharedRef<SWidget> FPTMenuDev::Tools(SPTMenu& Menu)
{
	// one section per topic, scrolls when it gets long
	return SNew(SScrollBox).ScrollBarThickness(FVector2D(4.f, 4.f))
		+ SScrollBox::Slot()
		[
			IrisButtons(Menu)
		];
}

TSharedRef<SWidget> FPTMenuDev::IrisButtons(SPTMenu& Menu)
{
	SPTMenu* M = &Menu;
	// plays Iris' animations right away (to try them out); in the game she picks her moments herself
	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	List->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Block)
	[
		SNew(STextBlock).Font(Font(FontSize::Body, true)).ColorAndOpacity(FSlateColor(TextMuted)).Text(LOCTEXT("IrisTestTitle", "Iris"))
	];
	auto Add = [M, &List](const FText& Label, TFunction<void(APTSubsystem*, SPTIrisBuddy*)> Play)
	{
		List->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Block)
		[
			SNew(SBox).HeightOverride(28.f)
			[
				M->MakeButton(Label, [M, Play]()
				{
					if (!PTDev::IsDeveloper()) return;
					APTSubsystem* S = M->Sub();
					SPTIrisBuddy* B = S ? S->GetIrisBuddy() : nullptr;
					if (S && B) Play(S, B);
				})
			]
		];
	};
	Add(LOCTEXT("IrisTestWave", "Wave"), [M](APTSubsystem*, SPTIrisBuddy* B)
	{
		// next to the window when she stands there, otherwise in the game
		if (M->Iris.IsValid() && M->Iris->IsShown()) M->Iris->Wave();
		else B->PlayWave(LOCTEXT("IrisHello", "Hello, pioneer!"));
	});
	Add(LOCTEXT("IrisTestTalk", "Talk (tip)"), [](APTSubsystem* S, SPTIrisBuddy* B) { B->PlayTalk(S->NextIrisTip()); });
	Add(LOCTEXT("IrisTestJoy", "Jump for joy"), [](APTSubsystem*, SPTIrisBuddy* B) { B->PlayJoy(APTSubsystem::IrisJoyText(FMath::RandRange(0, 4))); });
	Add(LOCTEXT("IrisTestWalk", "Walk"), [](APTSubsystem*, SPTIrisBuddy* B) { B->PlayStroll(false, false); });
	Add(LOCTEXT("IrisTestWalkHappy", "Walk happily"), [](APTSubsystem*, SPTIrisBuddy* B) { B->PlayStroll(true, false); });
	Add(LOCTEXT("IrisTestSit", "Sit down tired"), [](APTSubsystem*, SPTIrisBuddy* B) { B->PlaySit(APTSubsystem::IrisTiredText(FMath::RandRange(0, 1)), false); });
	Add(LOCTEXT("IrisTestTrip", "Trip and fall"), [](APTSubsystem*, SPTIrisBuddy* B) { B->PlayTrip(APTSubsystem::IrisFallText()); });
	Add(LOCTEXT("IrisTestWalkTrip", "Walk and trip"), [](APTSubsystem*, SPTIrisBuddy* B) { B->PlayStroll(FMath::FRand() < 0.5f, true); });
	Add(LOCTEXT("IrisTestDoor", "Door, then walk"), [](APTSubsystem*, SPTIrisBuddy* B) { B->PlayStroll(FMath::FRand() < 0.5f, false, true); });
	Add(LOCTEXT("IrisTestStartle", "Fright (power out)"), [](APTSubsystem*, SPTIrisBuddy* B) { B->PlayStartle(APTSubsystem::IrisPowerText()); });
	Add(LOCTEXT("IrisTestClap", "Celebrate (game completed)"), [](APTSubsystem*, SPTIrisBuddy* B) { B->PlayCelebrate(APTSubsystem::IrisDoneText()); });
	Add(LOCTEXT("IrisTestStop", "Stop"), [](APTSubsystem*, SPTIrisBuddy* B) { B->Stop(); });
	return List;
}

#undef LOCTEXT_NAMESPACE
