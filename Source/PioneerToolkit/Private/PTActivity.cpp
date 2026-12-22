// Admin activity log (2.0.1), see PTActivity.h. Window: UI/SPTActivityLog.
#include "PTActivity.h"
#include "PTCompat.h"
#include "PTGameAccess.h"
#include "PTActivityListener.h"
#include "PTLog.h"
#include "PTPermissions.h"
#include "PTRemoteCallObject.h"
#include "PTSubsystem.h"
#include "UI/SPTActivityLog.h"

#include "Buildables/FGBuildable.h"
#include "Equipment/FGBuildGunDismantle.h"
#include "FGCharacterPlayer.h"
#include "FGGameState.h"
#include "FGSchematic.h"
#include "FGSchematicManager.h"
#include "Resources/FGItemDescriptor.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Engine/World.h"
#include "Containers/Ticker.h"
#include "HAL/FileManager.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Dom/JsonObject.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "UObject/SoftObjectPath.h"
#include "Patching/NativeHookManager.h"

#define LOCTEXT_NAMESPACE "PioneerToolkit"

namespace
{
	constexpr double Act_PendingSeconds = 2.0;    // building in a row is summed up while it goes on
	constexpr double Act_FileWriteSeconds = 10.0;
	constexpr int64 Act_FileRotateBytes = 5 * 1024 * 1024; // then it becomes PioneerToolkit_Activity.old.log
	constexpr int64 Act_ReadBytesPerEntry = 512; // read back at world start: about this much of the end of the file per wanted entry
	constexpr double Act_ToolkitMaxSeconds = 10.0;
	constexpr int32 Act_ClientMaxEntries = 20000;

	// ---- server (host / dedicated server)
	TWeakObjectPtr<UWorld> Act_GActWorld;
	bool Act_GEnabled = true;
	bool Act_GBuild = true;
	int32 Act_GMax = 2000;
	TArray<FPTActivityEntry> Act_GEntries;
	int32 Act_GNextId = 1;
	int32 Act_GEpoch = 0;
	FString Act_GSession;
	bool Act_GDedicated = false;

	struct Act_FPending
	{
		FPTActivityEntry Entry;
		double LastTime = 0.0;
		double Since = 0.0;
		bool bReplace = false; // a value (game speed...): the last one counts; else the counts add up
	};
	TArray<Act_FPending> Act_GPending;

	struct Act_FJoinWait
	{
		TWeakObjectPtr<APlayerState> Player;
		double Since = 0.0;
		int64 Time = 0;
	};
	TArray<Act_FJoinWait> Act_GJoinWait;

	TArray<FString> Act_GFileLines;
	double Act_GLastFileWrite = 0.0;
	FTSTicker::FDelegateHandle Act_GTicker;
	/** rooted once, lives as long as the game (a static strong pointer would be released after the UObject system) */
	UPTActivityListener* Act_GListener = nullptr;
	TWeakObjectPtr<AFGGameState> Act_GBoundGameState;
	TWeakObjectPtr<AFGSchematicManager> Act_GBoundSchematics;
	TMap<TWeakObjectPtr<AActor>, double> Act_GLastDeath;
	FString Act_GAdminName;
	bool Act_GHooksInstalled = false;
	bool Act_GFirstBuildLogged = false;
	bool Act_GTestMode = false;

	// ---- joined client (server admin)
	TArray<FPTActivityEntry> Act_GClient;
	int32 Act_GClientEpoch = 0;

	int32 Act_GRevision = 0;

	FString Act_LogPath()
	{
		return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Logs"), TEXT("PioneerToolkit_Activity.log"));
	}

	FString Act_OldLogPath()
	{
		return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Logs"), TEXT("PioneerToolkit_Activity.old.log"));
	}

	bool Act_IsServerWorld(const UWorld* World)
	{
		return World && World->GetNetMode() != NM_Client;
	}

	/** recorded only while other players can be there: dedicated server, or a host with someone joined */
	bool Act_ShouldRecord(EPTActivity Type)
	{
		if (!PTActivity::IsRecording()) return false;
		if (Act_GTestMode || Act_GDedicated || Type == EPTActivity::Leave || Type == EPTActivity::Admin) return true;
		const UWorld* World = Act_GActWorld.Get();
		const AGameStateBase* GS = World ? World->GetGameState() : nullptr;
		return GS && GS->PlayerArray.Num() > 1;
	}

	bool Act_IsNumericTool(uint8 Code)
	{
		if (Code < EPTActivityTool::GlobalBase || Code >= EPTActivityTool::ActionBase) return false;
		switch ((EPTGlobal)(Code - EPTActivityTool::GlobalBase))
		{
		case EPTGlobal::GameSpeed:
		case EPTGlobal::Weather:
		case EPTGlobal::TimeOfDayHours:
		case EPTGlobal::HardDriveTime:
		case EPTGlobal::DepotUploadTier: return true;
		default: return false;
		}
	}

