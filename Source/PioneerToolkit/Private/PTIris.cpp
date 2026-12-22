// Easter egg: Iris in the game, after the rose was found once (saved). She shows up now and then at the bottom left of
// the screen: a tip with a speech bubble, joy over a milestone / research / Space Elevator phase, a walk along the bottom
// of the screen (sometimes out of a door), tired after a long session / after midnight / while the player is away,
// a trip on fall damage, a fright when the power goes out, a comment with the death count after a respawn.
// Events (milestone, phase, fall damage) call her directly; one light check every 5 s handles the rest (tips, walks, tired).
#include "PTSubsystem.h"
#include "PTCompat.h"
#include "PTLog.h"
#include "UI/SPTIrisBuddy.h"
#include "PTPlayerModel.h"
#include "PTLocker.h"
#include "PTIrisWings.h"
#include "PTRemoteCallObject.h"
#include "PTServerState.h"
#include "PTSessionStats.h"
#include "FGCharacterPlayer.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "FGGamePhaseManager.h"
#include "FGSchematic.h"
#include "FGSchematicManager.h"
#include "Framework/Application/SlateApplication.h"
#include "Engine/World.h"
#include "TimerManager.h"

#define LOCTEXT_NAMESPACE "PioneerToolkit"

namespace
{
	// how often she shows up, how long she waits etc. are settings (FPTSettings::IrisTipMinutes ..., Iris page "Her moments").
	// Tips and walks: "about every N minutes", random around N; the first one of a session comes earlier.
	// With the defaults (30 / 40 min) these are her old fixed values: tips 25-40 min (first 10-15), walks 30-50 (first 20-30)
	constexpr double IrisJoyGap = 45.0;           // s between two joy scenes (unlocking many things at once)
	constexpr double IrisFallGap = 5.0 * 60.0;    // s between two trips on fall damage
	constexpr double IrisEventsAfterLoad = 20.0;  // s after loading: the game replays unlocks / phases while loading
	constexpr double IrisPowerGap = 3.0;          // s: one fright for fuses that blow together
	constexpr double IrisDeathAgainGap = 60.0;    // s: a death this soon after the last one is "again?!"
	constexpr double IrisDeathFallWindow = 3.0;   // s: fall damage this soon before the death = it was the fall
	constexpr double IrisDeathMinDead = 2.0;      // s: the dying character is not "back" (it is still the old one for a moment)
	constexpr double IrisDeathAliveDelay = 1.5;   // s on their feet before she comes (not over the respawn fade-in)
	constexpr double IrisDeathWaitScene = 10.0;   // s she waits for another scene of hers to end, then she lets it go
	constexpr double IrisDeathGiveUp = 600.0;     // s: no respawn by then (still on the death screen, left the game): no comment
	constexpr double Never = 1.0e12;

	double Minutes(double Min, double Max) { return FMath::FRandRange(Min, Max) * 60.0; }
	double TipDelay(double N, bool bFirst) { return N <= 0.0 ? Never : bFirst ? Minutes(N / 3.0, N / 2.0) : Minutes(N * 5.0 / 6.0, N * 4.0 / 3.0); }
	double WalkDelay(double N, bool bFirst) { return N <= 0.0 ? Never : bFirst ? Minutes(N / 2.0, N * 0.75) : Minutes(N * 0.75, N * 1.25); }
}

void APTSubsystem::OnIrisMomentsChanged(bool bTips, bool bWalks)
{
	// a new interval counts from now (a shorter one does not wait for the old, longer timer)
	const double Now = FPlatformTime::Seconds();
	if (bTips) IrisNextTip = Now + TipDelay(Settings.IrisTipMinutes, false);
	if (bWalks) IrisNextStroll = Now + WalkDelay(Settings.IrisWalkMinutes, false);
	Settings.Save();
}

