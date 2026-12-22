// Greetings on fixed dates (Lunar New Year): a highlighted toast at the top of the screen, at the place of the time bar
// (SPTHud::ShowGreeting, also with the time bar switched off). For every player, each time they enter a world,
// from the first day on for GreetingDays days.
// The dates are compared with the local date of the player's computer, so it starts when the day starts where they live.
// Only the local screen: nothing is sent and nothing is saved.
#include "PTSubsystem.h"
#include "PTLog.h"
#include "UI/SPTHud.h"

#define LOCTEXT_NAMESPACE "PioneerToolkit"

namespace
{
	/** first day of the Lunar New Year (Chinese calendar; South Korea is one day later in 2027 and 2028) */
	struct FLunarNewYear { int32 Year; int32 Month; int32 Day; };
	const FLunarNewYear LunarNewYears[] = {
		{ 2027, 2, 6 },
		{ 2028, 1, 26 },
		{ 2029, 2, 13 },
		{ 2030, 2, 3 },
		{ 2031, 1, 23 },
		{ 2032, 2, 11 },
		{ 2033, 1, 31 },
		{ 2034, 2, 19 },
		{ 2035, 2, 8 },
		{ 2036, 1, 28 },
		{ 2037, 2, 15 },
	};
	constexpr int32 GreetingDays = 5;           // the first day and the four after it

	constexpr float GreetingFirstCheck = 10.f;  // s after the world started: not in the middle of the loading screen
	constexpr float GreetingCheckEvery = 60.f;  // s: also catches midnight while playing

	bool IsLunarNewYear(const FDateTime& Now)
	{
		for (const FLunarNewYear& L : LunarNewYears)
		{
			const FDateTime First(L.Year, L.Month, L.Day);
			if (Now >= First && Now < First + FTimespan::FromDays(GreetingDays)) return true;
		}
		return false;
	}
}

void APTSubsystem::TickGreeting(float RealDelta)
{
	if (bGreetingShown) return; // once per world: this subsystem is a new one in the next world
	GreetingTimer += RealDelta;
	if (GreetingTimer < (bGreetingChecked ? GreetingCheckEvery : GreetingFirstCheck)) return;
	GreetingTimer = 0.f;
	bGreetingChecked = true;
	if (!Hud.IsValid() || !IsLunarNewYear(FDateTime::Now())) return; // local time of the computer
	bGreetingShown = true;
	UE_LOG(LogPioneerToolkit, Display, TEXT("Greeting shown: Lunar New Year"));
	ShowGreetingNow();
}

void APTSubsystem::ShowGreetingNow()
{
	if (!Hud.IsValid()) return;
	Hud->ShowGreeting(LOCTEXT("GreetLunarTitle", "Happy Lunar New Year!"),
		LOCTEXT("GreetLunarBody", "Good luck, good health and a busy factory in the new year!"));
}

#undef LOCTEXT_NAMESPACE