	FString Act_ToJsonLine(const FPTActivityEntry& E)
	{
		TSharedRef<FJsonObject> Obj = MakeShared<FJsonObject>();
		Obj->SetNumberField(TEXT("t"), (double)E.Time);
		Obj->SetStringField(TEXT("s"), Act_GSession);
		Obj->SetNumberField(TEXT("type"), E.Type);
		Obj->SetNumberField(TEXT("code"), E.Code);
		Obj->SetNumberField(TEXT("flag"), E.Flag);
		Obj->SetStringField(TEXT("who"), E.Who);
		Obj->SetStringField(TEXT("what"), E.What);
		Obj->SetNumberField(TEXT("n"), E.Count);
		// readable for server owners who open the file (the language of this machine)
		Obj->SetStringField(TEXT("text"), E.Who + TEXT(" ") + PTActivity::Describe(E).ToString());
		FString Out;
		TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out);
		FJsonSerializer::Serialize(Obj, Writer);
		return Out;
	}

	void Act_Commit(FPTActivityEntry Entry)
	{
		Entry.Id = Act_GNextId++;
		if (Entry.Time == 0) Entry.Time = FDateTime::UtcNow().ToUnixTimestamp();
		Act_GEntries.Add(Entry);
		if (Act_GEntries.Num() > Act_GMax)
		{
			// a tenth at once: the array is not moved for every new entry
			Act_GEntries.RemoveAt(0, FMath::Min(Act_GEntries.Num(), Act_GEntries.Num() - Act_GMax + Act_GMax / 10), EAllowShrinking::No);
		}
		++Act_GRevision;
		if (!Act_GTestMode) Act_GFileLines.Add(Act_ToJsonLine(Entry));
	}

	/** switched on / off or repeated quickly: one line for it (last state, or the sum), so the log can not be flooded */
	bool Act_IsMergedTool(uint8 Code, uint8 Flag, bool& bOutReplace)
	{
		if (Code >= EPTActivityTool::ActionBase) { bOutReplace = false; return true; } // give items, slots...: the amounts add up
		bOutReplace = true;
		if (Act_IsNumericTool(Code)) return true;
		const bool bSwitch = Code == EPTActivityTool::Fly || Code == EPTActivityTool::NoClip || Code == EPTActivityTool::Invincible || Code >= EPTActivityTool::FlagBase;
		return bSwitch && Flag != 0;
	}

	void Act_AddPending(const FPTActivityEntry& Entry, bool bReplace)
	{
		const double Now = FPlatformTime::Seconds();
		for (Act_FPending& P : Act_GPending)
		{
			if (P.Entry.Type != Entry.Type || P.Entry.Code != Entry.Code || P.Entry.Who != Entry.Who) continue;
			if (!bReplace && P.Entry.What != Entry.What) continue;
			if (bReplace) { P.Entry.What = Entry.What; P.Entry.Flag = Entry.Flag; }
			else P.Entry.Count += Entry.Count;
			P.LastTime = Now;
			return;
		}
		if (Act_GPending.Num() >= 64) { Act_Commit(Act_GPending[0].Entry); Act_GPending.RemoveAt(0); }
		Act_FPending& P = Act_GPending.AddDefaulted_GetRef();
		P.Entry = Entry;
		P.Entry.Time = FDateTime::UtcNow().ToUnixTimestamp();
		P.LastTime = Now;
		P.Since = Now;
		P.bReplace = bReplace;
	}

	void Act_CommitPending(bool bAll)
	{
		const double Now = FPlatformTime::Seconds();
		for (int32 i = 0; i < Act_GPending.Num();)
		{
			// a toolkit option that never rests is written every 10 s; building goes on until a pause
			const bool bLong = Act_GPending[i].Entry.Type == (uint8)EPTActivity::Toolkit && Now - Act_GPending[i].Since >= Act_ToolkitMaxSeconds;
			if (bAll || bLong || Now - Act_GPending[i].LastTime >= Act_PendingSeconds)
			{
				Act_Commit(Act_GPending[i].Entry);
				Act_GPending.RemoveAt(i);
			}
			else ++i;
		}
	}

	void Act_WriteFile()
	{
		Act_GLastFileWrite = FPlatformTime::Seconds();
		if (Act_GFileLines.Num() == 0) return;
		const FString Text = FString::Join(Act_GFileLines, TEXT("\n")) + TEXT("\n");
		Act_GFileLines.Reset();
		// checked with every write: a dedicated server can run for weeks
		IFileManager& Files = IFileManager::Get();
		if (Files.FileSize(*Act_LogPath()) > Act_FileRotateBytes) Files.Move(*Act_OldLogPath(), *Act_LogPath(), true);
		if (!FFileHelper::SaveStringToFile(Text, *Act_LogPath(), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append))
		{
			UE_LOG(LogPioneerToolkit, Warning, TEXT("Activity log: could not write %s"), *Act_LogPath());
		}
	}

	void Act_CommitJoins(bool bAll)
	{
		const double Now = FPlatformTime::Seconds();
		for (int32 i = 0; i < Act_GJoinWait.Num();)
		{
			APlayerState* PS = Act_GJoinWait[i].Player.Get();
			if (!PS) { Act_GJoinWait.RemoveAt(i); continue; }
			// the name can come a moment after the login (online name): wait for it, at most 10 s
			if (bAll || !PS->GetPlayerName().IsEmpty() || Now - Act_GJoinWait[i].Since > 10.0)
			{
				if (Act_ShouldRecord(EPTActivity::Join))
				{
					FPTActivityEntry E;
					E.Type = (uint8)EPTActivity::Join;
					E.Who = PTActivity::NameOf(PS);
					E.Time = Act_GJoinWait[i].Time;
					Act_Commit(E);
				}
				Act_GJoinWait.RemoveAt(i);
			}
			else ++i;
		}
	}

	bool Act_Tick(float)
	{
		if (!Act_GActWorld.IsValid()) return true;
		Act_CommitJoins(false);
		Act_CommitPending(false);
		if (FPlatformTime::Seconds() - Act_GLastFileWrite >= Act_FileWriteSeconds) Act_WriteFile();
		return true;
	}

	/** the lines in the last Budget bytes of a file (oldest first); Budget: what is left of it */
	void Act_ReadTail(const FString& Path, int64& Budget, TArray<FString>& OutLines)
	{
		const TUniquePtr<FArchive> File(IFileManager::Get().CreateFileReader(*Path, FILEREAD_Silent));
		if (!File) return;
		const int64 Size = File->TotalSize();
		const int64 Num = FMath::Min(Size, Budget);
		Budget -= Num;
		if (Num <= 0) return;
		TArray<uint8> Bytes;
		Bytes.SetNumUninitialized((int32)Num);
		File->Seek(Size - Num);
		File->Serialize(Bytes.GetData(), Num);
		if (File->IsError()) return;
		int32 Start = 0;
		if (Num < Size)
		{
			// started in the middle of a line: from the next one on
			Start = Bytes.IndexOfByKey((uint8)'\n') + 1;
			if (Start == 0) return;
		}
		const FUTF8ToTCHAR Text(reinterpret_cast<const ANSICHAR*>(Bytes.GetData() + Start), Bytes.Num() - Start);
		FString(FStringView(Text.Get(), Text.Length())).ParseIntoArrayLines(OutLines);
	}

	/** the last entries of this session from the file (a restarted dedicated server, a host that loaded the save again) */
	int32 Act_ReadBack()
	{
		// only the end of the file; right after a rotation the older part is in the .old file
		int64 Budget = Act_GMax * Act_ReadBytesPerEntry;
		TArray<FString> NewLines;
		Act_ReadTail(Act_LogPath(), Budget, NewLines);
		TArray<FString> Lines;
		if (Budget > 0) Act_ReadTail(Act_OldLogPath(), Budget, Lines);
		Lines.Append(MoveTemp(NewLines));
		TArray<FPTActivityEntry> Found;
		for (int32 i = Lines.Num() - 1; i >= 0 && Found.Num() < Act_GMax; --i)
		{
			TSharedPtr<FJsonObject> Obj;
			TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Lines[i]);
			if (!FJsonSerializer::Deserialize(Reader, Obj) || !Obj.IsValid()) continue;
			FString Session;
			if (!Obj->TryGetStringField(TEXT("s"), Session) || Session != Act_GSession) continue;
			FPTActivityEntry E;
			double Num = 0.0;
			if (Obj->TryGetNumberField(TEXT("t"), Num)) E.Time = (int64)Num;
			int32 Int = 0;
			if (Obj->TryGetNumberField(TEXT("type"), Int)) E.Type = (uint8)FMath::Clamp(Int, 0, 255);
			if (E.Type >= (uint8)EPTActivity::Count) continue;
			if (Obj->TryGetNumberField(TEXT("code"), Int)) E.Code = (uint8)FMath::Clamp(Int, 0, 255);
			if (Obj->TryGetNumberField(TEXT("flag"), Int)) E.Flag = (uint8)FMath::Clamp(Int, 0, 255);
			Obj->TryGetStringField(TEXT("who"), E.Who);
			Obj->TryGetStringField(TEXT("what"), E.What);
			Obj->TryGetNumberField(TEXT("n"), E.Count);
			Found.Add(E);
		}
		for (int32 i = Found.Num() - 1; i >= 0; --i)
		{
			Found[i].Id = Act_GNextId++;
			Act_GEntries.Add(Found[i]);
		}
		return Found.Num();
	}

	void Act_OnPostLogin(AGameModeBase* GameMode, APlayerController* NewPlayer)
	{
		if (!GameMode || GameMode->GetWorld() != Act_GActWorld.Get() || !NewPlayer || !NewPlayer->PlayerState) return;
		Act_FJoinWait& W = Act_GJoinWait.AddDefaulted_GetRef();
		W.Player = NewPlayer->PlayerState.Get();
		W.Since = FPlatformTime::Seconds();
		W.Time = FDateTime::UtcNow().ToUnixTimestamp();
	}

	void Act_OnLogout(AGameModeBase* GameMode, AController* Exiting)
	{
		if (!GameMode || GameMode->GetWorld() != Act_GActWorld.Get() || !Exiting) return;
		// left before the name came: no join line either
		for (int32 i = Act_GJoinWait.Num() - 1; i >= 0; --i) if (Act_GJoinWait[i].Player.Get() == Exiting->PlayerState.Get()) Act_GJoinWait.RemoveAt(i);
		PTActivity::Add(EPTActivity::Leave, PTActivity::NameOf(Exiting->PlayerState.Get()));
	}

	void Act_UnbindGame()
	{
		if (Act_GListener)
		{
			if (AFGGameState* GS = Act_GBoundGameState.Get()) GS->mOnActorsConstructedByPlayer.RemoveDynamic(Act_GListener, &UPTActivityListener::OnActorsConstructed);
			if (AFGSchematicManager* SM = Act_GBoundSchematics.Get()) SM->PurchasedSchematicInstigatorDelegate.RemoveDynamic(Act_GListener, &UPTActivityListener::OnSchematicPurchased);
		}
		Act_GBoundGameState.Reset();
		Act_GBoundSchematics.Reset();
	}

	FText Act_OnOff(uint8 Flag)
	{
		return Flag == 1 ? LOCTEXT("ActOn", "on") : (Flag == 2 ? LOCTEXT("ActOff", "off") : FText::GetEmpty());
	}

	FText Act_ToolName(uint8 Code)
	{
		if (Code >= EPTActivityTool::ActionBase)
		{
			switch ((EPTAction)(Code - EPTActivityTool::ActionBase))
			{
			case EPTAction::CompleteMilestone: return LOCTEXT("CompleteMilestone", "Complete milestone");
			case EPTAction::AllMilestones: return LOCTEXT("AllMilestones", "All milestones");
			case EPTAction::AllResearch: return LOCTEXT("AllResearch", "All MAM researches");
			case EPTAction::AllAlternates: return LOCTEXT("AllAlternates", "All alternate recipes");
			case EPTAction::AllAwesomeShop: return LOCTEXT("AllAwesome", "All AWESOME Shop");
			case EPTAction::BlueprintDesigners: return LOCTEXT("BlueprintDesigner", "Blueprint Designers");
			case EPTAction::UnlockSchematic: return LOCTEXT("GrpUnlock", "Unlock");
			case EPTAction::UnresearchSchematic: return LOCTEXT("AltUnresearch", "Unresearch");
			case EPTAction::UnlockResearchTree: return LOCTEXT("MamUnlockTree", "Unlock research tree");
			case EPTAction::GiveItem: return LOCTEXT("PermGiveItems", "Give items");
			case EPTAction::AddInventorySlots: return LOCTEXT("PermInventorySlots", "Add inventory slots");
			case EPTAction::ClearFillTrash: return LOCTEXT("ActStopFillTrash", "Stop all fill / trash");
			case EPTAction::ReloadBlueprints: return LOCTEXT("BpReloadLabel", "New blueprints from folder");
			case EPTAction::ClearInventory: return LOCTEXT("ActClearInv", "Clear inventory");
			case EPTAction::Heal: return LOCTEXT("Heal", "Heal me");
			default: break;
			}
		}
		else if (Code >= EPTActivityTool::GlobalBase)
		{
			switch ((EPTGlobal)(Code - EPTActivityTool::GlobalBase))
			{
			case EPTGlobal::NoCost: return LOCTEXT("NoCost", "No cost");
			case EPTGlobal::NoPower: return LOCTEXT("NoPower", "No power");
			case EPTGlobal::NoFuel: return LOCTEXT("NoFuel", "No fuel");
			case EPTGlobal::GameSpeedActive: return LOCTEXT("GameSpeedOn", "Speed up the game");
			case EPTGlobal::GameSpeed: return LOCTEXT("ActGameSpeed", "Game speed");
			case EPTGlobal::Weather: return LOCTEXT("GrpWeather", "Weather");
			case EPTGlobal::TimeOfDayPaused: return LOCTEXT("PauseTime", "Pause time of day");
			case EPTGlobal::TimeOfDayHours: return LOCTEXT("TimeOfDay", "Time of day");
			case EPTGlobal::NoResearchTime: return LOCTEXT("NoResearchTime", "No research time (MAM + HUB)");
			case EPTGlobal::HardDriveTime: return LOCTEXT("HddTime", "Hard drive research time");
			case EPTGlobal::SinkEverything: return LOCTEXT("SinkEverything", "Sink everything (AWESOME Sink)");
			case EPTGlobal::TrashEverything: return LOCTEXT("TrashEverything", "Trash everything (trash can destroys any item)");
			case EPTGlobal::BeltLengthUnlimited:
			case EPTGlobal::LengthType: return LOCTEXT("BeltUnlimited", "Unlimited length");
			case EPTGlobal::StubbyLifts: return LOCTEXT("StubbyLifts", "Stubby lifts");
			case EPTGlobal::DepotUploadFast:
			case EPTGlobal::DepotUploadTier: return LOCTEXT("PermDepotUpload", "Depot upload speed");
			case EPTGlobal::VehicleOption: return LOCTEXT("GrpVehicles", "Vehicles");
			case EPTGlobal::TrainStationsRun: return LOCTEXT("TrainStationsRun", "Train stations keep running");
			case EPTGlobal::AllNodesPurity: return LOCTEXT("PermAllNodes", "All nodes impure / normal / pure");
			case EPTGlobal::NodeUpgradeEnabled: return LOCTEXT("NodeUpgradeToggle", "Node Upgrade");
			case EPTGlobal::InfButtons: return LOCTEXT("PermFillTrash", "Fill / trash buttons");
			case EPTGlobal::UnlockButtons: return LOCTEXT("UnlockButtonsToggle", "Unlock buttons in MAM and HUB");
			default: break;
			}
		}
		else if (Code >= EPTActivityTool::FlagBase)
		{
			switch (Code - EPTActivityTool::FlagBase)
			{
			case 0: return LOCTEXT("NoFallDamage", "No fall damage");
			case 1: return LOCTEXT("NoRadiation", "No radiation");
			case 2: return LOCTEXT("OneHitKill", "One hit kill (creatures)");
			case 3: return LOCTEXT("NoAmmo", "No ammo");
			case 4:
			case 5: return LOCTEXT("Hoverpack", "Hoverpack");
			default: break;
			}
		}
		else
		{
			switch (Code)
			{
			case EPTActivityTool::Fly: return LOCTEXT("Fly", "Fly");
			case EPTActivityTool::NoClip: return LOCTEXT("NoClip", "No clip");
			case EPTActivityTool::Invincible: return LOCTEXT("Invincible", "Invincible");
			case EPTActivityTool::Teleport: return LOCTEXT("TabTeleport", "Teleport");
			case EPTActivityTool::TeleportToPlayer: return LOCTEXT("ActGoTo", "Teleport to a player");
			case EPTActivityTool::BringPlayer: return LOCTEXT("ActBring", "Bring a player");
			case EPTActivityTool::NodeUpgrade: return LOCTEXT("NodeUpgradeToggle", "Node Upgrade");
			case EPTActivityTool::MassUpgrade: return LOCTEXT("MassUpgradeTool", "Mass upgrade tool");
			case EPTActivityTool::FillTrash: return LOCTEXT("GrpFillTrash", "Fill / trash");
			default: break;
			}
		}
		return FText::Format(LOCTEXT("ActOption", "Option {0}"), FText::AsNumber(Code));
	}
}