FText APTSubsystem::NextIrisTip()
{
	static const FText Tips[] =
	{
		LOCTEXT("IrisTip1", "Click the time bar to see your playtime, the last save and when the next autosave comes."),
		LOCTEXT("IrisTip2", "Star items on the Items page and they show up in your favorites bar for quick access."),
		LOCTEXT("IrisTip3", "Save the places you like on the Teleport page. One click and you are back there."),
		LOCTEXT("IrisTip4", "Overclocking with Power Shards costs a lot more power than it adds output. Keep an eye on your grid!"),
		LOCTEXT("IrisTip5", "A Priority Power Switch decides which part of the factory goes dark first when the power runs short."),
		LOCTEXT("IrisTip6", "Somersloops can double what a machine makes. It needs a lot more power, though."),
		LOCTEXT("IrisTip7", "Too many leftover items? The AWESOME Sink turns them into coupons for the AWESOME Shop."),
		LOCTEXT("IrisTip8", "Power Storage keeps the factory running for a while when the generators can't keep up."),
		LOCTEXT("IrisTip9", "Hard drives from crash sites unlock alternate recipes in the MAM."),
		LOCTEXT("IrisTip10", "Make a backup save before big changes. Then you can always go back."),
		LOCTEXT("IrisTip11", "Don't forget a short break now and then. The factory will wait for you!"),
	};
	constexpr int32 Num = UE_ARRAY_COUNT(Tips);
	IrisTipIndex = IrisTipIndex < 0 ? FMath::RandRange(0, Num - 1) : (IrisTipIndex + 1) % Num;
	// the tips are the same for every personality; the others put a line of their own in front
	static const FText Intros[3][2] =
	{
		{ LOCTEXT("IrisTipIntroSarc1", "Listen up, genius: {0}"), LOCTEXT("IrisTipIntroSarc2", "Not that you asked, but: {0}") },
		{ LOCTEXT("IrisTipIntroCalm1", "A small thought: {0}"), LOCTEXT("IrisTipIntroCalm2", "Whenever you're ready: {0}") },
		{ LOCTEXT("IrisTipIntroChaos1", "PSST! TIP TIME! {0}"), LOCTEXT("IrisTipIntroChaos2", "Okay okay okay, listen: {0}") },
	};
	const int32 P = FMath::Clamp(Settings.IrisPersonality, 0, 3);
	if (P == 0) return Tips[IrisTipIndex];
	return FText::Format(Intros[P - 1][FMath::RandRange(0, 1)], Tips[IrisTipIndex]);
}

int32 APTSubsystem::IrisPersonalityNow = 0;

namespace
{
	int32 IrisPers(int32 Personality) { return FMath::Clamp(Personality < 0 ? APTSubsystem::IrisPersonalityNow : Personality, 0, 3); }

	/** one of Num lines, not the same as last time (per moment) */
	int32 IrisVariant(int32 Num, int32& Last)
	{
		if (Num <= 1) return 0;
		int32 Pick = FMath::RandRange(0, Num - 1);
		if (Pick == Last) Pick = (Pick + 1) % Num;
		Last = Pick;
		return Pick;
	}
}

