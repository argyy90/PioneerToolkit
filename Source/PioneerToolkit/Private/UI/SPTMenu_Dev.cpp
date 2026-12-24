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
#include "Widgets/Layout/SUniformGridPanel.h"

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

	/** card of one topic: title and content (no MakeGroup: that one also collects switches and help texts of the pages) */
	static TSharedRef<SWidget> Card(SPTMenu& Menu, const FText& Title, TSharedRef<SWidget> Body);
	/** test button, does nothing for anybody but the developer */
	static TSharedRef<SWidget> Button(SPTMenu& Menu, const FText& Label, const FText& Tooltip, TFunction<void()> Run);
};

namespace
{
	struct FRegisterDevTools
	{
		FRegisterDevTools() { SPTMenu::DevTools = &FPTMenuDev::Tools; }
	} GRegisterDevTools;
}

TSharedRef<SWidget> FPTMenuDev::Card(SPTMenu& Menu, const FText& Title, TSharedRef<SWidget> Body)
{
	return Menu.MakeCardFrame(
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Block)
		[
			SNew(STextBlock).Font(Font(FontSize::Body, true)).ColorAndOpacity(FSlateColor(TextTitle)).Text(Title)
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			Body
		]);
}

TSharedRef<SWidget> FPTMenuDev::Button(SPTMenu& Menu, const FText& Label, const FText& Tooltip, TFunction<void()> Run)
{
	return SNew(SBox).HeightOverride(28.f).ToolTipText(Tooltip)
		[
			Menu.MakeButton(Label, [Run]() { if (PTDev::IsDeveloper()) Run(); })
		];
}

TSharedRef<SWidget> FPTMenuDev::Tools(SPTMenu& Menu)
{
	// one card per topic: the short ones in two columns, Iris with her many buttons below. Scrolls when it gets long
	auto Column = [](std::initializer_list<TSharedRef<SWidget>> Cards)
	{
		TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
		for (const TSharedRef<SWidget>& C : Cards) Box->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)[C];
		return Box;
	};
	return SNew(SScrollBox).ScrollBarThickness(FVector2D(4.f, 4.f))
		+ SScrollBox::Slot()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 6.f, 0.f)
			[
				Column({ SkinsPreview(Menu), ActivityButtons(Menu), GreetingButtons(Menu) })
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(6.f, 0.f, 0.f, 0.f)
			[
				Column({ CompatButtons(Menu), ErrorReportButtons(Menu) }) // the crash button last: in the ring the window opens right under the mouse
			]
		]
		+ SScrollBox::Slot()
		[
			IrisButtons(Menu)
		];
}

TSharedRef<SWidget> FPTMenuDev::SkinsPreview(SPTMenu& Menu)
{
	SPTMenu* M = &Menu;
	// Skins page without a skin mod: shows its sidebar button and a few example tiles until the game is closed. The
	// examples change nothing on the character; with a real skin installed the page shows that one instead.
	return Card(Menu, INVTEXT("Skins page"),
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
		}, INVTEXT("Shows the Skins button in the menu with example skins, until the game is closed"), nullptr));
}

TSharedRef<SWidget> FPTMenuDev::GreetingButtons(SPTMenu& Menu)
{
	SPTMenu* M = &Menu;
	// Lunar New Year greeting (PTGreetings.cpp): shows it now, the real one still comes on its days
	return Card(Menu, LOCTEXT("DevGreetTitle", "Greetings"),
		Button(Menu, INVTEXT("Lunar New Year"), INVTEXT("Shows the Lunar New Year message now"), [M]()
		{
			if (APTSubsystem* S = M->Sub()) S->ShowGreetingNow();
		}));
}

TSharedRef<SWidget> FPTMenuDev::CompatButtons(SPTMenu& Menu)
{
	// game update protection (PTCompat.*): acts as if the game had been updated and two features had changed
	// (Depot upload and Sink everything turn red and locked, the red line shows at the bottom of the menu).
	// Only for this game session: after a restart everything is back.
	return Card(Menu, LOCTEXT("DevCompatTitle", "Game update protection"),
		Button(Menu, INVTEXT("Simulate game update"), INVTEXT("Locks Depot upload and Sink everything until the game is restarted"), []() { PTCompat::DevSimulateUpdate(); }));
}