// ---------------------------------------------------------------- recording (server)

void PTActivity::InstallHooks()
{
	if (Act_GHooksInstalled) return;
	Act_GHooksInstalled = true;
	FGameModeEvents::GameModePostLoginEvent.AddStatic(&Act_OnPostLogin);
	FGameModeEvents::GameModeLogoutEvent.AddStatic(&Act_OnLogout);
#if !WITH_EDITOR
	// deaths of every player: the server runs Died for each character (before the game's own: still possessed, name known)
	SUBSCRIBE_METHOD_VIRTUAL(AFGCharacterPlayer::Died, GetMutableDefault<AFGCharacterPlayer>(), [](auto& Scope, AFGCharacterPlayer* Self, AActor* DiedActor)
	{
		if (!Self || !Self->HasAuthority() || !Act_GActWorld.IsValid() || Self->GetWorld() != Act_GActWorld.Get()) return;
		const double Now = FPlatformTime::Seconds();
		double& Last = Act_GLastDeath.FindOrAdd(TWeakObjectPtr<AActor>(Self), -100.0);
		if (Now - Last < 2.0) return; // one death, even if the game tells it twice
		Last = Now;
		PTActivity::Add(EPTActivity::Death, PTActivity::NameOf(Self));
	});
#endif
}

void PTActivity::OnWorldStarted(UWorld* World)
{
	if (!Act_IsServerWorld(World)) return;
	if (Act_GActWorld.IsValid()) OnWorldEnd(Act_GActWorld.Get());
	Act_GActWorld = World;
	Act_GDedicated = World->GetNetMode() == NM_DedicatedServer;
	Act_GEntries.Reset();
	Act_GPending.Reset();
	Act_GJoinWait.Reset();
	Act_GFileLines.Reset();
	Act_GLastDeath.Reset();
	Act_GNextId = 1;
	Act_GEpoch = FMath::RandRange(1, MAX_int32 - 1);
	Act_GLastFileWrite = FPlatformTime::Seconds();
	Act_GFirstBuildLogged = false;
	AFGGameState* GS = World->GetGameState<AFGGameState>();
	Act_GSession = FPTGameAccess::GetSessionName(GS);
	if (Act_GSession.IsEmpty()) Act_GSession = World->GetMapName();
	const int32 ReadBackNum = Act_ReadBack();
	++Act_GRevision;

	if (!Act_GListener)
	{
		Act_GListener = NewObject<UPTActivityListener>();
		Act_GListener->AddToRoot();
	}
	if (GS && PTCompat::IsOn(EPTCompat::ActivityBuild))
	{
		GS->mOnActorsConstructedByPlayer.AddUniqueDynamic(Act_GListener, &UPTActivityListener::OnActorsConstructed);
		Act_GBoundGameState = GS;
	}
	if (AFGSchematicManager* SM = PTCompat::IsOn(EPTCompat::Unlocks) ? AFGSchematicManager::Get(World) : nullptr)
	{
		SM->PurchasedSchematicInstigatorDelegate.AddUniqueDynamic(Act_GListener, &UPTActivityListener::OnSchematicPurchased);
		Act_GBoundSchematics = SM;
	}
	if (!Act_GTicker.IsValid()) Act_GTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&Act_Tick), 1.f);
	UE_LOG(LogPioneerToolkit, Display, TEXT("Activity log: %s for session '%s' (%d entries read back, build events %s, game state %s)"),
		Act_GEnabled ? TEXT("recording") : TEXT("off"), *Act_GSession, ReadBackNum, Act_GBuild ? TEXT("on") : TEXT("off"), GS ? TEXT("bound") : TEXT("missing"));
}

