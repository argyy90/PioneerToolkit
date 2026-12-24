// Session statistics (2.0.1), see PTSessionStats.h.

#include "PTSessionStats.h"
#include "PTGameAccess.h"

#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "UObject/UnrealType.h"

#include "FGCharacterMovementComponent.h"
#include "FGCharacterPlayer.h"
#include "FGGameState.h"
#include "FGPlayerController.h"
#include "FGPlayerState.h"
#include "FGResourceSinkSubsystem.h"
#include "FGStatisticsSubsystem.h"
#include "Creature/FGCreature.h"
#include "ItemAmount.h"
#include "Resources/FGItemDescriptor.h"
#include "Resources/FGExtractableResourceInterface.h"
#include "Resources/FGResourceDescriptor.h"
#include "Buildables/FGBuildableManufacturer.h"
#include "Buildables/FGBuildableResourceExtractor.h"
#include "Buildables/FGBuildableResourceExtractorBase.h"
#include "FGRecipe.h"
#include <atomic>
#include "Misc/ScopeLock.h"
#include "UObject/SoftObjectPath.h"
#include "Patching/NativeHookManager.h"

#include "PTLog.h"
#include "PTRemoteCallObject.h"
#include "PTSafeFile.h"
#include "PTSubsystem.h"
#include "UI/SPTSessionStats.h"

namespace PTSessionStats
{
	namespace
	{
		// ---- the game's statistics. Their maps are private: read by name through reflection, with a type check,
		// so a game update that renames or changes one only hides that number (nothing crashes, nothing is logged
		// as an error: the error report popup would show up for it)
		using FBuiltMap = TMap<TSubclassOf<AActor>, FActorBuiltData>;
		using FKilledMap = TMap<TSubclassOf<AFGCreature>, int32>;
		using FPerPlayerItemsMap = TMap<TObjectPtr<AFGPlayerState>, FMappedItemAmount>;

		const FMapProperty* StatMap(const TCHAR* Name)
		{
			return FindFProperty<FMapProperty>(AFGStatisticsSubsystem::StaticClass(), Name);
		}

		template <typename TValueProp>
		const FMapProperty* ClassKeyedMap(const TCHAR* Name)
		{
			const FMapProperty* Prop = StatMap(Name);
			return Prop && Prop->KeyProp && Prop->KeyProp->IsA<FClassProperty>() && Prop->ValueProp && Prop->ValueProp->IsA<TValueProp>() ? Prop : nullptr;
		}

		/** the value struct is checked by name (FActorBuiltData is not exported by the game: no StaticStruct() for us) */
		const FMapProperty* StructValueMap(const TCHAR* Name, const TCHAR* StructName, bool bClassKey)
		{
			const FMapProperty* Prop = StatMap(Name);
			if (!Prop || !Prop->KeyProp || !Prop->ValueProp) return nullptr;
			if (bClassKey ? !Prop->KeyProp->IsA<FClassProperty>() : !Prop->KeyProp->IsA<FObjectPropertyBase>()) return nullptr;
			const FStructProperty* Value = CastField<FStructProperty>(Prop->ValueProp);
			return Value && Value->Struct && Value->Struct->GetFName() == FName(StructName) ? Prop : nullptr;
		}

		const FBuiltMap* GetBuilt(const AFGStatisticsSubsystem* Stats)
		{
			static const FMapProperty* Prop = StructValueMap(TEXT("mActorsBuiltCount"), TEXT("ActorBuiltData"), true);
			return Prop ? Prop->ContainerPtrToValuePtr<FBuiltMap>(Stats) : nullptr;
		}

		const FKilledMap* GetKilled(const AFGStatisticsSubsystem* Stats)
		{
			static const FMapProperty* Prop = ClassKeyedMap<FIntProperty>(TEXT("mCreaturesKilledCount"));
			return Prop ? Prop->ContainerPtrToValuePtr<FKilledMap>(Stats) : nullptr;
		}

		const FPerPlayerItemsMap* GetPerPlayerItems(const AFGStatisticsSubsystem* Stats, bool bCrafted)
		{
			static const FMapProperty* Crafted = StructValueMap(TEXT("mItemsManuallyCraftedCount"), TEXT("MappedItemAmount"), false);
			static const FMapProperty* PickedUp = StructValueMap(TEXT("mItemsPickedUp"), TEXT("MappedItemAmount"), false);
			const FMapProperty* Prop = bCrafted ? Crafted : PickedUp;
			return Prop ? Prop->ContainerPtrToValuePtr<FPerPlayerItemsMap>(Stats) : nullptr;
		}

		FPTStatCount MakeCount(const UClass* Class, int64 Count)
		{
			FPTStatCount Line;
			Line.Class = const_cast<UClass*>(Class);
			Line.Count = Count;
			return Line;
		}