// Iris' lines by personality (0 friendly = her original lines, 1 sarcastic, 2 calm, 3 chaotic).
// The friendly keys are the old ones (translations stay); the others have their own keys (..._Sarc / _Calm / _Chaos).
FText APTSubsystem::IrisJoyText(int32 Kind, int32 Personality)
{
	Kind = FMath::Clamp(Kind, 0, 4); // 0 milestone, 1 research, 2 alternate, 3 phase, 4 HUB
	static const FText Lines[4][5] =
	{
		{
			LOCTEXT("IrisJoyMilestone", "Milestone complete! On to the next one!"),
			LOCTEXT("IrisJoyResearch", "Research complete! Let's see what's new."),
			LOCTEXT("IrisJoyAlternate", "A new alternate recipe! Time to try it out."),
			LOCTEXT("IrisJoyPhase", "Space Elevator phase complete! FICSIT is proud of us!"),
			LOCTEXT("IrisJoyHub", "HUB upgrade done! Our base is growing."),
		},
		{
			LOCTEXT("IrisJoyMilestone_Sarc", "A milestone. Wow. Only took forever."),
			LOCTEXT("IrisJoyResearch_Sarc", "Research done. Look at us, being scientists."),
			LOCTEXT("IrisJoyAlternate_Sarc", "An alternate recipe. Because the normal one was too easy, right?"),
			LOCTEXT("IrisJoyPhase_Sarc", "Space Elevator phase complete. FICSIT might even remember your name now."),
			LOCTEXT("IrisJoyHub_Sarc", "HUB upgrade. Our shed is slightly less of a shed now."),
		},
		{
			LOCTEXT("IrisJoyMilestone_Calm", "Milestone complete. Nice and steady."),
			LOCTEXT("IrisJoyResearch_Calm", "Research complete. Take your time looking at what's new."),
			LOCTEXT("IrisJoyAlternate_Calm", "A new alternate recipe. No rush, try it when it fits."),
			LOCTEXT("IrisJoyPhase_Calm", "Space Elevator phase complete. Well done. Take a moment to enjoy it."),
			LOCTEXT("IrisJoyHub_Calm", "HUB upgrade done. One calm step at a time."),
		},
		{
			LOCTEXT("IrisJoyMilestone_Chaos", "MILESTONE! I'm screaming! The conveyor belts are screaming!"),
			LOCTEXT("IrisJoyResearch_Chaos", "RESEARCH DONE! Science! SCIENCE! What did we unlock?!"),
			LOCTEXT("IrisJoyAlternate_Chaos", "NEW RECIPE! Let's rebuild EVERYTHING! Right now!"),
			LOCTEXT("IrisJoyPhase_Chaos", "PHASE COMPLETE! Space Elevator party! Who brought the snacks?!"),
			LOCTEXT("IrisJoyHub_Chaos", "HUB UPGRADE! Bigger base! Bigger chaos! I love it!"),
		},
	};
	return Lines[IrisPers(Personality)][Kind];
}

FText APTSubsystem::IrisTiredText(int32 Kind, int32 Personality)
{
	Kind = FMath::Clamp(Kind, 0, 2); // 0 long session, 1 after midnight, 2 idle
	static const FText Lines[4][3] =
	{
		{
			LOCTEXT("IrisTiredLong", "We have been building for a long time... how about a short break?"),
			LOCTEXT("IrisTiredMidnight", "It's past midnight... the factory runs fine without us for a while."),
			LOCTEXT("IrisTiredIdle", "Still there? I'll just sit here for a bit."),
		},
		{
			LOCTEXT("IrisTiredLong_Sarc", "Hours of building. Your chair must really love you."),
			LOCTEXT("IrisTiredMidnight_Sarc", "Past midnight. Sure, sleep is overrated."),
			LOCTEXT("IrisTiredIdle_Sarc", "Oh, don't mind me. I'll just sit here. Waiting. Forever."),
		},
		{
			LOCTEXT("IrisTiredLong_Calm", "We've been at it for a while. A short break would feel good."),
			LOCTEXT("IrisTiredMidnight_Calm", "It's late. The factory will still be here tomorrow."),
			LOCTEXT("IrisTiredIdle_Calm", "Take your time. I'll rest here until you're back."),
		},
		{
			LOCTEXT("IrisTiredLong_Chaos", "We've been building for AGES! Snack break? Dance break? Both?!"),
			LOCTEXT("IrisTiredMidnight_Chaos", "It's past midnight! Night shift! Spooky factory hours!"),
			LOCTEXT("IrisTiredIdle_Chaos", "Helloooo? Did you leave? I'm counting conveyor belts. 1... 2... 7?"),
		},
	};
	return Lines[IrisPers(Personality)][Kind];
}

FText APTSubsystem::IrisFallText(int32 Personality)
{
	static const FText Lines[4][2] =
	{
		{ LOCTEXT("IrisFall", "Ouch! Careful with those falls, pioneer!"), FText() },
		{ LOCTEXT("IrisFall_Sarc1", "Gravity 1, pioneer 0."), LOCTEXT("IrisFall_Sarc2", "Nice landing. Said nobody ever.") },
		{ LOCTEXT("IrisFall_Calm1", "Breathe. The ground isn't going anywhere."), LOCTEXT("IrisFall_Calm2", "Easy now. Maybe the stairs next time.") },
		{ LOCTEXT("IrisFall_Chaos1", "WHEEE... oh, that was you? Do it again, I didn't film it!"), LOCTEXT("IrisFall_Chaos2", "Ten out of ten for style! Zero for the landing!") },
	};
	static int32 Last = -1;
	const int32 P = IrisPers(Personality);
	return Lines[P][P == 0 ? 0 : IrisVariant(2, Last)];
}

