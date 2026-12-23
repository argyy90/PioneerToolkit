// Developer / test tools in the menu: only for the mod author (PTDev::IsDeveloper, see Dev/PTDev.h).
// Put every test button here, not in the normal pages, so it is all gated in one place.
// This file can be deleted before a release: it registers itself (SPTMenu::DevTools), nothing else calls into it.
// The menu shows it in its own window, opened by a double click on the player name (developer only).
#include "UI/SPTMenuInternal.h"
#include "UI/SPTIrisBuddy.h"
#include "Dev/PTDev.h"
#include "PTActivity.h"
#include "PTCompat.h"
#include "PTSkins.h"

#define LOCTEXT_NAMESPACE "PioneerToolkit"

using namespace PTStyle;
using namespace PTMenuUtil;

struct FPTMenuDev
{
	static TSharedRef<SWidget> Tools(SPTMenu& Menu);
	static TSharedRef<SWidget> IrisButtons(SPTMenu& Menu);
	static TSharedRef<SWidget> ErrorReportButtons(SPTMenu& Menu);
	static TSharedRef<SWidget> ActivityButtons(SPTMenu& Menu);
	static TSharedRef<SWidget> CompatButtons(SPTMenu& Menu);
	static TSharedRef<SWidget> GreetingButtons(SPTMenu& Menu);
	static TSharedRef<SWidget> SkinsPreview(SPTMenu& Menu);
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
			SkinsPreview(Menu)
		]
		+ SScrollBox::Slot()
		[
			IrisButtons(Menu)
		]
		+ SScrollBox::Slot()
		[
			ErrorReportButtons(Menu)
		]
		+ SScrollBox::Slot()
		[
			ActivityButtons(Menu)
		]
		+ SScrollBox::Slot()
		[
			CompatButtons(Menu)
		]
		+ SScrollBox::Slot()
		[
			GreetingButtons(Menu)
		];
}

TSharedRef<SWidget> FPTMenuDev::SkinsPreview(SPTMenu& Menu)
{
	SPTMenu* M = &Menu;
	// Skins page without a skin mod: shows its sidebar button and a few example tiles until the game is closed. The
	// examples change nothing on the character; with a real skin installed the page shows that one instead.
	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	List->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Block)
	[
		SNew(STextBlock).Font(Font(FontSize::Body, true)).ColorAndOpacity(FSlateColor(TextMuted)).Text(INVTEXT("Skins page"))
	];
	List->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Section)
	[
		M->MakeToggleButton(INVTEXT("Preview Skins page"), []() { return !SPTMenu::PreviewSkins.IsEmpty(); }, [M](bool bOn)
		{
			if (!PTDev::IsDeveloper()) return;
			SPTMenu::PreviewSkins.Reset();
			SPTMenu::PreviewSkinChosen.Reset();
			for (int32 i = 1; bOn && i <= 5; ++i)
			{
				FPTSkin& Skin = SPTMenu::PreviewSkins.AddDefaulted_GetRef();
				Skin.Id = FString::Printf(TEXT("preview.%d"), i);
				Skin.Name = FText::FromString(i == 3 ? FString(TEXT("Example with a long name")) : FString::Printf(TEXT("Example %d"), i));
				Skin.Description = INVTEXT("Only an example, changes nothing on your character");
				if (i <= 2) Skin.Picture = [i]() { return IconTexture(i == 1 ? TEXT("logo") : TEXT("rose_logo")); }; // two with a picture, the others without
			}
			M->RefreshSkinsPage();
		}, INVTEXT("Shows the Skins button in the sidebar with example skins, until the game is closed"), nullptr)
	];
	return List;
}

TSharedRef<SWidget> FPTMenuDev::GreetingButtons(SPTMenu& Menu)
{
	SPTMenu* M = &Menu;
	// Lunar New Year greeting (PTGreetings.cpp): shows it now, the real one still comes on its days
	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	List->AddSlot().AutoHeight().Padding(0.f, Spacing::Block, 0.f, Spacing::Block)
	[
		SNew(STextBlock).Font(Font(FontSize::Body, true)).ColorAndOpacity(FSlateColor(TextMuted)).Text(LOCTEXT("DevGreetTitle", "Greetings"))
	];
	List->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Block)
	[
		SNew(SBox).HeightOverride(28.f)
		[
			M->MakeButton(LOCTEXT("DevGreetLunar", "Test Lunar New Year message"), [M]()
			{
				if (!PTDev::IsDeveloper()) return;
				if (APTSubsystem* S = M->Sub()) S->ShowGreetingNow();
			})
		]
	];
	return List;
}