		int64 SumFor(const FPerPlayerItemsMap* Map, const AFGPlayerState* Player)
		{
			int64 Sum = 0;
			if (!Map || !Player) return 0;
			for (const auto& Pair : *Map)
			{
				if (Pair.Key.Get() != Player) continue;
				for (const auto& Item : Pair.Value.ItemAmounts) Sum += FMath::Max(0, Item.Value);
			}
			return Sum;
		}

		int64 PlayerCount(const TMap<TObjectPtr<AFGPlayerState>, int64>& Map, const AFGPlayerState* Player)
		{
			if (!Player) return 0;
			for (const auto& Pair : Map) if (Pair.Key.Get() == Player) return Pair.Value;
			return 0;
		}

		int64 SinkPoints(UWorld* World)
		{
			const AFGResourceSinkSubsystem* Sink = AFGResourceSinkSubsystem::Get(World);
			return Sink ? Sink->GetNumTotalPoints(EResourceSinkTrack::RST_Default) + Sink->GetNumTotalPoints(EResourceSinkTrack::RST_Exploration) : 0;
		}

		// ---- production: counted by the toolkit. The game's own mItemsProduced / per-minute maps stay empty
		// (tested 20.12.2026: a constructor making concrete, nothing counted). Hook on Factory_ProductionCycleCompleted
		// (FPTGameAccess::InstallProductionHook). Factories tick on several threads: the counter is under a lock.
		FCriticalSection GProducedLock;
		std::atomic<bool> GEnabled{true}; // read on the factory threads
		bool bKeepDeaths = false;
		// fields read by reflection, not through the game's FORCEINLINE getters: those are compiled into our DLL with the
		// field offsets of our headers, which would read garbage after a game patch moves the field. Looked up on the game thread.
		const FObjectPropertyBase* GPropRecipe = nullptr;      // AFGBuildableManufacturer::mCurrentRecipe
		const FIntProperty* GPropItemsPerCycle = nullptr;      // AFGBuildableResourceExtractor::mItemsPerCycle
		const FObjectPropertyBase* GPropResource = nullptr;    // AFGBuildableResourceExtractorBase::mExtractableResource
		bool bPropsLooked = false;
		/** made since the world started (only where factories run: single player, host, server) */
		TMap<const UClass*, int64> GProduced;
		/** the counter every 10 s of game time, the last ~70 s (game thread): "per minute right now" */
		struct FProducedSnapshot
		{
			double Time = 0.0;
			TMap<const UClass*, int64> Counts;
		};
		TArray<FProducedSnapshot> GProducedHistory;
		TWeakObjectPtr<UWorld> GHistoryWorld;
		double GNextProducedSnapshot = 0.0;
		/** produced in this save before this session (Stats.json, by class path; single player / host) */
		TMap<FString, int64> GProducedAtLoad;

		void AddProduced(const UClass* Item, int64 Count)
		{
			if (!Item || Count <= 0) return;
			FScopeLock Lock(&GProducedLock);
			GProduced.FindOrAdd(Item) += Count;
		}

		TMap<const UClass*, int64> CopyProduced()
		{
			FScopeLock Lock(&GProducedLock);
			return GProduced;
		}

		/** whole save: before this session (file) + this session */
		void ReadProduced(TMap<const UClass*, int64>& Out)
		{
			Out = CopyProduced();
			for (const auto& Pair : GProducedAtLoad)
			{
				if (const UClass* Class = FSoftClassPath(Pair.Key).ResolveClass()) Out.FindOrAdd(Class) += Pair.Value;
			}
		}

		/** per item and game minute, from the counter now and the oldest snapshot of the last minute */
		void ReadPerMinute(UWorld* World, TArray<FPTStatCount>& Out);

		/** everything the game counts, read once (baseline and Build use the same reading) */
		struct FReading
		{
			bool bValid = false;
			TMap<const UClass*, int64> Produced;
			TMap<const UClass*, int64> Built;
			TArray<FPTStatCount> PerMinute;
			int64 Dismantled = 0;
			int64 MyBuilt = 0;
			int64 MyDismantled = 0;
			int64 SinkPoints = 0;
			int64 CreaturesKilled = 0;
			int64 Crafted = 0;
			int64 PickedUp = 0;
		};