FText APTSubsystem::IrisPowerText(int32 Personality)
{
	static const FText Lines[4][2] =
	{
		{ LOCTEXT("IrisPowerOut", "Eek! The power is out! A fuse blew somewhere."), FText() },
		{ LOCTEXT("IrisPowerOut_Sarc1", "Oh, darkness. Bold design choice."), LOCTEXT("IrisPowerOut_Sarc2", "Power's out. Who could have seen that coming? Everyone.") },
		{ LOCTEXT("IrisPowerOut_Calm1", "The power is out. No stress, let's look for the fuse together."), LOCTEXT("IrisPowerOut_Calm2", "It's dark for a moment. A fuse blew, nothing more.") },
		{ LOCTEXT("IrisPowerOut_Chaos1", "LIGHTS OUT! Spooky factory party!"), LOCTEXT("IrisPowerOut_Chaos2", "Eek! Who turned off the sun?! FUSE! FUSE!") },
	};
	static int32 Last = -1;
	const int32 P = IrisPers(Personality);
	return Lines[P][P == 0 ? 0 : IrisVariant(2, Last)];
}

FText APTSubsystem::IrisDoneText(int32 Personality)
{
	switch (IrisPers(Personality))
	{
	case 1: return LOCTEXT("IrisDone_Sarc", "Project Assembly is on its way. I'm almost impressed. Almost.");
	case 2: return LOCTEXT("IrisDone_Calm", "We did it. Project Assembly is on its way. Thank you, pioneer.");
	case 3: return LOCTEXT("IrisDone_Chaos", "WE DID IT! PROJECT ASSEMBLY! I'm crying! Are you crying?!");
	default: return LOCTEXT("IrisDone", "We did it! Project Assembly is on its way. Thank you, pioneer!");
	}
}

FText APTSubsystem::IrisDeathText(int32 SaveDeaths, bool bAgain, bool bFall, int32 Personality)
{
	// per personality: first death, again (< 1 min), round number, fall, two / three normal lines ({0} = deaths in this save)
	struct FLines { FText First, Again, Round, Fall, Normal[3]; };
	static const FLines Lines[4] =
	{
		{
			LOCTEXT("IrisDeathFirst", "Oh no, you didn't make it! Don't worry, the factory waited for you."),
			LOCTEXT("IrisDeathAgain", "Again?! That was death number {0} in this save. Take a deep breath, pioneer."),
			LOCTEXT("IrisDeathRound", "{0} deaths in this save! That's an anniversary... let's not celebrate it."),
			LOCTEXT("IrisDeathFall", "Gravity won again... Death number {0} in this save. Careful up there!"),
			{
				LOCTEXT("IrisDeath1", "Welcome back, pioneer! That was death number {0} in this save."),
				LOCTEXT("IrisDeath2", "Back on your feet! Deaths in this save: {0}."),
				LOCTEXT("IrisDeath3", "Phew, there you are again! That was number {0}. Let's keep it there for a while."),
			}
		},
		{
			LOCTEXT("IrisDeathFirst_Sarc", "Dead already? Well, the factory won't build itself."),
			LOCTEXT("IrisDeathAgain_Sarc", "Again?! Death number {0}. Is this a speedrun?"),
			LOCTEXT("IrisDeathRound_Sarc", "{0} deaths in this save. FICSIT should give you a bulk discount."),
			LOCTEXT("IrisDeathFall_Sarc", "Gravity: still undefeated. Death number {0} in this save."),
			{
				LOCTEXT("IrisDeath1_Sarc", "Welcome back. Death number {0}. Very efficient."),
				LOCTEXT("IrisDeath2_Sarc", "Back again? That makes {0} deaths in this save. Impressive, in a way."),
				FText(),
			}
		},
		{
			LOCTEXT("IrisDeathFirst_Calm", "That didn't work out. It's okay, the factory waited for you."),
			LOCTEXT("IrisDeathAgain_Calm", "Again. That was death number {0}. Breathe, and take it slow."),
			LOCTEXT("IrisDeathRound_Calm", "That was death number {0} in this save. All good, let's keep going."),
			LOCTEXT("IrisDeathFall_Calm", "A hard landing. Death number {0} in this save. Slowly next time."),
			{
				LOCTEXT("IrisDeath1_Calm", "Welcome back. That was death number {0} in this save."),
				LOCTEXT("IrisDeath2_Calm", "There you are. Death number {0}, and we carry on."),
				FText(),
			}
		},
		{
			LOCTEXT("IrisDeathFirst_Chaos", "YOU DIED! So dramatic! But you're back! Hi again!"),
			LOCTEXT("IrisDeathAgain_Chaos", "AGAIN?! Death number {0}! Is this a new hobby?!"),
			LOCTEXT("IrisDeathRound_Chaos", "{0} DEATHS! Anniversary! Should I bake a cake?!"),
			LOCTEXT("IrisDeathFall_Chaos", "SPLAT! Death number {0}! The ground wins again!"),
			{
				LOCTEXT("IrisDeath1_Chaos", "BACK FROM THE DEAD! Death number {0}! Spooky!"),
				LOCTEXT("IrisDeath2_Chaos", "Respawn number {0}! You're basically a cat now!"),
				FText(),
			}
		},
	};
	const FLines& L = Lines[IrisPers(Personality)];
	const FText Num = FText::AsNumber(FMath::Max(1, SaveDeaths));
	if (SaveDeaths <= 1) return L.First;
	if (bAgain) return FText::Format(L.Again, Num);
	if (SaveDeaths == 10 || SaveDeaths == 25 || SaveDeaths == 50 || SaveDeaths % 100 == 0) return FText::Format(L.Round, Num);
	if (bFall) return FText::Format(L.Fall, Num);
	static int32 Last = -1;
	return FText::Format(L.Normal[IrisVariant(L.Normal[2].IsEmpty() ? 2 : 3, Last)], Num);
}

