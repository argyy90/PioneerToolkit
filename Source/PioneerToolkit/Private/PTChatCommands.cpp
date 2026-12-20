// Chat commands in the game chat (!fly, !fly <speed>, !flyspeeds, toolkit commands) and their replies.
// Part of APTSubsystem (PTSubsystem.h); the actor itself, tick, menu, HUD and settings are in PTSubsystem.cpp.

#include "PTSubsystem.h"
#include "Engine/World.h"
#include "FGChatManager.h"
#include "PTLog.h"
#include "Engine/LocalPlayer.h"
#include "PTPerf.h"

void APTSubsystem::ChatReply(const FString& Text)
{
	if (AFGChatManager* Chat = AFGChatManager::Get(GetWorld()))
	{
		FChatMessageStruct Msg;
		Msg.MessageText = FText::FromString(Text);
		Msg.MessageType = EFGChatMessageType::CMT_SystemMessage;
		// right after the command, so the chat window sorts it in correctly
		Msg.ServerTimeStamp = CurrentCommandTimestamp + 0.001f;
		Msg.bIsLocalPlayerMessage = false;
		Chat->AddChatMessageToReceived(Msg);
	}
}

void APTSubsystem::ProcessChat()
{
	PTPerf::FScope PerfScope(PTPerf::ChatProcess);
	AFGChatManager* Chat = AFGChatManager::Get(GetWorld());
	if (!Chat) return;

	TArray<FChatMessageStruct> Messages;
	Chat->GetReceivedChatMessages(Messages);

	float Newest = LastChatTimestamp;
	for (const FChatMessageStruct& Msg : Messages)
	{
		Newest = FMath::Max(Newest, Msg.ServerTimeStamp);
	}

	if (LastChatTimestamp < 0.f)
	{
		// first look: do not replay old messages from the history
		LastChatTimestamp = FMath::Max(0.f, Newest);
		return;
	}

	// the same message can show up twice in the history (local copy + broadcast), handle each one once
	TSet<FString> Handled;
	for (const FChatMessageStruct& Msg : Messages)
	{
		if (Msg.ServerTimeStamp > LastChatTimestamp && Msg.bIsLocalPlayerMessage)
		{
			const FString Text = Msg.MessageText.ToString().TrimStartAndEnd();
			const FString& Id = Text; // one command per text and frame
			if (Handled.Contains(Id)) continue;
			Handled.Add(Id);
			// the copy may also arrive a few frames later
			const double Now = FPlatformTime::Seconds();
			if (Text == LastChatCommand && Now - LastChatCommandTime < 1.0) continue;
			LastChatCommand = Text;
			LastChatCommandTime = Now;
			CurrentCommandTimestamp = Msg.ServerTimeStamp;
			HandleChatCommand(Text);
		}
	}
	LastChatTimestamp = FMath::Max(Newest, CurrentCommandTimestamp + 0.001f);
}

void APTSubsystem::HandleChatCommand(const FString& Message)
{
	if (HandleToolkitChatCommand(Message)) return;
	if (!Message.StartsWith(TEXT("!fly"), ESearchCase::IgnoreCase)) return;

	TArray<FString> Parts;
	Message.ParseIntoArrayWS(Parts);
	if (Parts.Num() == 0) return;
	const FString Cmd = Parts[0].ToLower();

	if (Cmd == TEXT("!flyspeed") || Cmd == TEXT("!flyspeeds"))
	{
		FString List;
		for (const FPTFlyPreset& P : Settings.FlyPresets)
		{
			List += FString::Printf(TEXT("%s%s (%s, %.0f m/s)"), List.IsEmpty() ? TEXT("") : TEXT(", "), *P.Key, *P.Label, P.Speed);
		}
		const FPTFlyPreset* Active = GetActiveFlyPreset();
		ChatReply(FString::Printf(TEXT("Fly speed: %s. Available: %s"), Active ? *Active->Label : TEXT("-"), *List));
		return;
	}

	if (Cmd != TEXT("!fly")) return;

	if (Parts.Num() == 1)
	{
		SetFly(!Settings.bFlyEnabled);
		ChatReply(Settings.bFlyEnabled ? TEXT("Fly enabled") : TEXT("Fly disabled"));
		return;
	}

	const FString Arg = Parts[1].ToLower();
	if (Arg == TEXT("on") || Arg == TEXT("off"))
	{
		SetFly(Arg == TEXT("on"));
		ChatReply(Settings.bFlyEnabled ? TEXT("Fly enabled") : TEXT("Fly disabled"));
		return;
	}

	const int32 Index = FindFlyPreset(Parts[1]);
	if (Index == INDEX_NONE)
	{
		ChatReply(FString::Printf(TEXT("Unknown fly speed '%s'. Use !flyspeeds"), *Parts[1]));
		return;
	}
	const FPTFlyPreset* Old = GetActiveFlyPreset();
	const FString OldLabel = Old ? Old->Label : FString(TEXT("-"));
	SetFlyPresetIndex(Index);
	ChatReply(FString::Printf(TEXT("Changed fly speed from %s to %s"), *OldLabel, *Settings.FlyPresets[Index].Label));
}