		void Read(UWorld* World, const AFGPlayerState* Player, FReading& Out)
		{
			Out = FReading();
			if (!World) return;
			Out.SinkPoints = SinkPoints(World);
			ReadProduced(Out.Produced);
			ReadPerMinute(World, Out.PerMinute);
			AFGStatisticsSubsystem* Stats = AFGStatisticsSubsystem::Get(World);
			if (!Stats) return;
			Out.bValid = true;
			if (const FBuiltMap* Built = GetBuilt(Stats))
			{
				for (const auto& Pair : *Built)
				{
					if (!Pair.Key) continue;
					Out.Built.Add(Pair.Key.Get(), Pair.Value.Total);
					Out.Dismantled += Pair.Value.TotalDismantled;
					Out.MyBuilt += PlayerCount(Pair.Value.BuiltPerPlayer, Player);
					Out.MyDismantled += PlayerCount(Pair.Value.DismantledPerPlayer, Player);
				}
			}
			if (const FKilledMap* Killed = GetKilled(Stats))
			{
				for (const auto& Pair : *Killed) Out.CreaturesKilled += FMath::Max(0, Pair.Value);
			}
			Out.Crafted = SumFor(GetPerPlayerItems(Stats, true), Player);
			Out.PickedUp = SumFor(GetPerPlayerItems(Stats, false), Player);
		}

		void SortAndCut(TArray<FPTStatCount>& List)
		{
			List.Sort([](const FPTStatCount& A, const FPTStatCount& B) { return A.Count > B.Count; });
			if (List.Num() > MaxListEntries) List.SetNum(MaxListEntries);
		}

		void ReadPerMinute(UWorld* World, TArray<FPTStatCount>& Out)
		{
			Out.Reset();
			if (!World || World != GHistoryWorld.Get() || GProducedHistory.Num() == 0) return;
			const double Now = World->GetTimeSeconds();
			const FProducedSnapshot* Old = nullptr;
			for (const FProducedSnapshot& Snap : GProducedHistory)
			{
				if (Now - Snap.Time <= 61.0) { Old = &Snap; break; } // oldest one within the last minute
			}
			if (!Old || Now - Old->Time < 9.0) return; // too short to say anything yet
			const double Scale = 60.0 / (Now - Old->Time);
			for (const auto& Pair : CopyProduced())
			{
				const int64* Before = Old->Counts.Find(Pair.Key);
				const int64 Made = Pair.Value - (Before ? *Before : 0);
				if (Made > 0) Out.Add(MakeCount(Pair.Key, FMath::RoundToInt64(Made * Scale)));
			}
		}

		/** Map - Base (only what grew), sorted and cut */
		void DiffList(const TMap<const UClass*, int64>& Now, const TMap<const UClass*, int64>* Base, TArray<FPTStatCount>& Out)
		{
			Out.Reset();
			for (const auto& Pair : Now)
			{
				const int64* Before = Base ? Base->Find(Pair.Key) : nullptr;
				const int64 Count = Pair.Value - (Before ? *Before : 0);
				if (Count > 0) Out.Add(MakeCount(Pair.Key, Count));
			}
			SortAndCut(Out);
		}

		int64 Total(const TMap<const UClass*, int64>& Map)
		{
			int64 Sum = 0;
			for (const auto& Pair : Map) Sum += Pair.Value;
			return Sum;
		}

		// ---- this machine
		FBaseline GLocalBaseline;
		TWeakObjectPtr<UWorld> GWorld;
		FString GSaveKey;
		int32 GSessionDeaths = 0;
		int32 GSaveDeathsAtLoad = 0;
		double GSessionCm[NumMoveKinds] = { 0.0, 0.0, 0.0 };
		double GSaveCmAtLoad[NumMoveKinds] = { 0.0, 0.0, 0.0 };
		bool bIsClient = false;   // joined client: no production here, nothing of it in the file
		double GNextFileWrite = 0.0;
		bool bFileLocked = false; // the file was there but could not be read: not written over
		FVector GLastPos = FVector::ZeroVector;
		bool bHasLastPos = false;
		double GNextSample = 0.0;
		double GLastDeathTime = -100.0;
		FOnLocalDeath GOnLocalDeath;

		FPTStatsData GServerSession;
		FPTStatsData GServerSave;
		bool bHasServerStats = false;
		int32 GServerRevision = 0;

		const TCHAR* MoveKey(int32 Kind)
		{
			static const TCHAR* Keys[NumMoveKinds] = { TEXT("footM"), TEXT("airM"), TEXT("vehicleM") };
			return Keys[FMath::Clamp(Kind, 0, NumMoveKinds - 1)];
		}

		FString StatsFilePath()
		{
			return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("PioneerToolkit_Stats.json"));
		}

		/** the save's name (also on a joined client: the server's session name); one entry per save in the file */
		FString SaveKeyOf(UWorld* World)
		{
			const AFGGameState* GS = World ? World->GetGameState<AFGGameState>() : nullptr;
			FString Key = FPTGameAccess::GetSessionName(GS);
			Key.TrimStartAndEndInline();
			if (Key.IsEmpty()) Key = TEXT("(no name)");
			if (World && World->GetNetMode() == NM_Client) Key = TEXT("mp:") + Key; // joined: our own deaths there, not the host's
			return Key;
		}