void PTActivity::OnWorldEnd(UWorld* World)
{
	if (!World || World != Act_GActWorld.Get()) return;
	Act_CommitJoins(true);
	Act_CommitPending(true);
	Act_WriteFile();
	Act_UnbindGame();
	if (Act_GTicker.IsValid()) { FTSTicker::GetCoreTicker().RemoveTicker(Act_GTicker); Act_GTicker.Reset(); }
	Act_GActWorld.Reset();
	Act_GEntries.Reset();
	Act_GLastDeath.Reset();
	++Act_GRevision;
}

void PTActivity::Configure(bool bEnabled, bool bBuild, int32 MaxEntries)
{
	if (Act_GEnabled && !bEnabled) { Act_CommitJoins(true); Act_CommitPending(true); Act_WriteFile(); }
	Act_GEnabled = bEnabled;
	Act_GBuild = bBuild;
	Act_GMax = FMath::Clamp(MaxEntries, 100, 20000);
	if (!Act_GBuild)
	{
		Act_GPending.RemoveAll([](const Act_FPending& P) { return P.Entry.Type == (uint8)EPTActivity::Build || P.Entry.Type == (uint8)EPTActivity::Dismantle; });
	}
}

bool PTActivity::IsRecording()
{
	return Act_GEnabled && Act_GActWorld.IsValid();
}

