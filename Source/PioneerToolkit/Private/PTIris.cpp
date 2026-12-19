// Easter egg: Iris in the game, after the rose was found once (saved). She shows up now and then at the bottom left of
// the screen: a tip with a speech bubble, joy over a milestone / research / Space Elevator phase, a walk along the bottom
// of the screen (sometimes out of a door), tired after a long session / after midnight / while the player is away,
// a trip on fall damage, a fright when the power goes out.
// Events (milestone, phase, fall damage) call her directly; one light check every 5 s handles the rest (tips, walks, tired).
#include "PTSubsystem.h"
#include "PTLog.h"
#include "UI/SPTIrisBuddy.h"
#include "PTPlayerModel.h"
#include "PTIrisWings.h"
#include "PTRemoteCallObject.h"
#include "PTServerState.h"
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
	return Tips[IrisTipIndex];
}

FText APTSubsystem::IrisJoyText(int32 Kind)
{
	switch (Kind)
	{
	case 1: return LOCTEXT("IrisJoyResearch", "Research complete! Let's see what's new.");
	case 2: return LOCTEXT("IrisJoyAlternate", "A new alternate recipe! Time to try it out.");
	case 3: return LOCTEXT("IrisJoyPhase", "Space Elevator phase complete! FICSIT is proud of us!");
	case 4: return LOCTEXT("IrisJoyHub", "HUB upgrade done! Our base is growing.");
	default: return LOCTEXT("IrisJoyMilestone", "Milestone complete! On to the next one!");
	}
}

FText APTSubsystem::IrisTiredText(int32 Kind)
{
	switch (Kind)
	{
	case 1: return LOCTEXT("IrisTiredMidnight", "It's past midnight... the factory runs fine without us for a while.");
	case 2: return LOCTEXT("IrisTiredIdle", "Still there? I'll just sit here for a bit.");
	default: return LOCTEXT("IrisTiredLong", "We have been building for a long time... how about a short break?");
	}
}

FText APTSubsystem::IrisFallText()
{
	return LOCTEXT("IrisFall", "Ouch! Careful with those falls, pioneer!");
}

FText APTSubsystem::IrisDoneText()
{
	return LOCTEXT("IrisDone", "We did it! Project Assembly is on its way. Thank you, pioneer!");
}

void APTSubsystem::ResetIrisSpot()
{
	Settings.IrisPos = FVector2D(0.03, -1.0); // top left (SPTIrisBuddy::Lift)
	Settings.Save();
	if (IrisBuddy.IsValid()) IrisBuddy->SetSpot(Settings.IrisPos);
}

bool APTSubsystem::IrisMayForce() const
{
	return !bDedicatedServer && bWorldStarted && Settings.bIrisUnlocked && Settings.bIrisInGame && IrisBuddy.IsValid() && !bBehindPauseMenu;
}

FText APTSubsystem::IrisPowerText()
{
	return LOCTEXT("IrisPowerOut", "Eek! The power is out! A fuse blew somewhere.");
}

void APTSubsystem::UnlockIris()
{
	if (Settings.bIrisUnlocked && Settings.bIrisInGame) return;
	Settings.bIrisUnlocked = true;
	Settings.bIrisInGame = true; // a new rose brings her back, like the other rose choices
	Settings.Save();
}

void APTSubsystem::SetIrisPlayerModel(int32 Model)
{
	Settings.IrisPlayerModel = FMath::Clamp(Model, -1, PTPlayerModel::NumModels - 1);
	Settings.Save();
	ApplyPlayerModel();
}

void APTSubsystem::SetIrisPioneerMask(bool bOn)
{
	Settings.bIrisPioneerMask = bOn;
	Settings.Save();
	ApplyPlayerModel();
}

bool APTSubsystem::GetHideEquipment(int32 Slot) const
{
	return Slot == 0 ? Settings.bHideGasMask : Slot == 1 ? Settings.bHideBackEquipment : Slot == 2 && Settings.bHideLegEquipment;
}

void APTSubsystem::SetHideEquipment(int32 Slot, bool bHide)
{
	if (Slot == 0) Settings.bHideGasMask = bHide;
	else if (Slot == 1) Settings.bHideBackEquipment = bHide;
	else if (Slot == 2) Settings.bHideLegEquipment = bHide;
	else return;
	Settings.Save();
	ApplyPlayerModel();
}