		void LoadSaveTotals()
		{
			GSaveDeathsAtLoad = 0;
			for (double& Cm : GSaveCmAtLoad) Cm = 0.0;
			GProducedAtLoad.Reset();
			TSharedPtr<FJsonObject> Root;
			const PTSafeFile::EResult Loaded = PTSafeFile::LoadJsonObject(StatsFilePath(), Root);
			bFileLocked = Loaded == PTSafeFile::EResult::Unreadable;
			if (Loaded != PTSafeFile::EResult::Ok) return;
			const TSharedPtr<FJsonObject>* Saves = nullptr;
			const TSharedPtr<FJsonObject>* Entry = nullptr;
			if (!Root->TryGetObjectField(TEXT("saves"), Saves) || !Saves || !(*Saves)->TryGetObjectField(GSaveKey, Entry) || !Entry) return;
			double Value = 0.0;
			if ((*Entry)->TryGetNumberField(TEXT("deaths"), Value)) GSaveDeathsAtLoad = FMath::Max(0, (int32)Value);
			for (int32 Kind = 0; Kind < NumMoveKinds; ++Kind)
			{
				if ((*Entry)->TryGetNumberField(MoveKey(Kind), Value)) GSaveCmAtLoad[Kind] = FMath::Max(0.0, Value) * 100.0;
			}
			const TSharedPtr<FJsonObject>* Produced = nullptr;
			if (!bIsClient && (*Entry)->TryGetObjectField(TEXT("produced"), Produced) && Produced && Produced->IsValid())
			{
				for (const auto& Pair : (*Produced)->Values)
				{
					double Count = 0.0;
					if (Pair.Value.IsValid() && Pair.Value->TryGetNumber(Count) && Count > 0.0) GProducedAtLoad.Add(Pair.Key, (int64)Count);
				}
			}
		}

		void WriteSaveTotals()
		{
			if (GSaveKey.IsEmpty() || bFileLocked) return;
			// read again: another save's entries (and fields of later versions) stay as they are
			TSharedPtr<FJsonObject> Root;
			const PTSafeFile::EResult Loaded = PTSafeFile::LoadJsonObject(StatsFilePath(), Root);
			if (Loaded == PTSafeFile::EResult::Unreadable) return;
			if (Loaded != PTSafeFile::EResult::Ok || !Root.IsValid()) Root = MakeShared<FJsonObject>();
			Root->SetNumberField(TEXT("version"), 1);
			TSharedPtr<FJsonObject> Saves;
			const TSharedPtr<FJsonObject>* Existing = nullptr;
			if (Root->TryGetObjectField(TEXT("saves"), Existing) && Existing && Existing->IsValid()) Saves = *Existing;
			else Saves = MakeShared<FJsonObject>();
			TSharedPtr<FJsonObject> Entry;
			const TSharedPtr<FJsonObject>* OldEntry = nullptr;
			if (Saves->TryGetObjectField(GSaveKey, OldEntry) && OldEntry && OldEntry->IsValid()) Entry = *OldEntry;
			else Entry = MakeShared<FJsonObject>();
			Entry->SetNumberField(TEXT("deaths"), GetSaveDeaths());
			for (int32 Kind = 0; Kind < NumMoveKinds; ++Kind) Entry->SetNumberField(MoveKey(Kind), FMath::RoundToDouble(GetSaveMeters(Kind)));
			if (!bIsClient)
			{
				// produced items of the whole save: before this session + this session, by class path
				TMap<FString, int64> All = GProducedAtLoad;
				for (const auto& Pair : CopyProduced()) if (Pair.Key) All.FindOrAdd(Pair.Key->GetPathName()) += Pair.Value;
				TSharedRef<FJsonObject> Produced = MakeShared<FJsonObject>();
				for (const auto& Pair : All) Produced->SetNumberField(Pair.Key, (double)Pair.Value);
				Entry->SetObjectField(TEXT("produced"), Produced);
			}
			Saves->SetObjectField(GSaveKey, Entry);
			Root->SetObjectField(TEXT("saves"), Saves);
			FString Text;
			const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Text);
			FJsonSerializer::Serialize(Root.ToSharedRef(), Writer);
			PTSafeFile::SaveText(StatsFilePath(), Text, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		}