void PTActivity::Add(EPTActivity Type, const FString& Who, int32 Code, int32 Flag, const FString& What, int32 Count)
{
	if (!Act_ShouldRecord(Type)) return;
	FPTActivityEntry E;
	E.Type = (uint8)Type;
	E.Code = (uint8)FMath::Clamp(Code, 0, 255);
	E.Flag = (uint8)FMath::Clamp(Flag, 0, 255);
	E.Who = Who.Left(64);
	E.What = What.Left(256);
	E.Count = Count;
	if (Type == EPTActivity::Build || Type == EPTActivity::Dismantle)
	{
		if (Act_GBuild && Count > 0) Act_AddPending(E, false);
		return;
	}
	bool bReplace = false;
	if (Type == EPTActivity::Toolkit && Act_IsMergedTool(E.Code, E.Flag, bReplace)) { Act_AddPending(E, bReplace); return; }
	Act_Commit(E);
}

FString PTActivity::NameOf(const APlayerState* Player)
{
	const FString Name = Player ? Player->GetPlayerName() : FString();
	return Name.IsEmpty() ? FString(TEXT("?")) : Name;
}

FString PTActivity::NameOf(const AActor* PlayerOrPawn)
{
	if (const APlayerState* PS = Cast<APlayerState>(PlayerOrPawn)) return NameOf(PS);
	if (const APawn* Pawn = Cast<APawn>(PlayerOrPawn)) return NameOf(Pawn->GetPlayerState());
	if (const AController* Controller = Cast<AController>(PlayerOrPawn)) return NameOf(Controller->PlayerState.Get());
	return NameOf((const APlayerState*)nullptr);
}

FString PTActivity::ClassText(const UClass* Class)
{
	return Class ? Class->GetPathName() : FString();
}

PTActivity::FScopedAdmin::FScopedAdmin(const FString& Name)
	: Previous(Act_GAdminName)
{
	Act_GAdminName = Name;
}

PTActivity::FScopedAdmin::~FScopedAdmin()
{
	Act_GAdminName = Previous;
}

void PTActivity::OnPermissionsChanged(uint64 OldDenied, uint64 NewDenied, const FString& HostName)
{
	const FString Who = Act_GAdminName.IsEmpty() ? HostName : Act_GAdminName;
	const uint64 Mask = (1ull << (uint8)EPTPerm::Count) - 1;
	const uint64 Changed = (OldDenied ^ NewDenied) & Mask;
	if (Changed == 0) return;
	if (FMath::CountBits(Changed) > 3)
	{
		// "Set all" (or a lot at once): one line
		const int32 Flag = (NewDenied & Changed) == 0 ? 1 : 2;
		Add(EPTActivity::Admin, Who, PTActivityCode::AdminAll, Flag);
		return;
	}
	for (uint8 Bit = 0; Bit < (uint8)EPTPerm::Count; ++Bit)
	{
		const uint64 B = 1ull << Bit;
		if (Changed & B) Add(EPTActivity::Admin, Who, Bit, (NewDenied & B) ? 2 : 1);
	}
}