void APTSubsystem::ApplyPlayerModel()
{
	if (bDedicatedServer || !bWorldStarted) return;
	// the Iris model belongs to the rose reward; the equipment switches work on their own
	const uint8 HiddenSlots = (Settings.bHideGasMask ? PTPlayerModel::HideHead : 0) | (Settings.bHideBackEquipment ? PTPlayerModel::HideBack : 0)
		| (Settings.bHideLegEquipment ? PTPlayerModel::HideLegs : 0);
	PTPlayerModel::Apply(GetPlayer(), Settings.IrisPlayerModel, Settings.bIrisPioneerMask, HiddenSlots, PTIrisWings::Clamp(Settings.IrisWings));
}

void APTSubsystem::SetIrisWings(int32 Style)
{
	Settings.IrisWings = PTIrisWings::Clamp(Style);
	Settings.Save();
	ApplyPlayerModel();
}

void APTSubsystem::TickLooks(float RealDelta)
{
	LookTimer -= RealDelta;
	if (LookTimer > 0.f) return;
	LookTimer = 0.5f;
	UWorld* World = GetWorld();
	if (bDedicatedServer || !bWorldStarted || !World) return;
	const uint8 Hidden = (Settings.bHideGasMask ? PTPlayerModel::HideHead : 0) | (Settings.bHideBackEquipment ? PTPlayerModel::HideBack : 0)
		| (Settings.bHideLegEquipment ? PTPlayerModel::HideLegs : 0);
	const uint8 Wings = PTIrisWings::Clamp(Settings.IrisWings);
	// our wings: follow the camera (1st / 3rd person) and a pack the game attached late (cheap, nothing loads twice)
	PTPlayerModel::SyncWings(GetPlayer(), Wings, Hidden);
	if (World->GetNetMode() == NM_Standalone) return;
	// ours to the others (only when it changed; again once the way to the server is there)
	const int8 Model = (int8)FMath::Clamp(Settings.IrisPlayerModel, -1, PTPlayerModel::NumModels - 1);
	const int32 Key = (Model + 1) | (Settings.bIrisPioneerMask ? 0x10 : 0) | (Hidden << 5) | (Wings << 8);
	if (Key != SharedLookKey)
	{
		bool bSent = false;
		if (IsJoinedClient())
		{
			if (UPTRemoteCallObject* Rco = GetServerRco()) { Rco->Server_SetLook(Model, Settings.bIrisPioneerMask, Hidden, Wings); bSent = true; }
		}
		else if (APTServerState* State = GetServerState())
		{
			APlayerController* PC = GetLocalPC();
			if (PC && PC->PlayerState) { State->SetLook(PC->PlayerState, Model, Settings.bIrisPioneerMask, Hidden, Wings); bSent = true; }
		}
		if (bSent) SharedLookKey = Key;
	}
	// theirs onto their characters
	PTPlayerModel::ApplyRemote(World, GetServerState());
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
	if (bDedicatedServer || !bWorldStarted || !Settings.bIrisUnlocked || !Settings.bIrisInGame || !IrisBuddy.IsValid()) return false;
	if (bMenuOpen || bBehindPauseMenu) return false;
	const UWorld* World = GetWorld();
	if (!World || World->IsPaused()) return false;
	return bInterrupt ? IrisBuddy->IsInterruptible() : !IrisBuddy->IsBusy();
}

void APTSubsystem::StartIris()
{
	const double Now = FPlatformTime::Seconds();
	IrisStarted = Now;
	IrisNextTip = Now + TipDelay(Settings.IrisTipMinutes, true);
	IrisNextStroll = Now + WalkDelay(Settings.IrisWalkMinutes, true);
	UWorld* World = GetWorld();
	if (!World) return;
	// events: she is happy about unlocks and a finished Space Elevator phase (bound once per world, checked in the handlers)
	if (AFGSchematicManager* Schematics = AFGSchematicManager::Get(World))
	{
		Schematics->PurchasedSchematicDelegate.AddUniqueDynamic(this, &APTSubsystem::OnIrisSchematicPurchased);
	}
	if (AFGGamePhaseManager* Phases = AFGGamePhaseManager::Get(World))
	{
		Phases->mOnCurrentGamePhaseUpdated.AddUniqueDynamic(this, &APTSubsystem::OnIrisGamePhaseUpdated);
		Phases->mOnGameCompleted.AddUniqueDynamic(this, &APTSubsystem::OnIrisGameCompleted);
	}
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
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(IrisTimer);
		if (AFGSchematicManager* Schematics = AFGSchematicManager::Get(World)) Schematics->PurchasedSchematicDelegate.RemoveDynamic(this, &APTSubsystem::OnIrisSchematicPurchased);
		if (AFGGamePhaseManager* Phases = AFGGamePhaseManager::Get(World))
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

#undef LOCTEXT_NAMESPACE