TSharedRef<SWidget> FPTMenuDev::ActivityButtons(SPTMenu& Menu)
{
	// activity log (PTActivity.*): made-up lines to look at the window (host only, not written to the file)
	return Card(Menu, LOCTEXT("DevActTitle", "Activity log"),
		Button(Menu, LOCTEXT("DevActFill", "Add 500 test lines"), INVTEXT("Host only, not written to the file"), []() { PTActivity::AddTestEntries(500); }));
}

TSharedRef<SWidget> FPTMenuDev::ErrorReportButtons(SPTMenu& Menu)
{
	// error report popup (PTErrorReport.*): a fake error, the crash popup with a fake crash, and a real crash
	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	auto Add = [&Menu, &List](const FText& Label, const FText& Tooltip, TFunction<void()> Run)
	{
		List->AddSlot().AutoHeight().Padding(0.f, List->NumSlots() > 0 ? 6.f : 0.f, 0.f, 0.f)[Button(Menu, Label, Tooltip, Run)];
	};
	Add(LOCTEXT("DevErrTest", "Test error popup"), INVTEXT("Shows the error report popup with a made-up error"), []() { PTDev::RaiseTestError(); });
	Add(INVTEXT("Test crash popup"), INVTEXT("Shows the crash popup with a made-up crash, the game keeps running"), []() { PTDev::RaiseTestCrash(); });
	// a real crash inside the toolkit DLL: the popup should come at the next start (reads the crash from the old log)
	Add(INVTEXT("Crash the game"), INVTEXT("A real crash: click twice within 3 seconds. The popup should come at the next start"), []()
	{
		static double ArmedAt = -100.0;
		const double Now = FPlatformTime::Seconds();
		if (Now - ArmedAt > 3.0) { ArmedAt = Now; UE_LOG(LogPioneerToolkit, Display, TEXT("Developer: crash armed, click again within 3 s")); return; }
		// Fatal log = the engine's crash path (critical error block with the toolkit DLL in the callstack)
		UE_LOG(LogPioneerToolkit, Fatal, TEXT("Developer: crashing the game on purpose (error report test)"));
	});
	return Card(Menu, LOCTEXT("DevErrTitle", "Error report"), List);
}

TSharedRef<SWidget> FPTMenuDev::IrisButtons(SPTMenu& Menu)
{
	SPTMenu* M = &Menu;
	// plays Iris' animations right away (to try them out); in the game she picks her moments herself
	// three per row
	TSharedRef<SUniformGridPanel> Grid = SNew(SUniformGridPanel).SlotPadding(FMargin(3.f));
	int32 NumButtons = 0;
	auto Add = [M, &Menu, &Grid, &NumButtons](const FText& Label, TFunction<void(APTSubsystem*, SPTIrisBuddy*)> Play)
	{
		Grid->AddSlot(NumButtons % 3, NumButtons / 3)
		[
			Button(Menu, Label, FText::GetEmpty(), [M, Play]()
			{
				APTSubsystem* S = M->Sub();
				SPTIrisBuddy* B = S ? S->GetIrisBuddy() : nullptr;
				if (S && B) Play(S, B);
			})
		];
		++NumButtons;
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
	Add(INVTEXT("Fright"), [](APTSubsystem*, SPTIrisBuddy* B) { B->PlayStartle(APTSubsystem::IrisPowerText()); });
	Add(INVTEXT("Celebrate"), [](APTSubsystem*, SPTIrisBuddy* B) { B->PlayCelebrate(APTSubsystem::IrisDoneText()); });
	Add(LOCTEXT("IrisTestStop", "Stop"), [](APTSubsystem*, SPTIrisBuddy* B) { B->Stop(); });
	return Card(Menu, LOCTEXT("IrisTestTitle", "Iris"), Grid);
}

#undef LOCTEXT_NAMESPACE