void PTActivity::OnDismantle(const AActor* Instigator, const TArray<AActor*>& Actors, const TArray<FDismantleLightweightBundle>& Bundles)
{
	if (!Act_GBuild || !Instigator || Instigator->GetWorld() != Act_GActWorld.Get() || !Act_ShouldRecord(EPTActivity::Dismantle)) return;
	TMap<UClass*, int32> Counts;
	for (const AActor* Actor : Actors) if (IsValid(Actor)) ++Counts.FindOrAdd(Actor->GetClass());
	// lightweight buildings (foundations, walls...) come as class + instance numbers
	for (const FDismantleLightweightBundle& Bundle : Bundles)
	{
		if (UClass* Class = Bundle.BuildableClass.Get()) Counts.FindOrAdd(Class) += Bundle.RemovalIndices.Num();
	}
	const FString Who = NameOf(Instigator);
	for (const TPair<UClass*, int32>& Pair : Counts) if (Pair.Value > 0) Add(EPTActivity::Dismantle, Who, 0, 0, ClassText(Pair.Key), Pair.Value);
}

void PTActivity::AddGlobal(const FString& Who, uint8 Key, float Value)
{
	const int32 Code = EPTActivityTool::GlobalBase + Key;
	int32 Flag = 0;
	FString What;
	switch ((EPTGlobal)Key)
	{
	case EPTGlobal::GameSpeed: What = FString::Printf(TEXT("x%s"), *FString::SanitizeFloat(FMath::RoundToFloat(Value * 100.f) / 100.f)); break;
	case EPTGlobal::Weather:
	case EPTGlobal::DepotUploadTier: What = FString::FromInt(FMath::RoundToInt(Value)); break;
	case EPTGlobal::TimeOfDayHours:
	{
		const int32 Minutes = FMath::Clamp(FMath::RoundToInt(Value * 60.f), 0, 24 * 60 - 1);
		What = FString::Printf(TEXT("%02d:%02d"), Minutes / 60, Minutes % 60);
		break;
	}
	case EPTGlobal::HardDriveTime: What = Value < 0.f ? FString(TEXT("-")) : FString::Printf(TEXT("%s s"), *FString::SanitizeFloat(FMath::RoundToFloat(Value * 10.f) / 10.f)); break;
	case EPTGlobal::LengthType:
	case EPTGlobal::VehicleOption:
	case EPTGlobal::AllNodesPurity: Flag = (FMath::RoundToInt(Value) % 2) != 0 ? 1 : 2; break;
	default: Flag = Value > 0.5f ? 1 : 2; break;
	}
	Add(EPTActivity::Toolkit, Who, Code, Flag, What);
}

void PTActivity::AddAction(const FString& Who, uint8 Action, const UClass* Class, int32 Amount)
{
	const bool bAmount = (EPTAction)Action == EPTAction::GiveItem || (EPTAction)Action == EPTAction::AddInventorySlots;
	Add(EPTActivity::Toolkit, Who, EPTActivityTool::ActionBase + Action, 0, ClassText(Class), bAmount ? Amount : 0);
}

void PTActivity::GetAfter(int32 AfterId, int32 MaxNum, TArray<FPTActivityEntry>& Out, bool& bMore)
{
	Out.Reset();
	bMore = false;
	int32 Start = Act_GEntries.Num();
	while (Start > 0 && Act_GEntries[Start - 1].Id > AfterId) --Start;
	const int32 Num = FMath::Min(MaxNum, Act_GEntries.Num() - Start);
	Out.Append(Act_GEntries.GetData() + Start, Num);
	bMore = Start + Num < Act_GEntries.Num();
}

int32 PTActivity::GetEpoch()
{
	return Act_GEpoch;
}

// ---------------------------------------------------------------- what the window shows

void PTActivity::ReceiveFromServer(int32 Epoch, const TArray<FPTActivityEntry>& Entries)
{
	if (Epoch != Act_GClientEpoch)
	{
		Act_GClient.Reset();
		Act_GClientEpoch = Epoch;
	}
	const int32 LastId = GetClientLastId();
	for (const FPTActivityEntry& E : Entries) if (E.Id > LastId) Act_GClient.Add(E);
	if (Act_GClient.Num() > Act_ClientMaxEntries) Act_GClient.RemoveAt(0, Act_GClient.Num() - Act_ClientMaxEntries);
	++Act_GRevision;
}

const TArray<FPTActivityEntry>& PTActivity::GetShown()
{
	return Act_GActWorld.IsValid() ? Act_GEntries : Act_GClient;
}

int32 PTActivity::GetRevision()
{
	return Act_GRevision;
}

int32 PTActivity::GetClientLastId()
{
	return Act_GClient.Num() > 0 ? Act_GClient.Last().Id : 0;
}

int32 PTActivity::GetClientEpoch()
{
	return Act_GClientEpoch;
}

void PTActivity::ClearClient()
{
	Act_GClient.Reset();
	Act_GClientEpoch = 0;
	++Act_GRevision;
}

FText PTActivity::NameForPath(const FString& Path)
{
	if (!Path.StartsWith(TEXT("/"))) return FText::FromString(Path);
	if (UClass* Class = FSoftClassPath(Path).ResolveClass())
	{
		FText Name;
		if (Class->IsChildOf(AFGBuildable::StaticClass())) Name = FPTGameAccess::GetDisplayNameOf(Class->GetDefaultObject());
		else if (Class->IsChildOf(UFGItemDescriptor::StaticClass())) Name = UFGItemDescriptor::GetItemName(TSubclassOf<UFGItemDescriptor>(Class));
		else if (Class->IsChildOf(UFGSchematic::StaticClass())) Name = UFGSchematic::GetSchematicDisplayName(TSubclassOf<UFGSchematic>(Class));
		if (!Name.IsEmpty()) return Name;
	}
	// not loaded here (or no name): Build_ConveyorBeltMk1_C -> ConveyorBeltMk1
	FString Name = Path;
	int32 Dot = INDEX_NONE;
	if (Name.FindLastChar(TEXT('.'), Dot)) Name.RightChopInline(Dot + 1);
	Name.RemoveFromEnd(TEXT("_C"));
	for (const TCHAR* Prefix : { TEXT("Build_"), TEXT("Desc_"), TEXT("Schematic_"), TEXT("BP_"), TEXT("Research_") }) Name.RemoveFromStart(Prefix);
	Name.ReplaceInline(TEXT("_"), TEXT(" "));
	return FText::FromString(Name);
}