FText APTSubsystem::IrisPersonalitySample(int32 Personality)
{
	// the same moment for all four (a milestone; always the same line, the Iris page shows it every frame)
	return IrisJoyText(0, Personality);
}

void APTSubsystem::SetIrisPersonality(int32 Personality)
{
	Settings.IrisPersonality = FMath::Clamp(Personality, 0, 3);
	IrisPersonalityNow = Settings.IrisPersonality;
	Settings.Save();
}

void APTSubsystem::ResetIrisSpot()
{
	Settings.IrisPos = FVector2D(0.03, -1.0); // top left (SPTIrisBuddy::Lift)
	Settings.Save();
	if (IrisBuddy.IsValid()) IrisBuddy->SetSpot(Settings.IrisPos);
}

bool APTSubsystem::IrisMayForce() const
{
	IrisPersonalityNow = FMath::Clamp(Settings.IrisPersonality, 0, 3); // profiles can change it without SetIrisPersonality
	return !bDedicatedServer && bWorldStarted && Settings.bIrisUnlocked && Settings.bIrisInGame && IrisBuddy.IsValid() && !bBehindPauseMenu;
}

void APTSubsystem::UnlockIris()
{
	if (Settings.bIrisUnlocked && Settings.bIrisInGame) return;
	Settings.bIrisUnlocked = true;
	Settings.bIrisInGame = true; // a new rose brings her back, like the other rose choices
	Settings.Save();
}

void APTSubsystem::SetIrisInGame(bool bOn)
{
	// switching her on unlocks her for good (the rose does the same); before, she stays away (old files: irisInGame is true)
	if (bOn) Settings.bIrisUnlocked = true;
	Settings.bIrisInGame = bOn;
	Settings.Save();
	if (!bOn && IrisBuddy.IsValid()) IrisBuddy->Stop();
}

bool APTSubsystem::IrisMayShowUp(bool bInterrupt) const
{
	IrisPersonalityNow = FMath::Clamp(Settings.IrisPersonality, 0, 3); // profiles can change it without SetIrisPersonality
	if (bDedicatedServer || !bWorldStarted || !Settings.bIrisUnlocked || !Settings.bIrisInGame || !IrisBuddy.IsValid()) return false;
	if (bMenuOpen || bBehindPauseMenu) return false;
	const UWorld* World = GetWorld();
	if (!World || World->IsPaused()) return false;
	return bInterrupt ? IrisBuddy->IsInterruptible() : !IrisBuddy->IsBusy();
}