		/** 0 = on foot, 1 = in the air, 2 = vehicles / tubes / ziplines */
		int32 MoveKindOf(const APawn* Pawn)
		{
			const AFGCharacterPlayer* Player = Cast<AFGCharacterPlayer>(Pawn);
			if (!Player) return 2; // possessed vehicle or train
			const UCharacterMovementComponent* Move = Player->GetCharacterMovement();
			if (!Move) return 0;
			switch (Move->MovementMode)
			{
			case MOVE_Walking:
			case MOVE_NavWalking:
				return 0;
			case MOVE_Custom:
				if (Move->CustomMovementMode == (uint8)ECustomMovementMode::CMM_Ladder) return 0;
				if (Move->CustomMovementMode == (uint8)ECustomMovementMode::CMM_PipeHyper || Move->CustomMovementMode == (uint8)ECustomMovementMode::CMM_Zipline) return 2;
				return 1;
			default:
				return 1; // falling, flying (jetpack, hover pack, the toolkit's fly)
			}
		}
	}

	void TakeBaseline(UWorld* World, const AFGPlayerState* Player, FBaseline& Out)
	{
		FReading Now;
		Read(World, Player, Now);
		Out = FBaseline();
		Out.bSet = true;
		Out.bValid = Now.bValid;
		Out.Produced = MoveTemp(Now.Produced);
		Out.Built = MoveTemp(Now.Built);
		Out.Dismantled = Now.Dismantled;
		Out.MyBuilt = Now.MyBuilt;
		Out.MyDismantled = Now.MyDismantled;
		Out.SinkPoints = Now.SinkPoints;
		Out.CreaturesKilled = Now.CreaturesKilled;
		Out.Crafted = Now.Crafted;
		Out.PickedUp = Now.PickedUp;
	}

	void Build(UWorld* World, const AFGPlayerState* Player, const FBaseline& Base, FPTStatsData& OutSession, FPTStatsData& OutSave)
	{
		FReading Now;
		Read(World, Player, Now);
		OutSave = FPTStatsData();
		OutSave.bValid = Now.bValid;
		OutSave.Built = Total(Now.Built);
		OutSave.Dismantled = Now.Dismantled;
		OutSave.MyBuilt = Now.MyBuilt;
		OutSave.MyDismantled = Now.MyDismantled;
		OutSave.Produced = Total(Now.Produced);
		OutSave.SinkPoints = Now.SinkPoints;
		OutSave.CreaturesKilled = Now.CreaturesKilled;
		OutSave.Crafted = Now.Crafted;
		OutSave.PickedUp = Now.PickedUp;
		DiffList(Now.Produced, nullptr, OutSave.ProducedItems);
		DiffList(Now.Built, nullptr, OutSave.BuiltClasses);
		OutSave.PerMinute = Now.PerMinute;
		SortAndCut(OutSave.PerMinute);

		// this session: what grew since the baseline (a baseline that could not read the game counts as all zero)
		const bool bBase = Base.bSet && Base.bValid;
		OutSession = FPTStatsData();
		OutSession.bValid = Now.bValid;
		OutSession.Built = FMath::Max<int64>(0, OutSave.Built - (bBase ? Total(Base.Built) : OutSave.Built));
		OutSession.Dismantled = FMath::Max<int64>(0, Now.Dismantled - (bBase ? Base.Dismantled : Now.Dismantled));
		OutSession.MyBuilt = FMath::Max<int64>(0, Now.MyBuilt - (bBase ? Base.MyBuilt : Now.MyBuilt));
		OutSession.MyDismantled = FMath::Max<int64>(0, Now.MyDismantled - (bBase ? Base.MyDismantled : Now.MyDismantled));
		OutSession.Produced = FMath::Max<int64>(0, OutSave.Produced - (bBase ? Total(Base.Produced) : OutSave.Produced));
		OutSession.SinkPoints = FMath::Max<int64>(0, Now.SinkPoints - (Base.bSet ? Base.SinkPoints : Now.SinkPoints));
		OutSession.CreaturesKilled = FMath::Max<int64>(0, Now.CreaturesKilled - (bBase ? Base.CreaturesKilled : Now.CreaturesKilled));
		OutSession.Crafted = FMath::Max<int64>(0, Now.Crafted - (bBase ? Base.Crafted : Now.Crafted));
		OutSession.PickedUp = FMath::Max<int64>(0, Now.PickedUp - (bBase ? Base.PickedUp : Now.PickedUp));
		if (bBase)
		{
			DiffList(Now.Produced, &Base.Produced, OutSession.ProducedItems);
			DiffList(Now.Built, &Base.Built, OutSession.BuiltClasses);
		}
		OutSession.PerMinute = OutSave.PerMinute;
	}

	void OnWorldStarted(UWorld* World)
	{
		GWorld = World;
		GSaveKey = SaveKeyOf(World);
		bIsClient = World && World->GetNetMode() == NM_Client;
		ResetProduction();
		GSessionDeaths = 0;
		for (double& Cm : GSessionCm) Cm = 0.0;
		bHasLastPos = false;
		GNextSample = 0.0;
		GNextFileWrite = 0.0;
		bHasServerStats = false;
		GServerSession = FPTStatsData();
		GServerSave = FPTStatsData();
		LoadSaveTotals();
		GLocalBaseline = FBaseline();
		// the game's statistics only live where the world is owned (single player, host)
		if (World && World->GetNetMode() != NM_Client)
		{
			const APlayerController* PC = World->GetFirstPlayerController();
			TakeBaseline(World, PC ? PC->GetPlayerState<AFGPlayerState>() : nullptr, GLocalBaseline);
		}
		UE_LOG(LogPioneerToolkit, Display, TEXT("Session statistics: started (%s, game statistics %s)"), *GSaveKey,
			GLocalBaseline.bSet ? (GLocalBaseline.bValid ? TEXT("found") : TEXT("not found")) : TEXT("on the server"));
	}

	void OnWorldEnd(UWorld* World)
	{
		if (GSaveKey.IsEmpty()) return; // never started (dedicated server, main menu)
		if (IsEnabled() || bKeepDeaths) WriteSaveTotals();
		GWorld.Reset();
		GSaveKey.Reset();
	}

	void Tick(UWorld* World, APawn* Pawn)
	{
		const double Now = FPlatformTime::Seconds();
		if (Now < GNextSample) return;
		GNextSample = Now + 1.0;
		if (!IsEnabled()) { bHasLastPos = false; return; }
		TickProduction(World);
		// the save totals now and then too (a crash would lose them otherwise)
		if (GNextFileWrite == 0.0) GNextFileWrite = Now + 300.0;
		else if (Now >= GNextFileWrite)
		{
			GNextFileWrite = Now + 300.0;
			WriteSaveTotals();
		}
		if (!World || World->IsPaused() || !Pawn) { bHasLastPos = false; return; }
		const FVector Pos = Pawn->GetActorLocation();
		if (bHasLastPos)
		{
			const double Cm = FVector::Dist(Pos, GLastPos);
			// a jump of more than 500 m in a second is a teleport or a respawn, not a trip
			if (Cm > 1.0 && Cm < 50000.0) GSessionCm[MoveKindOf(Pawn)] += Cm;
		}
		GLastPos = Pos;
		bHasLastPos = true;
	}

	const FBaseline& LocalBaseline() { return GLocalBaseline; }

	void ResetProduction()
	{
		if (!bPropsLooked)
		{
			bPropsLooked = true;
			GPropRecipe = CastField<FClassProperty>(FindFProperty<FProperty>(AFGBuildableManufacturer::StaticClass(), TEXT("mCurrentRecipe")));
			GPropItemsPerCycle = CastField<FIntProperty>(FindFProperty<FProperty>(AFGBuildableResourceExtractor::StaticClass(), TEXT("mItemsPerCycle")));
			GPropResource = CastField<FObjectProperty>(FindFProperty<FProperty>(AFGBuildableResourceExtractorBase::StaticClass(), TEXT("mExtractableResource")));
			UE_LOG(LogPioneerToolkit, Display, TEXT("Session statistics: production fields recipe %s, items per cycle %s, resource %s"),
				GPropRecipe ? TEXT("ok") : TEXT("MISSING"), GPropItemsPerCycle ? TEXT("ok") : TEXT("MISSING"), GPropResource ? TEXT("ok") : TEXT("MISSING"));
		}
		{
			FScopeLock Lock(&GProducedLock);
			GProduced.Reset();
		}
		GProducedHistory.Reset();
		GHistoryWorld.Reset();
		GNextProducedSnapshot = 0.0;
	}

	void TickProduction(UWorld* World)
	{
		if (!World || World->GetNetMode() == NM_Client) return;
		const double Now = World->GetTimeSeconds();
		if (World != GHistoryWorld.Get())
		{
			GProducedHistory.Reset();
			GHistoryWorld = World;
			GNextProducedSnapshot = 0.0;
		}
		if (Now < GNextProducedSnapshot) return;
		GNextProducedSnapshot = Now + 10.0;
		FProducedSnapshot& Snap = GProducedHistory.AddDefaulted_GetRef();
		Snap.Time = Now;
		Snap.Counts = CopyProduced();
		while (GProducedHistory.Num() > 1 && Now - GProducedHistory[0].Time > 75.0) GProducedHistory.RemoveAt(0);
	}

	void SetEnabled(bool bOn)
	{
		const bool bWas = GEnabled.exchange(bOn);
		if (bWas == bOn) return;
		UE_LOG(LogPioneerToolkit, Display, TEXT("Session statistics: %s"), bOn ? TEXT("on") : TEXT("off"));
		if (!bOn && !GSaveKey.IsEmpty()) WriteSaveTotals(); // keep what was counted until now
		bHasLastPos = false;
		GProducedHistory.Reset(); // "per minute" starts fresh, no jump over the time it was off
		GNextProducedSnapshot = 0.0;
	}

	bool IsEnabled() { return GEnabled.load(std::memory_order_relaxed); }

	void SetKeepDeaths(bool bKeep) { bKeepDeaths = bKeep; }

	void OnProductionCycle(AFGBuildableFactory* Factory)
	{
		if (!IsEnabled()) return;
		static std::atomic<bool> bLoggedFirst{false};
		if (!bLoggedFirst.exchange(true) && Factory)
		{
			UE_LOG(LogPioneerToolkit, Display, TEXT("Session statistics: first production cycle seen (%s)"), *Factory->GetClass()->GetName());
		}
		// any factory thread: only reads of this building and the recipe's class default, then the locked counter
		// a field missing after a game patch: that kind is simply not counted (logged once in ResetProduction)
		if (const AFGBuildableManufacturer* Manufacturer = Cast<AFGBuildableManufacturer>(Factory))
		{
			if (!GPropRecipe) return;
			UClass* Recipe = Cast<UClass>(GPropRecipe->GetObjectPropertyValue_InContainer(Manufacturer));
			if (!Recipe || !Recipe->IsChildOf(UFGRecipe::StaticClass())) return;
			for (const FItemAmount& Product : UFGRecipe::GetProducts(Recipe)) AddProduced(Product.ItemClass.Get(), Product.Amount);
		}
		else if (const AFGBuildableResourceExtractor* Extractor = Cast<AFGBuildableResourceExtractor>(Factory))
		{
			// miners, oil pumps, water extractors, resource well extractors
			if (!GPropItemsPerCycle || !GPropResource) return;
			const IFGExtractableResourceInterface* Interface = Cast<IFGExtractableResourceInterface>(GPropResource->GetObjectPropertyValue_InContainer(Extractor));
			if (Interface) AddProduced(Interface->GetResourceClass().Get(), GPropItemsPerCycle->GetPropertyValue_InContainer(Extractor));
		}
	}

	int32 GetSessionDeaths() { return GSessionDeaths; }
	int32 GetSaveDeaths() { return GSaveDeathsAtLoad + GSessionDeaths; }
	double GetSessionMeters(int32 Kind) { return Kind >= 0 && Kind < NumMoveKinds ? GSessionCm[Kind] / 100.0 : 0.0; }
	double GetSaveMeters(int32 Kind) { return Kind >= 0 && Kind < NumMoveKinds ? (GSaveCmAtLoad[Kind] + GSessionCm[Kind]) / 100.0 : 0.0; }

	FOnLocalDeath& OnLocalDeath() { return GOnLocalDeath; }

	void InstallDeathHook()
	{
#if !WITH_EDITOR
		// before the game's own Died: the player is still possessed here (IsLocallyControlled). Runs on every machine
		// (clients get it through the replicated "is dead" of the health component), counted only for our own player.
		SUBSCRIBE_METHOD_VIRTUAL(AFGCharacterPlayer::Died, GetMutableDefault<AFGCharacterPlayer>(), [](auto& Scope, AFGCharacterPlayer* Self, AActor* DiedActor)
		{
			if (!Self || !Self->IsLocallyControlled() || !GWorld.IsValid() || Self->GetWorld() != GWorld.Get()) return;
			const double Now = FPlatformTime::Seconds();
			if (Now - GLastDeathTime < 2.0) return; // one death, even if the game tells it twice
			GLastDeathTime = Now;
			++GSessionDeaths;
			UE_LOG(LogPioneerToolkit, Display, TEXT("Session statistics: player died (%d this session, %d in this save)"), GSessionDeaths, GetSaveDeaths());
			if (IsEnabled() || bKeepDeaths) WriteSaveTotals(); // off: still counted for Iris, saved only if her counter is on
			GOnLocalDeath.Broadcast(GSessionDeaths, GetSaveDeaths());
		});
#endif
	}

	void ReceiveServerStats(const FPTStatsData& Session, const FPTStatsData& Save)
	{
		GServerSession = Session;
		GServerSave = Save;
		bHasServerStats = true;
		++GServerRevision;
	}

	bool HasServerStats() { return bHasServerStats; }
	const FPTStatsData& GetServerSession() { return GServerSession; }
	const FPTStatsData& GetServerSave() { return GServerSave; }
	int32 GetServerRevision() { return GServerRevision; }
}