FText PTActivity::Describe(const FPTActivityEntry& E)
{
	const FText Name = E.What.IsEmpty() ? FText::GetEmpty() : NameForPath(E.What);
	switch ((EPTActivity)E.Type)
	{
	case EPTActivity::Join: return LOCTEXT("ActJoin", "joined the game");
	case EPTActivity::Leave: return LOCTEXT("ActLeave", "left the game");
	case EPTActivity::Death: return LOCTEXT("ActDeath", "died");
	case EPTActivity::Build: return FText::Format(LOCTEXT("ActBuild", "built {0}x {1}"), FText::AsNumber(E.Count), Name);
	case EPTActivity::Dismantle: return FText::Format(LOCTEXT("ActDismantle", "dismantled {0}x {1}"), FText::AsNumber(E.Count), Name);
	case EPTActivity::Purchase: return FText::Format(LOCTEXT("ActPurchase", "unlocked {0}"), Name);
	case EPTActivity::Denied:
	{
		const PTPerm::FInfo* Info = PTPerm::Find((EPTPerm)E.Code);
		return FText::Format(LOCTEXT("ActDenied", "tried to use {0} (turned off in the admin panel)"), Info ? Info->Label : Act_ToolName(E.Code));
	}
	case EPTActivity::Admin:
	{
		const FText Scope = E.Flag == 1 ? LOCTEXT("AdminScopeAll", "All") : LOCTEXT("AdminScopeMe", "Only me");
		if (E.Code == PTActivityCode::AdminAll) return FText::Format(LOCTEXT("ActAdminAll", "admin panel: set all to {0}"), Scope);
		const PTPerm::FInfo* Info = PTPerm::Find((EPTPerm)E.Code);
		return FText::Format(LOCTEXT("ActAdmin", "admin panel: {0} = {1}"), Info ? Info->Label : FText::AsNumber(E.Code), Scope);
	}
	case EPTActivity::Toolkit:
	{
		FText Value;
		if (E.Code == EPTActivityTool::FillTrash) Value = E.Flag == 1 ? LOCTEXT("ActFill", "fill") : (E.Flag == 2 ? LOCTEXT("ActTrash", "trash") : LOCTEXT("ActStop", "stop"));
		else if (E.Code == EPTActivityTool::NodeUpgrade) Value = E.Flag == 1 ? LOCTEXT("ActUp", "up") : LOCTEXT("ActDown", "down");
		else Value = Act_OnOff(E.Flag);
		FText Detail = Name;
		if (E.Count > 0) Detail = Name.IsEmpty() ? FText::AsNumber(E.Count) : FText::Format(LOCTEXT("ActCountName", "{0}x {1}"), FText::AsNumber(E.Count), Name);
		const FText Tool = Act_ToolName(E.Code);
		if (Value.IsEmpty() && Detail.IsEmpty()) return Tool;
		if (Value.IsEmpty()) return FText::Format(LOCTEXT("ActToolDetail", "{0}: {1}"), Tool, Detail);
		if (Detail.IsEmpty()) return FText::Format(LOCTEXT("ActToolDetail", "{0}: {1}"), Tool, Value);
		return FText::Format(LOCTEXT("ActToolValueDetail", "{0}: {1}, {2}"), Tool, Value, Detail);
	}
	default: return FText::GetEmpty();
	}
}

void PTActivity::AddTestEntries(int32 Num)
{
	if (!Act_GActWorld.IsValid()) return;
	TGuardValue<bool> Test(Act_GTestMode, true);
	const TCHAR* Names[] = { TEXT("Alex"), TEXT("Pioneer_42"), TEXT("Rosalie"), TEXT("Bob") };
	const TCHAR* Classes[] = { TEXT("/Game/FactoryGame/Buildable/Building/Foundation/Build_Foundation_8x4_01.Build_Foundation_8x4_01_C"),
		TEXT("/Game/FactoryGame/Buildable/Factory/ConveyorBeltMk1/Build_ConveyorBeltMk1.Build_ConveyorBeltMk1_C"),
		TEXT("/Game/FactoryGame/Buildable/Factory/ConstructorMk1/Build_ConstructorMk1.Build_ConstructorMk1_C") };
	auto Make = [](EPTActivity Type, uint8 Code, uint8 Flag, const FString& Who, const FString& What, int32 Count)
	{
		FPTActivityEntry E;
		E.Type = (uint8)Type;
		E.Code = Code;
		E.Flag = Flag;
		E.Who = Who;
		E.What = What;
		E.Count = Count;
		Act_Commit(E);
	};
	for (int32 i = 0; i < Num; ++i)
	{
		const FString Who = Names[FMath::RandRange(0, 3)];
		const FString Class = Classes[FMath::RandRange(0, 2)];
		switch (FMath::RandRange(0, 7))
		{
		case 0: Make(EPTActivity::Join, 0, 0, Who, FString(), 0); break;
		case 1: Make(EPTActivity::Death, 0, 0, Who, FString(), 0); break;
		case 2: Make(EPTActivity::Build, 0, 0, Who, Class, FMath::RandRange(1, 60)); break;
		case 3: Make(EPTActivity::Dismantle, 0, 0, Who, Class, FMath::RandRange(1, 10)); break;
		case 4: Make(EPTActivity::Toolkit, EPTActivityTool::Fly, (uint8)FMath::RandRange(1, 2), Who, FString(), 0); break;
		case 5: Make(EPTActivity::Toolkit, (uint8)(EPTActivityTool::GlobalBase + (uint8)EPTGlobal::GameSpeed), 0, Who, TEXT("x2.5"), 0); break;
		case 6: Make(EPTActivity::Denied, (uint8)EPTPerm::NoCost, 0, Who, FString(), 0); break;
		default: Make(EPTActivity::Leave, 0, 0, Who, FString(), 0); break;
		}
	}
	UE_LOG(LogPioneerToolkit, Display, TEXT("Activity log: %d test entries (not written to the file)"), Num);
}