void APTSubsystem::StartIris()
{
	IrisPersonalityNow = FMath::Clamp(Settings.IrisPersonality, 0, 3);
	const double Now = FPlatformTime::Seconds();
	IrisStarted = Now;
	IrisNextTip = Now + TipDelay(Settings.IrisTipMinutes, true);
	IrisNextStroll = Now + WalkDelay(Settings.IrisWalkMinutes, true);
	UWorld* World = GetWorld();
	if (!World) return;
	// events: she is happy about unlocks and a finished Space Elevator phase (bound once per world, checked in the handlers)
	if (AFGSchematicManager* Schematics = PTCompat::IsOn(EPTCompat::Unlocks) ? AFGSchematicManager::Get(World) : nullptr)
	{
		Schematics->PurchasedSchematicDelegate.AddUniqueDynamic(this, &APTSubsystem::OnIrisSchematicPurchased);
	}
	AFGGamePhaseManager* Phases = PTCompat::IsOn(EPTCompat::IrisPhases) ? AFGGamePhaseManager::Get(World) : nullptr;
	if (Phases)
	{
		Phases->mOnCurrentGamePhaseUpdated.AddUniqueDynamic(this, &APTSubsystem::OnIrisGamePhaseUpdated);
		Phases->mOnGameCompleted.AddUniqueDynamic(this, &APTSubsystem::OnIrisGameCompleted);
	}
	// deaths: the session statistics' death hook tells us (deaths of this save counted there)
	PTSessionStats::OnLocalDeath().Remove(IrisDeathHandle);
	IrisDeathHandle = PTSessionStats::OnLocalDeath().AddUObject(this, &APTSubsystem::OnIrisLocalDeath);
	IrisDeathAt = IrisPrevDeathAt = IrisLastFallDamage = -1.0e9;
	// the rest: a light check every 5 s (a few comparisons; nothing happens while she is locked or switched off)
	TWeakObjectPtr<APTSubsystem> WeakSelf = this;
	World->GetTimerManager().SetTimer(IrisTimer, [WeakSelf]() { if (APTSubsystem* Self = WeakSelf.Get()) Self->CheckIris(); }, 5.f, true);
	// Iris as the player model: the game's equip events apply it again (respawn, gas mask on / off)
	PTPlayerModel::Start(this);
	ApplyPlayerModel();
}

void APTSubsystem::StopIris()
{
	PTPlayerModel::Stop();
	PTLocker::Stop();
	PTSessionStats::OnLocalDeath().Remove(IrisDeathHandle);
	IrisDeathHandle.Reset();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(IrisTimer);
		World->GetTimerManager().ClearTimer(IrisDeathTimer);
		if (AFGSchematicManager* Schematics = PTCompat::IsOn(EPTCompat::Unlocks) ? AFGSchematicManager::Get(World) : nullptr) Schematics->PurchasedSchematicDelegate.RemoveDynamic(this, &APTSubsystem::OnIrisSchematicPurchased);
		if (AFGGamePhaseManager* Phases = PTCompat::IsOn(EPTCompat::IrisPhases) ? AFGGamePhaseManager::Get(World) : nullptr)
		{
			Phases->mOnCurrentGamePhaseUpdated.RemoveDynamic(this, &APTSubsystem::OnIrisGamePhaseUpdated);
			Phases->mOnGameCompleted.RemoveDynamic(this, &APTSubsystem::OnIrisGameCompleted);
		}
	}
}