bool APTSubsystem::HandleToolkitChatCommand(const FString& Message)
{
	TArray<FString> Parts;
	Message.ParseIntoArrayWS(Parts);
	if (Parts.Num() == 0) return false;
	const FString Cmd = Parts[0].ToLower();
	const FString Rest = Message.TrimStartAndEnd().Mid(Parts[0].Len()).TrimStartAndEnd();

	if (Cmd == TEXT("!menu"))
	{
		PendingOpenFrames = 3;
		return true;
	}
	if (Cmd == TEXT("!tp"))
	{
		if (Rest.IsEmpty())
		{
			FString Names;
			for (const FPTTeleport& T : Teleports) Names += (Names.IsEmpty() ? TEXT("") : TEXT(", ")) + T.Name;
			ChatReply(Names.IsEmpty() ? TEXT("No saved locations. Save some on the Teleport page.") : FString::Printf(TEXT("Locations: %s. Use !tp <name> or !tp back"), *Names));
			return true;
		}
		if (Rest.Equals(TEXT("back"), ESearchCase::IgnoreCase))
		{
			ChatReply(TeleportBack().ToString());
			return true;
		}
		// exact name first, then the first name that starts with / contains the text
		const FPTTeleport* Found = Teleports.FindByPredicate([&Rest](const FPTTeleport& T) { return T.Name.Equals(Rest, ESearchCase::IgnoreCase); });
		if (!Found) Found = Teleports.FindByPredicate([&Rest](const FPTTeleport& T) { return T.Name.StartsWith(Rest, ESearchCase::IgnoreCase); });
		if (!Found) Found = Teleports.FindByPredicate([&Rest](const FPTTeleport& T) { return T.Name.Contains(Rest, ESearchCase::IgnoreCase); });
		ChatReply(Found ? TeleportToLocation(Found->Id).ToString() : FString::Printf(TEXT("No saved location '%s'. Use !tp to list them"), *Rest));
		return true;
	}
	if (Cmd == TEXT("!speed"))
	{
		if (Rest.IsEmpty() || Rest.Equals(TEXT("off"), ESearchCase::IgnoreCase) || Rest == TEXT("1"))
		{
			SetGameSpeedActive(false);
			ChatReply(TEXT("Game speed 1x"));
			return true;
		}
		const float Speed = FCString::Atof(*Rest.Replace(TEXT("x"), TEXT("")));
		if (Speed < 1.f || Speed > 10.f)
		{
			ChatReply(TEXT("Use !speed <1-10> or !speed off"));
			return true;
		}
		SetGameSpeed(Speed);
		SetGameSpeedActive(true);
		ChatReply(FString::Printf(TEXT("Game speed %gx"), Speed)); // joined client: Settings follows the server a moment later
		return true;
	}
	if (Cmd == TEXT("!day") || Cmd == TEXT("!night") || Cmd == TEXT("!time"))
	{
		float Hours = Cmd == TEXT("!day") ? 12.f : 0.f;
		if (Cmd == TEXT("!time"))
		{
			if (Rest.IsEmpty()) { ChatReply(TEXT("Use !time <0-23> or !time <hh:mm>")); return true; }
			FString H, M;
			if (Rest.Split(TEXT(":"), &H, &M)) Hours = FCString::Atof(*H) + FCString::Atof(*M) / 60.f;
			else Hours = FCString::Atof(*Rest);
			Hours = FMath::Fmod(FMath::Max(0.f, Hours), 24.f);
		}
		SetTimeOfDayHours(Hours);
		const int32 Minutes = FMath::RoundToInt(Hours * 60.f);
		ChatReply(FString::Printf(TEXT("Time set to %02d:%02d"), (Minutes / 60) % 24, Minutes % 60));
		return true;
	}
	return false;
}