// ---------------------------------------------------------------- game delegates

void UPTActivityListener::OnActorsConstructed(AFGCharacterPlayer* Player, TArray<AActor*> ConstructedActors)
{
	if (!Act_GFirstBuildLogged)
	{
		Act_GFirstBuildLogged = true;
		UE_LOG(LogPioneerToolkit, Display, TEXT("Activity log: first construction event (%d actors, first %s, player %s)"),
			ConstructedActors.Num(), ConstructedActors.Num() > 0 ? *GetNameSafe(ConstructedActors[0]) : TEXT("-"), *GetNameSafe(Player));
	}
	if (!Act_GBuild || !Act_ShouldRecord(EPTActivity::Build)) return;
	TMap<UClass*, int32> Counts;
	for (const AActor* Actor : ConstructedActors) if (Actor) ++Counts.FindOrAdd(Actor->GetClass());
	const FString Who = PTActivity::NameOf(Player);
	for (const TPair<UClass*, int32>& Pair : Counts) PTActivity::Add(EPTActivity::Build, Who, 0, 0, PTActivity::ClassText(Pair.Key), Pair.Value);
}

void UPTActivityListener::OnSchematicPurchased(TSubclassOf<UFGSchematic> Schematic, AFGCharacterPlayer* PurchaseInstigator)
{
	// without a player: unlocked by the game or the toolkit (the toolkit's own line says who)
	if (!Schematic || !PurchaseInstigator) return;
	PTActivity::Add(EPTActivity::Purchase, PTActivity::NameOf(PurchaseInstigator), 0, 0, PTActivity::ClassText(Schematic));
}

// ---------------------------------------------------------------- APTSubsystem part: window, request, settings

void APTSubsystem::OpenActivityLog()
{
	if (!ActivityLog.IsValid() || ActivityLog->IsOpen() || !bMenuOpen || !CanEditPermissions()) return;
	ActivityLog->Open();
}

void APTSubsystem::CloseActivityLog()
{
	if (ActivityLog.IsValid()) ActivityLog->Close();
}

bool APTSubsystem::IsActivityLogOpen() const
{
	return ActivityLog.IsValid() && ActivityLog->IsOpen();
}

void APTSubsystem::ActivityLogWantsMore()
{
	if (ActivityLog.IsValid()) ActivityLog->AskSoon();
}

bool APTSubsystem::RequestActivity()
{
	if (!IsJoinedClient()) return true; // host: the window reads the buffer
	UPTRemoteCallObject* Rco = GetServerRco();
	if (!Rco) return false;
	Rco->Server_RequestActivity(PTActivity::GetClientEpoch(), PTActivity::GetClientLastId());
	return true;
}

void APTSubsystem::SetActivityLogEnabled(bool bOn)
{
	if (IsJoinedClient() || Settings.bActivityLog == bOn) return;
	Settings.bActivityLog = bOn;
	Settings.Save();
	PTActivity::Configure(Settings.bActivityLog, Settings.bActivityLogBuild, Settings.ActivityLogMax);
}

void APTSubsystem::SetActivityLogBuild(bool bOn)
{
	if (IsJoinedClient() || Settings.bActivityLogBuild == bOn) return;
	Settings.bActivityLogBuild = bOn;
	Settings.Save();
	PTActivity::Configure(Settings.bActivityLog, Settings.bActivityLogBuild, Settings.ActivityLogMax);
}

// ---------------------------------------------------------------- UPTRemoteCallObject part: a server admin asks

bool UPTRemoteCallObject::Allowed(EPTPerm Perm)
{
	if (CanUse(Perm)) return true;
	// refused by the admin panel: one line per option and player every 10 s (held keys, sliders)
	const double Now = FPlatformTime::Seconds();
	double& Last = LastDeniedLog.FindOrAdd((uint8)Perm, -100.0);
	if (Now - Last >= 10.0)
	{
		Last = Now;
		PTActivity::Add(EPTActivity::Denied, ActivityName(), (uint8)Perm);
	}
	return false;
}

FString UPTRemoteCallObject::ActivityName()
{
	return PTActivity::NameOf(GetOwnerPlayerController());
}

void UPTRemoteCallObject::Server_RequestActivity_Implementation(int32 Epoch, int32 AfterId)
{
	if (!IsServerAdminPlayer()) return; // only the game's server admins on a dedicated server (the host reads it himself)
	const double Now = FPlatformTime::Seconds();
	if (Now - LastActivitySentTime < 0.25) return;
	LastActivitySentTime = Now;
	if (Epoch != PTActivity::GetEpoch()) AfterId = 0; // another recording (server restarted): everything again
	// a few parts per request; the window asks again soon while there is more
	constexpr int32 PartSize = 50;
	for (int32 Part = 0; Part < 4; ++Part)
	{
		TArray<FPTActivityEntry> Entries;
		bool bMore = false;
		PTActivity::GetAfter(AfterId, PartSize, Entries, bMore);
		const bool bLastPart = !bMore || Part == 3;
		if (Entries.Num() > 0 || Part == 0) Client_Activity(PTActivity::GetEpoch(), Entries, bMore && bLastPart);
		if (Entries.Num() > 0) AfterId = Entries.Last().Id;
		if (!bMore) break;
	}
}

void UPTRemoteCallObject::Client_Activity_Implementation(int32 Epoch, const TArray<FPTActivityEntry>& Entries, bool bMore)
{
	PTActivity::ReceiveFromServer(Epoch, Entries);
	if (bMore)
	{
		if (APTSubsystem* S = APTSubsystem::Get(this)) if (S->IsActivityLogOpen()) S->ActivityLogWantsMore();
	}
}

#undef LOCTEXT_NAMESPACE