void APTSubsystem::CheckIris()
{
	// player model: a cheap check every 5 s, catches a new character the equip events did not report
	if (Settings.IrisPlayerModel >= 0 || Settings.bHideGasMask || Settings.bHideBackEquipment || Settings.bHideLegEquipment || Settings.IrisWings != 0) ApplyPlayerModel();
	if (!Settings.bIrisUnlocked || !Settings.bIrisInGame || !IrisBuddy.IsValid()) return;
	const double Now = FPlatformTime::Seconds();

	// the player is away (no mouse / keyboard): she sits down and waits until they are back (once per break)
	const double Idle = FSlateApplication::IsInitialized()
		? FSlateApplication::Get().GetCurrentTime() - FSlateApplication::Get().GetLastUserInteractionTime() : 0.0;
	if (Idle < 60.0) bIrisIdleDone = false;

	if (!IrisMayShowUp()) return;
	const bool bGapOk = Now - IrisLastScene >= Settings.IrisSceneGapMinutes * 60.0;

	if (Settings.IrisAwayMinutes > 0.f && Idle >= Settings.IrisAwayMinutes * 60.0 && !bIrisIdleDone)
	{
		bIrisIdleDone = true;
		IrisLastScene = Now;
		IrisBuddy->PlaySit(IrisTiredText(2), true);
		return;
	}
	if (!bGapOk) return;

	// after midnight (local time), once per session
	const int32 Hour = FDateTime::Now().GetHour();
	if (Settings.bIrisLateNight && !bIrisMidnightDone && Hour >= 0 && Hour < 4 && Now - IrisStarted > 60.0)
	{
		bIrisMidnightDone = true;
		IrisLastScene = Now;
		IrisBuddy->PlaySit(IrisTiredText(1), false);
		return;
	}
	// long session: every N hours of real play since loading
	if (Settings.IrisLongSessionHours > 0.f && RealPlaySinceLoad >= (IrisTiredHours + Settings.IrisLongSessionHours) * 3600.0)
	{
		IrisTiredHours += Settings.IrisLongSessionHours;
		IrisLastScene = Now;
		IrisBuddy->PlaySit(IrisTiredText(0), false);
		return;
	}
	if (Now >= IrisNextTip)
	{
		IrisNextTip = Now + TipDelay(Settings.IrisTipMinutes, false);
		IrisLastScene = Now;
		IrisBuddy->PlayTalk(NextIrisTip());
		return;
	}
	if (Now >= IrisNextStroll)
	{
		IrisNextStroll = Now + WalkDelay(Settings.IrisWalkMinutes, false);
		IrisLastScene = Now;
		IrisBuddy->PlayStroll(FMath::FRand() < 0.5f, FMath::FRand() * 100.f < Settings.IrisTripChance, FMath::FRand() * 100.f < Settings.IrisDoorChance);
	}
}

void APTSubsystem::OnIrisSchematicPurchased(TSubclassOf<UFGSchematic> Schematic)
{
	const double Now = FPlatformTime::Seconds();
	if (!Settings.bIrisJoy || !Schematic || Now - IrisStarted < IrisEventsAfterLoad || Now - IrisLastJoy < IrisJoyGap || !IrisMayShowUp(true)) return;
	int32 Kind;
	switch (UFGSchematic::GetType(Schematic))
	{
	case ESchematicType::EST_Milestone: Kind = 0; break;
	case ESchematicType::EST_MAM: Kind = 1; break;
	case ESchematicType::EST_Alternate: Kind = 2; break;
	case ESchematicType::EST_Tutorial: Kind = 4; break;
	default: return; // shop, customizer, cheats: nothing to celebrate
	}
	IrisLastJoy = IrisLastScene = Now;
	IrisBuddy->PlayJoy(IrisJoyText(Kind));
}

void APTSubsystem::OnIrisGamePhaseUpdated(UFGGamePhase* Phase, bool bSuppressNarrativeMessages)
{
	const double Now = FPlatformTime::Seconds();
	if (!Settings.bIrisJoy || !Phase || bSuppressNarrativeMessages || Now - IrisStarted < IrisEventsAfterLoad || !IrisMayShowUp(true)) return;
	IrisLastJoy = IrisLastScene = Now; // the phase unlocks milestones right after: those do not need a second scene
	IrisBuddy->PlayJoy(IrisJoyText(3));
}

void APTSubsystem::OnIrisFallDamage()
{
	const double Now = FPlatformTime::Seconds();
	IrisLastFallDamage = Now; // for the death comment, also while the trip is switched off
	if (!Settings.bIrisFallTrip || Now - IrisLastFall < IrisFallGap || !IrisMayShowUp(true)) return;
	IrisLastFall = IrisLastScene = Now;
	IrisBuddy->PlayTrip(IrisFallText());
}