// ---------------------------------------------------------------- APTSubsystem part: window, key, multiplayer

bool APTSubsystem::GetStatsOn() const { return Settings.bStats; }

void APTSubsystem::SetStatsOn(bool bOn)
{
	Settings.bStats = bOn;
	Settings.Save();
	PTSessionStats::SetEnabled(bOn);
	if (!bOn) CloseSessionStats();
}

void APTSubsystem::OpenSessionStats()
{
	if (!Settings.bStats || !SessionStats.IsValid() || SessionStats->IsOpen()) return;
	// from the key (menu closed): closing the window closes the menu again; from the menu: back to the menu
	bStatsClosesMenu = !bMenuOpen;
	if (!bMenuOpen) OpenMenu(); // the window lives on top of the (hidden) menu: cursor, keys
	if (!bMenuOpen) return;
	SessionStats->Open();
	if (MenuContainer.IsValid()) MenuContainer->SetVisibility(EVisibility::Collapsed);
	ApplyMenuInputMode(GetLocalPC()); // the window takes the keyboard (Esc, its key)
}

void APTSubsystem::CloseSessionStats()
{
	const bool bWasOpen = SessionStats.IsValid() && SessionStats->IsOpen();
	if (SessionStats.IsValid()) SessionStats->Close();
	if (MenuContainer.IsValid()) MenuContainer->SetVisibility(EVisibility::SelfHitTestInvisible);
	if (!bWasOpen) return;
	if (bStatsClosesMenu) CloseMenu();
	else if (bMenuOpen) ApplyMenuInputMode(GetLocalPC()); // keyboard back to the menu
}