TSharedRef<SWidget> FPTMenuDev::CompatButtons(SPTMenu& Menu)
{
	SPTMenu* M = &Menu;
	// game update protection (PTCompat.*): acts as if the game had been updated and two features had changed
	// (Depot upload and Sink everything turn red and locked, the red line shows at the bottom of the menu).
	// Only for this game session: after a restart everything is back.
	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	List->AddSlot().AutoHeight().Padding(0.f, Spacing::Block, 0.f, Spacing::Block)
	[
		SNew(STextBlock).Font(Font(FontSize::Body, true)).ColorAndOpacity(FSlateColor(TextMuted)).Text(LOCTEXT("DevCompatTitle", "Game update protection"))
	];
	List->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Block)
	[
		SNew(SBox).HeightOverride(28.f)
		[
			M->MakeButton(LOCTEXT("DevCompatSimulate", "Simulate game update (until restart)"), []() { if (PTDev::IsDeveloper()) PTCompat::DevSimulateUpdate(); })
		]
	];
	return List;
}

TSharedRef<SWidget> FPTMenuDev::ActivityButtons(SPTMenu& Menu)
{
	SPTMenu* M = &Menu;
	// activity log (PTActivity.*): made-up lines to look at the window (host only, not written to the file)
	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	List->AddSlot().AutoHeight().Padding(0.f, Spacing::Block, 0.f, Spacing::Block)
	[
		SNew(STextBlock).Font(Font(FontSize::Body, true)).ColorAndOpacity(FSlateColor(TextMuted)).Text(LOCTEXT("DevActTitle", "Activity log"))
	];
	List->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Block)
	[
		SNew(SBox).HeightOverride(28.f)
		[
			M->MakeButton(LOCTEXT("DevActFill", "Add 500 test lines"), []() { if (PTDev::IsDeveloper()) PTActivity::AddTestEntries(500); })
		]
	];
	return List;
}

TSharedRef<SWidget> FPTMenuDev::ErrorReportButtons(SPTMenu& Menu)
{
	SPTMenu* M = &Menu;
	// error report popup (PTErrorReport.*): a fake error, the crash popup with a fake crash, and a real crash
	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	List->AddSlot().AutoHeight().Padding(0.f, Spacing::Block, 0.f, Spacing::Block)
	[
		SNew(STextBlock).Font(Font(FontSize::Body, true)).ColorAndOpacity(FSlateColor(TextMuted)).Text(LOCTEXT("DevErrTitle", "Error report"))
	];
	auto Add = [M, &List](const FText& Label, TFunction<void()> Run)
	{
		List->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Block)
		[
			SNew(SBox).HeightOverride(28.f)
			[
				M->MakeButton(Label, [Run]() { if (PTDev::IsDeveloper()) Run(); })
			]
		];
	};
	Add(LOCTEXT("DevErrTest", "Test error popup"), []() { PTDev::RaiseTestError(); });
	Add(LOCTEXT("DevErrCrashPopup", "Test crash popup (fake crash)"), []() { PTDev::RaiseTestCrash(); });
	// a real crash inside the toolkit DLL: the popup should come at the next start (reads the crash from the old log)
	Add(LOCTEXT("DevErrCrashReal", "Crash the game now (click twice)"), []()
	{
		static double ArmedAt = -100.0;
		const double Now = FPlatformTime::Seconds();
		if (Now - ArmedAt > 3.0) { ArmedAt = Now; UE_LOG(LogPioneerToolkit, Display, TEXT("Developer: crash armed, click again within 3 s")); return; }
		// Fatal log = the engine's crash path (critical error block with the toolkit DLL in the callstack)
		UE_LOG(LogPioneerToolkit, Fatal, TEXT("Developer: crashing the game on purpose (error report test)"));
	});
	return List;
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
	Add(LOCTEXT("IrisTestDeath", "Death comment"), [](APTSubsystem*, SPTIrisBuddy* B)
	{
		// a random case of the death comment (first, again, round number, fall, normal)
		static const int32 Counts[] = { 1, 7, 10, 25, 50, 100, 13, 42 };
		const int32 Count = Counts[FMath::RandRange(0, (int32)UE_ARRAY_COUNT(Counts) - 1)];
		const bool bAgain = FMath::FRand() < 0.2f;
		const bool bFall = FMath::FRand() < 0.3f;
		const FText Text = APTSubsystem::IrisDeathText(Count, bAgain, bFall);
		if (bFall) B->PlayTrip(Text); else B->PlayTalk(Text);
	});
	Add(LOCTEXT("IrisTestStartle", "Fright (power out)"), [](APTSubsystem*, SPTIrisBuddy* B) { B->PlayStartle(APTSubsystem::IrisPowerText()); });
	Add(LOCTEXT("IrisTestClap", "Celebrate (game completed)"), [](APTSubsystem*, SPTIrisBuddy* B) { B->PlayCelebrate(APTSubsystem::IrisDoneText()); });
	Add(LOCTEXT("IrisTestStop", "Stop"), [](APTSubsystem*, SPTIrisBuddy* B) { B->Stop(); });
	return List;
}

#undef LOCTEXT_NAMESPACE