void APTSubsystem::OnIrisPowerOut()
{
	const double Now = FPlatformTime::Seconds();
	UE_LOG(LogPioneerToolkit, Display, TEXT("Iris: a fuse blew"));
	// every power outage (fuses that blow together count once); also with the menu open, replaces what she is doing
	if (!Settings.bIrisBigMoments || Now - IrisStarted < IrisEventsAfterLoad || Now - IrisLastPowerOut < IrisPowerGap || !IrisMayForce()) return;
	IrisLastPowerOut = IrisLastScene = Now;
	IrisBuddy->PlayStartle(IrisPowerText());
}

void APTSubsystem::OnIrisGameCompleted(bool bSuppressNarrativeMessages)
{
	const double Now = FPlatformTime::Seconds();
	if (!Settings.bIrisBigMoments || Now - IrisStarted < IrisEventsAfterLoad || !IrisMayForce()) return; // a completed save fires this while loading
	IrisLastJoy = IrisLastScene = Now;
	IrisBuddy->PlayCelebrate(IrisDoneText());
}

void APTSubsystem::OnIrisLocalDeath(int32 SessionDeaths, int32 SaveDeaths)
{
	const double Now = FPlatformTime::Seconds();
	IrisPrevDeathAt = IrisDeathAt;
	IrisDeathAt = Now;
	if (!Settings.bIrisDeaths || !Settings.bIrisUnlocked || !Settings.bIrisInGame || Now - IrisStarted < IrisEventsAfterLoad) return;
	IrisDeathCount = SaveDeaths;
	bIrisDeathAgain = Now - IrisPrevDeathAt < IrisDeathAgainGap;
	bIrisDeathFall = Now - IrisLastFallDamage < IrisDeathFallWindow;
	IrisAliveSince = -1.0;
	UE_LOG(LogPioneerToolkit, Display, TEXT("Iris: player died (%d in this save%s%s), comment after the respawn"),
		SaveDeaths, bIrisDeathAgain ? TEXT(", again") : TEXT(""), bIrisDeathFall ? TEXT(", fall") : TEXT(""));
	// the death screen and the respawn are the game's: we only look every 0.5 s until the player is back (stops then)
	if (UWorld* World = GetWorld())
	{
		TWeakObjectPtr<APTSubsystem> WeakSelf = this;
		World->GetTimerManager().SetTimer(IrisDeathTimer, [WeakSelf]() { if (APTSubsystem* Self = WeakSelf.Get()) Self->CheckIrisDeath(); }, 0.5f, true);
	}
}

void APTSubsystem::CheckIrisDeath()
{
	UWorld* World = GetWorld();
	const double Now = FPlatformTime::Seconds();
	auto Done = [this, World]() { if (World) World->GetTimerManager().ClearTimer(IrisDeathTimer); };
	if (!World || !Settings.bIrisDeaths || !Settings.bIrisUnlocked || !Settings.bIrisInGame || Now - IrisDeathAt > IrisDeathGiveUp) { Done(); return; }
	if (Now - IrisDeathAt < IrisDeathMinDead) return;
	const APlayerController* PC = World->GetFirstPlayerController();
	const AFGCharacterPlayer* Player = PC ? Cast<AFGCharacterPlayer>(PC->GetPawn()) : nullptr;
	if (!Player || !Player->IsAliveAndWell() || Player->IsRagdolled()) { IrisAliveSince = -1.0; return; }
	if (IrisAliveSince < 0.0) IrisAliveSince = Now;
	if (Now - IrisAliveSince < IrisDeathAliveDelay) return;
	if (!IrisMayShowUp(true))
	{
		// menu open, paused, or another scene of hers that can't be cut: a little patience, then she lets it go
		if (Now - IrisAliveSince > IrisDeathAliveDelay + IrisDeathWaitScene) Done();
		return;
	}
	Done();
	IrisLastScene = Now;
	const FText Text = IrisDeathText(IrisDeathCount, bIrisDeathAgain, bIrisDeathFall);
	if (bIrisDeathFall) IrisBuddy->PlayTrip(Text);
	else IrisBuddy->PlayTalk(Text);
}

#undef LOCTEXT_NAMESPACE