bool APTSubsystem::IsSessionStatsOpen() const
{
	return SessionStats.IsValid() && SessionStats->IsOpen();
}

bool APTSubsystem::GetSessionStats(FPTStatsData& OutSession, FPTStatsData& OutSave, bool& bOutNoServerMod)
{
	bOutNoServerMod = false;
	if (!Settings.bStats) return false; // off: no popup line either
	if (IsJoinedClient())
	{
		// the game's statistics only live on the server: its last answer
		if (!GetServerRco()) { bOutNoServerMod = true; return false; }
		if (!PTSessionStats::HasServerStats()) return false;
		OutSession = PTSessionStats::GetServerSession();
		OutSave = PTSessionStats::GetServerSave();
		return OutSave.bValid;
	}
	const APlayerController* PC = GetLocalPC();
	PTSessionStats::Build(GetWorld(), PC ? PC->GetPlayerState<AFGPlayerState>() : nullptr, PTSessionStats::LocalBaseline(), OutSession, OutSave);
	return OutSave.bValid;
}

void APTSubsystem::RequestSessionStats()
{
	if (!Settings.bStats || !IsJoinedClient()) return;
	if (UPTRemoteCallObject* Rco = GetServerRco()) Rco->Server_RequestSessionStats(false);
}

void APTSubsystem::TickSessionStats()
{
	PTSessionStats::SetEnabled(Settings.bStats); // only does something when it changes (settings loaded, joined)
	PTSessionStats::SetKeepDeaths(Settings.bIrisDeaths && Settings.bIrisUnlocked && Settings.bIrisInGame);
	APlayerController* PC = GetLocalPC();
	PTSessionStats::Tick(GetWorld(), PC ? PC->GetPawn() : nullptr);
	if (!Settings.bStats) return;
	// joined client: the server notes where "this session" starts as soon as our bridge is there (= when we joined)
	if (!bStatsBaselineAsked && IsJoinedClient())
	{
		if (UPTRemoteCallObject* Rco = GetServerRco())
		{
			Rco->Server_RequestSessionStats(true);
			bStatsBaselineAsked = true;
		}
	}
}

// ---------------------------------------------------------------- UPTRemoteCallObject part: a joined client asks

void UPTRemoteCallObject::Server_RequestSessionStats_Implementation(bool bBaselineOnly)
{
	if (!CanUse()) return;
	AFGPlayerController* PC = GetOwnerPlayerController();
	const AFGPlayerState* PS = PC ? PC->GetPlayerState<AFGPlayerState>() : nullptr;
	UWorld* World = GetWorld();
	if (!World || !PS) return;
	if (!StatsBaseline.IsValid())
	{
		// the first request of this player (sent right after joining): "this session" starts here
		StatsBaseline = MakeShared<FPTStatsBaseline>();
		PTSessionStats::TakeBaseline(World, PS, *StatsBaseline);
	}
	if (bBaselineOnly) return;
	const double Now = FPlatformTime::Seconds();
	if (Now - LastStatsSentTime < 1.0) return; // at most once a second per player (the window asks every 3 s)
	LastStatsSentTime = Now;
	FPTStatsData Session;
	FPTStatsData Save;
	PTSessionStats::Build(World, PS, *StatsBaseline, Session, Save);
	Client_SessionStats(Session, Save);
}

void UPTRemoteCallObject::Client_SessionStats_Implementation(const FPTStatsData& Session, const FPTStatsData& Save)
{
	PTSessionStats::ReceiveServerStats(Session, Save);
}
