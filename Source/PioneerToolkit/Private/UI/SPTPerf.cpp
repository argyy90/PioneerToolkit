#include "UI/SPTPerf.h"

#include "Async/Async.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMemory.h"
#include "HAL/PlatformMisc.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Rendering/DrawElements.h"
#include "RenderCore.h"
#include "RenderTimer.h"
#include "RHI.h"
#include "UObject/UObjectGlobals.h"
#include "Widgets/SLeafWidget.h"

#include "PTLog.h"
#include "PTSubsystem.h"
#include "UI/PTStyle.h"

using namespace PTStyle;

// ---------------------------------------------------------------- measuring (PTPerf.h)

std::atomic<bool> PTPerf::GEnabled{ false };
std::atomic<bool> PTPerf::GResetRequested{ false };
std::atomic<uint64> PTPerf::GCycles[PTPerf::Count] = {};
std::atomic<uint32> PTPerf::GCalls[PTPerf::Count] = {};

namespace
{
#define PT_PERF_NAME(Id, Name, Cat, Top) TEXT(Name),
	const TCHAR* const GPerfNames[] = { PT_PERF_IDS(PT_PERF_NAME) };
#undef PT_PERF_NAME
#define PT_PERF_CAT(Id, Name, Cat, Top) PTPerf::Cat,
	const int32 GPerfCats[] = { PT_PERF_IDS(PT_PERF_CAT) };
#undef PT_PERF_CAT
#define PT_PERF_TOP(Id, Name, Cat, Top) Top,
	const bool GPerfTop[] = { PT_PERF_IDS(PT_PERF_TOP) };
#undef PT_PERF_TOP

	// engine events, game thread only
	double GGcStart = 0.0;
	PTPerf::FEngineEvents GEvents;
}

const TCHAR* PTPerf::GetName(int32 Id) { return GPerfNames[Id]; }
int32 PTPerf::GetCategory(int32 Id) { return GPerfCats[Id]; }
bool PTPerf::IsTop(int32 Id) { return GPerfTop[Id]; }

void PTPerf::InstallEngineWatch()
{
	static bool bInstalled = false;
	if (bInstalled) return;
	bInstalled = true;
	FCoreUObjectDelegates::GetPreGarbageCollectDelegate().AddLambda([]() { GGcStart = FPlatformTime::Seconds(); });
	FCoreUObjectDelegates::GetPostGarbageCollect().AddLambda([]()
	{
		if (GGcStart <= 0.0) return;
		GEvents.GcMs += (float)((FPlatformTime::Seconds() - GGcStart) * 1000.0);
		++GEvents.GcCount;
		GGcStart = 0.0;
	});
	FWorldDelegates::LevelAddedToWorld.AddLambda([](ULevel*, UWorld*) { ++GEvents.LevelsAdded; });
	FWorldDelegates::LevelRemovedFromWorld.AddLambda([](ULevel*, UWorld*) { ++GEvents.LevelsRemoved; });
}

PTPerf::FEngineEvents PTPerf::TakeEngineEvents()
{
	const FEngineEvents E = GEvents;
	GEvents = FEngineEvents();
	return E;
}

namespace
{
	constexpr float PanelW = 320.f;
	constexpr float PanelH = 196.f;
	constexpr float GraphX = 8.f;
	constexpr float GraphY = 30.f;
	constexpr float GraphW = 304.f;
	constexpr float GraphH = 76.f;
	constexpr int32 GraphSamples = 304;
	constexpr int32 HistorySamples = 600;
	const FLinearColor SpikeColor(0.95f, 0.25f, 0.2f);
	const FLinearColor SlowColor(1.f, 0.6f, 0.15f);
	const FLinearColor ModColor(1.f, 0.35f, 0.75f);
	const FLinearColor GoodColor(0.35f, 0.85f, 0.4f);
	const FLinearColor RegularColor(0.6f, 0.6f, 0.65f);
	constexpr float SpikeMinMs = 40.f;

	/** the panel: everything painted in one widget (cheap, nothing to lay out) */
	class SPTPerfPanel : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SPTPerfPanel) {}
		SLATE_END_ARGS()

		void Construct(const FArguments&, TSharedRef<SPTPerfBar::FData> InData, TFunction<FLinearColor()> InAccent)
		{
			Data = InData;
			Accent = MoveTemp(InAccent);
		}

		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(PanelW, PanelH); }
		virtual bool ComputeVolatility() const override { return true; }

		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& MyCullingRect,
			FSlateWindowElementList& Out, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override
		{
			const FSlateBrush* Brush = White();
			const FLinearColor AccentColor = Accent ? Accent() : FLinearColor(0.f, 0.8f, 0.9f);
			auto Box = [&](float X, float Y, float W, float H, const FLinearColor& C, int32 Layer)
			{
				FSlateDrawElement::MakeBox(Out, Layer, G.ToPaintGeometry(FVector2f(W, H), FSlateLayoutTransform(FVector2f(X, Y))), Brush, ESlateDrawEffect::None, C);
			};
			auto Text = [&](float X, float Y, const FString& S, const FSlateFontInfo& F, const FLinearColor& C, int32 Layer)
			{
				FSlateDrawElement::MakeText(Out, Layer, G.ToPaintGeometry(FVector2f(PanelW - X, 20.f), FSlateLayoutTransform(FVector2f(X, Y))), S, F, ESlateDrawEffect::None, C);
			};

			// frame like the menu cards
			Box(0.f, 0.f, PanelW, PanelH, Fixed::WindowOutline, LayerId);
			Box(1.f, 1.f, PanelW - 2.f, PanelH - 2.f, Fixed::GroupBg, LayerId + 1);
			Box(1.f, 1.f, PanelW - 2.f, 2.f, AccentColor, LayerId + 2);

			Text(GraphX, 8.f, TEXT("Performance"), Font(10, true), Fixed::TextTitle, LayerId + 2);
			Text(PanelW - 82.f, 6.f, Data->FpsText, Font(12, true), AccentColor, LayerId + 2);

			// graph
			Box(GraphX, GraphY, GraphW, GraphH, Fixed::ControlBg, LayerId + 2);
			const float Max = FMath::Max(Data->GraphMax, 1.f);
			const int32 N = FMath::Min(Data->FrameMs.Num(), GraphSamples);
			const int32 First = Data->FrameMs.Num() - N;
			for (int32 i = 0; i < N; ++i)
			{
				const float Ms = Data->FrameMs[First + i];
				const float H = FMath::Clamp(Ms / Max, 0.f, 1.f) * GraphH;
				const float X = GraphX + GraphW - N + i;
				const uint8 Kind = Data->Spike[First + i];
				const FLinearColor C = Kind == 1 ? SpikeColor : Kind == 2 ? RegularColor : Ms > 34.f ? SlowColor : AccentColor.CopyWithNewOpacity(0.8f);
				Box(X, GraphY + GraphH - H, 1.f, H, C, LayerId + 3);
				const float ModH = FMath::Clamp(Data->ModMs[First + i] / Max, 0.f, 1.f) * GraphH;
				if (ModH > 0.f) Box(X, GraphY + GraphH - ModH, 1.f, ModH, ModColor, LayerId + 4);
			}
			// 60 / 30 fps lines
			const struct { float Ms; const TCHAR* Label; } Refs[] = { { 1000.f / 60.f, TEXT("60") }, { 1000.f / 30.f, TEXT("30") } };
			for (const auto& R : Refs)
			{
				if (R.Ms >= Max) continue;
				const float Y = GraphY + GraphH - R.Ms / Max * GraphH;
				Box(GraphX, Y, GraphW, 1.f, FLinearColor(1.f, 1.f, 1.f, 0.18f), LayerId + 5);
				Text(GraphX + 3.f, Y - 12.f, R.Label, Font(7, true), FLinearColor(1.f, 1.f, 1.f, 0.45f), LayerId + 5);
			}
			Text(GraphX + GraphW - 44.f, GraphY + 2.f, FString::Printf(TEXT("%.0f ms"), Max), Font(7, true), FLinearColor(1.f, 1.f, 1.f, 0.45f), LayerId + 5);

			// numbers
			for (int32 i = 0; i < 5; ++i)
			{
				Text(GraphX, GraphY + GraphH + 8.f + i * 16.f, Data->Lines[i], Font(9), Data->LineColors[i], LayerId + 2);
			}
			return LayerId + 6;
		}

	private:
		TSharedPtr<SPTPerfBar::FData> Data;
		TFunction<FLinearColor()> Accent;
	};
}

// ---------------------------------------------------------------- panel

SPTPerfBar::~SPTPerfBar()
{
	if (!PendingSpike.IsEmpty()) { LogLine(PendingSpike); PendingSpike.Reset(); }
	if (bLogStarted) LogLine(TEXT("--- end (left the game) ---"));
	FlushLog();
}

void SPTPerfBar::Construct(const FArguments& InArgs)
{
	FBarSettings B;
	B.Pos = &FPTSettings::PerfBarPos;
	B.Visible = &FPTSettings::bPerfBarOn;
	B.Locked = &FPTSettings::bPerfBarLocked;
	// no Vertical: the performance panel has one layout
	ConstructBar(InArgs._Subsystem, B);
	for (FLinearColor& C : Data->LineColors) C = Fixed::TextNormal;
	PTPerf::InstallEngineWatch();
}

float SPTPerfBar::GripLength() const
{
	return PanelH;
}

void SPTPerfBar::BuildEntries(TFunctionRef<void(const TSharedRef<SWidget>&)> Add)
{
	Add(SNew(SPTPerfPanel, Data, [this]() { return GetAccent(); }));
}

void SPTPerfBar::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SPTFloatingBar::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	const FPTSettings* Set = GetSet();
	const bool bOn = Set && Set->bPerfBarOn;
	if (bOn)
	{
		PTPerf::FScope PerfScope(PTPerf::PerfGraph);
		Sample();
	}
	else if (bWasOn)
	{
		LogLine(FString::Printf(TEXT("%s --- graph turned off ---"), *TimeStamp(FPlatformTime::Seconds())));
		FlushLog();
	}
	bWasOn = bOn;
}

void SPTPerfBar::ResetStats()
{
	Data->FrameMs.Reset();
	Data->ModMs.Reset();
	Data->Spike.Reset();
	Data->Spikes.Reset();
	Data->RegularSpikes.Reset();
	AllSpikeTimes.Reset();
	SumFrame = SumGame = SumDraw = SumGpu = 0.0;
	for (double& M : SumMod) M = 0.0;
	SumCount = 0;
	RecentFrames.Reset();
	for (int32 i = 0; i < PTPerf::Count; ++i) { PTPerf::GCycles[i].exchange(0); PTPerf::GCalls[i].exchange(0); }
	PTPerf::TakeEngineEvents();
}

FString SPTPerfBar::TimeStamp(double Now) const
{
	const FDateTime T = FDateTime::Now();
	return FString::Printf(TEXT("[%02d:%02d:%02d.%03d | +%.1f s]"), T.GetHour(), T.GetMinute(), T.GetSecond(), T.GetMillisecond(), Now - LogStartTime);
}

FString SPTPerfBar::FeatureList() const
{
	const FPTSettings* Set = GetSet();
	const APTSubsystem* S = Subsystem.Get();
	if (!Set) return FString();
	TArray<FString> On;
	auto Check = [&On](bool b, const TCHAR* Name) { if (b) On.Add(Name); };
	Check(Set->bFlyEnabled, TEXT("fly"));
	Check(Set->bNoClip, TEXT("no clip"));
	Check(Set->bGod, TEXT("invincible"));
	Check(Set->bNoFallDamage, TEXT("no fall damage"));
	Check(Set->bNoRadiation, TEXT("no radiation"));
	Check(Set->bOneHitKill, TEXT("one hit kill"));
	Check(Set->bNoAmmo, TEXT("no ammo"));
	Check(Set->bShowEnemyHealth, TEXT("enemy health bars"));
	Check(Set->bShowFriendlyHealth, TEXT("passive health bars"));
	Check(Set->bNoCost, TEXT("no cost"));
	Check(Set->bNoPower, TEXT("no power"));
	Check(Set->bNoFuel, TEXT("no fuel"));
	Check(Set->bSinkEverything, TEXT("sink everything"));
	Check(Set->bTrainStationsRun, TEXT("train stations keep running"));
	Check(Set->bTrashEverything, TEXT("trash everything"));
	Check(Set->bBeltLengthUnlimited, TEXT("unlimited length"));
	Check(Set->AllNodesPurity == 0, TEXT("all nodes impure"));
	Check(Set->AllNodesPurity == 1, TEXT("all nodes normal"));
	Check(Set->AllNodesPurity == 2, TEXT("all nodes pure"));
	Check(Set->bInfButtons, TEXT("fill/trash buttons"));
	Check(Set->bNoResearchTime, TEXT("no research time"));
	Check(Set->bShowResourcesOnMap, TEXT("resources on map"));
	Check(Set->bShowCollectibles, TEXT("collectibles on map"));
	Check(Set->bNoFog, TEXT("no fog"));
	Check(Set->ForcedWeather > 0, TEXT("forced weather"));
	Check(Set->bTimeOfDayPaused, TEXT("time paused"));
	Check(S && S->IsGameSpeedActive(), *FString::Printf(TEXT("game speed %.1fx"), Set->GameSpeed));
	Check(Set->bOwnChat, TEXT("own chat"));
	Check(Set->bShowFps, TEXT("fps"));
	Check(Set->bShowTimeBar, TEXT("time bar"));
	Check(Set->bFavBarVisible || Set->bFlyBarVisible || Set->bTpBarVisible, TEXT("on-screen bars"));
	return On.Num() > 0 ? FString::Join(On, TEXT(", ")) : FString(TEXT("none"));
}

float SPTPerfBar::FindRhythm(double Now, float FrameMs) const
{
	// regular: two earlier spikes of about the same size at Now - P and Now - 2P (same spacing, small tolerance).
	// Size matters: a big one-off (e.g. opening the map) between regular small ones is not "regular".
	constexpr double Tolerance = 0.06;
	auto Similar = [FrameMs](float Ms) { return Ms > FrameMs * 0.6f && Ms < FrameMs * 1.67f; };
	for (int32 i = AllSpikeTimes.Num() - 1; i >= 0; --i)
	{
		const TPair<double, float>& One = AllSpikeTimes[i];
		const double Period = Now - One.Key;
		if (Period < 0.8) continue;
		if (Period > 6.0) break;
		if (!Similar(One.Value)) continue;
		const double Want = Now - Period * 2.0;
		for (const TPair<double, float>& Two : AllSpikeTimes)
		{
			if (FMath::Abs(Two.Key - Want) <= Tolerance && Similar(Two.Value)) return static_cast<float>(Period);
		}
	}
	return 0.f;
}

void SPTPerfBar::LogLine(const FString& Line)
{
	LogBuffer += Line;
	LogBuffer += LINE_TERMINATOR;
}

namespace
{
	// one writer at a time, so the lines stay in order
	FCriticalSection GPerfLogFileLock;
}

void SPTPerfBar::FlushLog()
{
	if (LogBuffer.IsEmpty()) return;
	// written on a worker thread: opening / closing the file (and the virus scanner checking it) used to hold
	// the frame back every 2 s, which showed up as a regular spike in the graph itself
	FString Text = MoveTemp(LogBuffer);
	LogBuffer.Reset();
	FString Path = FPaths::ProjectLogDir() / TEXT("PioneerToolkit_Perf.log");
	Async(EAsyncExecution::ThreadPool, [Text = MoveTemp(Text), Path = MoveTemp(Path)]()
	{
		FScopeLock Lock(&GPerfLogFileLock);
		FFileHelper::SaveStringToFile(Text, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
	});
}

void SPTPerfBar::StartLog()
{
	const double Now = FPlatformTime::Seconds();
	if (!bLogStarted)
	{
		bLogStarted = true;
		LogStartTime = Now;
		// new file for every game session (the last one is kept as _prev)
		const FString Path = FPaths::ProjectLogDir() / TEXT("PioneerToolkit_Perf.log");
		const FString Prev = FPaths::ProjectLogDir() / TEXT("PioneerToolkit_Perf_prev.log");
		IFileManager::Get().Delete(*Prev, false, true, true);
		IFileManager::Get().Move(*Prev, *Path, true, true, false, true);

		const APTSubsystem* S = Subsystem.Get();
		const UWorld* World = S ? S->GetWorld() : nullptr;
		FVector2D ViewSize = FVector2D::ZeroVector;
		if (World && World->GetGameViewport()) World->GetGameViewport()->GetViewportSize(ViewSize);
		const FPlatformMemoryStats Mem = FPlatformMemory::GetStats();
		LogLine(FString::Printf(TEXT("Pioneer Toolkit performance log, started %s"), *FDateTime::Now().ToString(TEXT("%Y-%m-%d %H:%M:%S"))));
		LogLine(FString::Printf(TEXT("Map %s, viewport %.0fx%.0f, CPU %s (%d threads), GPU %s, RAM %.0f GB"),
			World ? *World->GetMapName() : TEXT("?"), ViewSize.X, ViewSize.Y, *FPlatformMisc::GetCPUBrand().TrimStartAndEnd(),
			FPlatformMisc::NumberOfCoresIncludingHyperthreads(), *GRHIAdapterName, Mem.TotalPhysical / (1024.0 * 1024.0 * 1024.0)));
		LogLine(TEXT("Spike = a frame longer than 40 ms (and longer than 2x the median of the last ~120 frames)."));
		LogLine(TEXT("Regular spike = a spike in a fixed rhythm with two earlier ones of similar size (e.g. every 2 s from the game itself): grey in the graph, not counted."));
		LogLine(TEXT("game / draw / gpu = game thread, render thread, graphics card (ms). toolkit = time of this mod in that frame (hooks summed over all threads)."));
		LogLine(TEXT("GC = garbage collection of the engine, levels = streamed world parts, async = packages still loading."));
		LogLine(FString());
	}
	else
	{
		LogLine(FString::Printf(TEXT("%s --- graph turned on again ---"), *TimeStamp(Now)));
	}
	LastFeatures = FeatureList();
	LogLine(FString::Printf(TEXT("%s Features on: %s"), *TimeStamp(Now), *LastFeatures));
	NextSummaryTime = Now + 10.0;
	NextFeatureCheck = Now + 2.0;
	NextFlushTime = Now + 2.0;
	FlushLog();
}

void SPTPerfBar::Sample()
{
	const double Now = FPlatformTime::Seconds();
	if (Now - LastSampleTime < 0.0002) return; // once per frame
	LastSampleTime = Now;
	if (!bWasOn) { ResetStats(); StartLog(); }
	if (PTPerf::GResetRequested.exchange(false))
	{
		ResetStats();
		LogLine(FString::Printf(TEXT("%s --- statistics reset ---"), *TimeStamp(Now)));
	}

	const float FrameMs = (float)(FApp::GetDeltaTime() * 1000.0);
	float IdMs[PTPerf::Count];
	uint32 IdCalls[PTPerf::Count];
	float Cat[PTPerf::CatCount] = { 0.f, 0.f, 0.f };
	for (int32 i = 0; i < PTPerf::Count; ++i)
	{
		IdMs[i] = (float)FPlatformTime::ToMilliseconds64(PTPerf::GCycles[i].exchange(0, std::memory_order_relaxed));
		IdCalls[i] = PTPerf::GCalls[i].exchange(0, std::memory_order_relaxed);
		if (PTPerf::IsTop(i)) Cat[PTPerf::GetCategory(i)] += IdMs[i];
	}
	const float ModTotal = Cat[0] + Cat[1] + Cat[2];
	const float GameMs = FPlatformTime::ToMilliseconds(GGameThreadTime);
	const float DrawMs = FPlatformTime::ToMilliseconds(GRenderThreadTime);
	const float GpuMs = FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0));
	const PTPerf::FEngineEvents Events = PTPerf::TakeEngineEvents();

	// the frame after a spike: finish its log entry
	if (!PendingSpike.IsEmpty())
	{
		LogLine(PendingSpike + FString::Printf(TEXT("    next frame: %.1f ms, toolkit %.2f ms"), FrameMs, ModTotal));
		PendingSpike.Reset();
	}

	// spike: much longer than the usual frame (median of the last 2 s or so)
	bool bSpike = false;
	float Median = 0.f;
	if (Data->FrameMs.Num() >= 30)
	{
		TArray<float> Recent(Data->FrameMs.GetData() + FMath::Max(0, Data->FrameMs.Num() - 120), FMath::Min(120, Data->FrameMs.Num()));
		Recent.Sort();
		Median = Recent[Recent.Num() / 2];
		// at least 40 ms (shorter hitches are not felt in game), and at low fps at least twice the usual frame
		bSpike = FrameMs > FMath::Max(SpikeMinMs, Median * 2.f);
	}
	// regular spike: lands on a fixed rhythm with earlier spikes (e.g. every 2.0 s from the game itself);
	// shown grey and not counted as a spike, so red only means something unusual
	bool bRegular = false;
	if (bSpike)
	{
		const float Rhythm = FindRhythm(Now, FrameMs);
		AllSpikeTimes.Emplace(Now, FrameMs);
		if (Rhythm > 0.f)
		{
			bRegular = true;
			Data->RegularPeriod = Rhythm;
			Data->RegularSpikes.Add(Now);
		}
	}
	AllSpikeTimes.RemoveAll([Now](const TPair<double, float>& P) { return Now - P.Key > 20.0; });
	Data->RegularSpikes.RemoveAll([Now](double T) { return Now - T > 60.0; });
	if (bSpike && !bRegular) Data->Spikes.Emplace(Now, FrameMs);
	Data->Spikes.RemoveAll([Now](const TPair<double, float>& P) { return Now - P.Key > 60.0; });

	if (bSpike)
	{
		const APTSubsystem* S = Subsystem.Get();
		const UWorld* World = S ? S->GetWorld() : nullptr;
		const APlayerController* PC = S ? S->GetLocalPlayerController() : nullptr;
		const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
		const bool bPaused = World && UGameplayStatics::IsGamePaused(World);
		const int32 Async = GetNumAsyncPackages();

		// toolkit parts of this frame, biggest first
		TArray<int32> Ids;
		for (int32 i = 0; i < PTPerf::Count; ++i) if (IdMs[i] >= 0.005f) Ids.Add(i);
		Ids.Sort([&IdMs](int32 A, int32 B) { return IdMs[A] > IdMs[B]; });
		FString Parts;
		for (int32 i = 0; i < FMath::Min(Ids.Num(), 8); ++i)
		{
			if (!Parts.IsEmpty()) Parts += TEXT(", ");
			Parts += FString::Printf(TEXT("%s %.2f"), PTPerf::GetName(Ids[i]), IdMs[Ids[i]]);
			if (IdCalls[Ids[i]] > 1) Parts += FString::Printf(TEXT(" (%u calls)"), IdCalls[Ids[i]]);
		}
		FString Before;
		for (const FFrameInfo& F : RecentFrames) Before += FString::Printf(TEXT(" %.1f"), F.Frame);

		// best guess what it was
		FString Cause;
		float BiggestTop = 0.f;
		int32 BiggestId = INDEX_NONE;
		for (int32 i = 0; i < PTPerf::Count; ++i) if (IdMs[i] > BiggestTop && i != PTPerf::SubTick && i != PTPerf::PostTick) { BiggestTop = IdMs[i]; BiggestId = i; }
		const float Extra = FrameMs - Median;
		if (ModTotal > Extra * 0.4f) Cause = FString::Printf(TEXT("TOOLKIT (%s)"), BiggestId != INDEX_NONE ? PTPerf::GetName(BiggestId) : TEXT("subsystem tick"));
		else if (Events.GcMs > Extra * 0.4f) Cause = TEXT("garbage collection (engine)");
		else if (bPaused) Cause = TEXT("game paused / menu");
		else if (Events.LevelsAdded + Events.LevelsRemoved > 0 || Async > 0) Cause = TEXT("loading / world streaming (game)");
		else if (GpuMs > GameMs && GpuMs > DrawMs) Cause = TEXT("graphics card");
		else if (DrawMs > GameMs) Cause = TEXT("render thread (game)");
		else Cause = TEXT("game thread (game, other mods, saving?)");

		if (bRegular) Cause += FString::Printf(TEXT(" [regular, every %.1f s - grey in the graph]"), Data->RegularPeriod);
		FString Line = FString::Printf(TEXT("%s SPIKE %.1f ms (usual %.1f)  game %.1f  draw %.1f  gpu %.1f  -> likely: %s"),
			*TimeStamp(Now), FrameMs, Median, GameMs, DrawMs, GpuMs, *Cause);
		Line += LINE_TERMINATOR;
		Line += FString::Printf(TEXT("    toolkit %.2f ms (tick %.2f, ui %.2f, hooks %.2f)%s%s"), ModTotal, Cat[0], Cat[1], Cat[2],
			Parts.IsEmpty() ? TEXT("") : TEXT(": "), *Parts);
		Line += LINE_TERMINATOR;
		Line += FString::Printf(TEXT("    GC %s | levels +%d -%d | async %d | paused %s | menu %s"),
			Events.GcCount > 0 ? *FString::Printf(TEXT("%dx %.1f ms"), Events.GcCount, Events.GcMs) : TEXT("no"),
			Events.LevelsAdded, Events.LevelsRemoved, Async, bPaused ? TEXT("yes") : TEXT("no"), S && S->IsMenuOpen() ? TEXT("open") : TEXT("closed"));
		if (Pawn)
		{
			const FVector L = Pawn->GetActorLocation() / 100.0;
			Line += FString::Printf(TEXT(" | pos %.0f %.0f %.0f m | speed %.0f m/s"), L.X, L.Y, L.Z, Pawn->GetVelocity().Size() / 100.0);
		}
		Line += LINE_TERMINATOR;
		Line += FString::Printf(TEXT("    frames before:%s"), *Before);
		Line += LINE_TERMINATOR;
		PendingSpike = Line;

		UE_LOG(LogPioneerToolkit, Display, TEXT("PerfSpike %.1f ms (usual %.1f) game %.1f draw %.1f gpu %.1f toolkit %.2f GC %.1f -> %s"),
			FrameMs, Median, GameMs, DrawMs, GpuMs, ModTotal, Events.GcMs, *Cause);
	}

	// history for the graph and the 1 % low
	Data->FrameMs.Add(FrameMs);
	Data->ModMs.Add(ModTotal);
	Data->Spike.Add(bRegular ? 2 : bSpike ? 1 : 0);
	if (Data->FrameMs.Num() > HistorySamples)
	{
		const int32 Cut = Data->FrameMs.Num() - HistorySamples;
		Data->FrameMs.RemoveAt(0, Cut, EAllowShrinking::No);
		Data->ModMs.RemoveAt(0, Cut, EAllowShrinking::No);
		Data->Spike.RemoveAt(0, Cut, EAllowShrinking::No);
	}
	RecentFrames.Add({ FrameMs, GameMs, DrawMs, GpuMs, ModTotal });
	if (RecentFrames.Num() > 5) RecentFrames.RemoveAt(0);

	// graph scale: jumps up at once, comes down slowly
	float VisibleMax = 0.f;
	for (int32 i = FMath::Max(0, Data->FrameMs.Num() - GraphSamples); i < Data->FrameMs.Num(); ++i) VisibleMax = FMath::Max(VisibleMax, Data->FrameMs[i]);
	const float Target = FMath::Clamp(VisibleMax * 1.15f, 1000.f / 30.f + 2.f, 300.f);
	Data->GraphMax = Target > Data->GraphMax ? Target : FMath::Lerp(Data->GraphMax, Target, 0.02f);

	SumFrame += FrameMs; SumGame += GameMs; SumDraw += DrawMs; SumGpu += GpuMs;
	for (int32 i = 0; i < PTPerf::CatCount; ++i) SumMod[i] += Cat[i];
	++SumCount;

	// 10 s summary sums
	++SumFrames10;
	SumFrame10 += FrameMs; SumGame10 += GameMs; SumDraw10 += DrawMs; SumGpu10 += GpuMs; SumToolkit10 += ModTotal;
	SumGc10 += Events.GcMs; Gc10 += Events.GcCount; LevelsIn10 += Events.LevelsAdded; LevelsOut10 += Events.LevelsRemoved;
	Worst10 = FMath::Max(Worst10, FrameMs);
	if (bRegular) ++Regular10;
	else if (bSpike) ++Spikes10;
	for (int32 i = 0; i < PTPerf::Count; ++i)
	{
		SumId10[i] += IdMs[i];
		MaxId10[i] = FMath::Max(MaxId10[i], IdMs[i]);
		Calls10[i] += IdCalls[i];
	}

	if (Now >= NextTextTime)
	{
		NextTextTime = Now + 0.25;
		UpdateTexts();
	}
	if (Now >= NextFeatureCheck)
	{
		NextFeatureCheck = Now + 2.0;
		const FString Features = FeatureList();
		if (Features != LastFeatures)
		{
			LastFeatures = Features;
			LogLine(FString::Printf(TEXT("%s Features on: %s"), *TimeStamp(Now), *Features));
		}
	}
	if (Now >= NextSummaryTime) WriteSummary(Now);
	if (Now >= NextFlushTime)
	{
		NextFlushTime = Now + 2.0;
		FlushLog();
	}
}

void SPTPerfBar::WriteSummary(double Now)
{
	NextSummaryTime = Now + 10.0;
	if (SumFrames10 <= 0) return;
	const double Inv = 1.0 / SumFrames10;
	const double Frame = SumFrame10 * Inv;

	// biggest toolkit parts (average per frame, and the slowest single frame)
	TArray<int32> Ids;
	for (int32 i = 0; i < PTPerf::Count; ++i) if (SumId10[i] > 0.0) Ids.Add(i);
	Ids.Sort([this](int32 A, int32 B) { return SumId10[A] > SumId10[B]; });
	FString Parts;
	for (int32 i = 0; i < FMath::Min(Ids.Num(), 6); ++i)
	{
		const int32 Id = Ids[i];
		if (!Parts.IsEmpty()) Parts += TEXT(", ");
		Parts += FString::Printf(TEXT("%s %.3f (max %.2f, %.0f calls/frame)"), PTPerf::GetName(Id), SumId10[Id] * Inv, MaxId10[Id], Calls10[Id] * Inv);
	}

	TArray<float> Sorted(Data->FrameMs);
	Sorted.Sort();
	const float Ms99 = Sorted.Num() > 0 ? Sorted[FMath::Clamp(FMath::FloorToInt(Sorted.Num() * 0.99f), 0, Sorted.Num() - 1)] : 0.f;
	const FPlatformMemoryStats Mem = FPlatformMemory::GetStats();

	LogLine(FString::Printf(TEXT("%s 10 s: %.0f fps (%.1f ms), 1%% low %.0f fps, worst %.0f ms, spikes %d (+%d regular) | game %.1f draw %.1f gpu %.1f | toolkit %.3f ms (%.2f%%) | GC %d (%.0f ms) | levels +%d -%d | RAM %.2f GB"),
		*TimeStamp(Now), Frame > 0.0 ? 1000.0 / Frame : 0.0, Frame, Ms99 > 0.f ? 1000.f / Ms99 : 0.f, Worst10, Spikes10, Regular10,
		SumGame10 * Inv, SumDraw10 * Inv, SumGpu10 * Inv, SumToolkit10 * Inv, Frame > 0.0 ? SumToolkit10 * Inv / Frame * 100.0 : 0.0,
		Gc10, SumGc10, LevelsIn10, LevelsOut10, Mem.UsedPhysical / (1024.0 * 1024.0 * 1024.0)));
	if (!Parts.IsEmpty()) LogLine(FString::Printf(TEXT("    toolkit parts (ms per frame): %s"), *Parts));

	SumFrames10 = 0;
	SumFrame10 = SumGame10 = SumDraw10 = SumGpu10 = SumToolkit10 = SumGc10 = 0.0;
	Spikes10 = Regular10 = Gc10 = LevelsIn10 = LevelsOut10 = 0;
	Worst10 = 0.f;
	for (int32 i = 0; i < PTPerf::Count; ++i) { SumId10[i] = 0.0; MaxId10[i] = 0.f; Calls10[i] = 0; }
}

void SPTPerfBar::UpdateTexts()
{
	if (SumCount <= 0) return;
	const double Inv = 1.0 / SumCount;
	const double Frame = SumFrame * Inv, Game = SumGame * Inv, Draw = SumDraw * Inv, Gpu = SumGpu * Inv;
	const double TickMs = SumMod[0] * Inv, UiMs = SumMod[1] * Inv, HooksMs = SumMod[2] * Inv;
	const double ModTotal = TickMs + UiMs + HooksMs;
	const double Now = FPlatformTime::Seconds();

	// 1 % low and the slowest frame of the history
	TArray<float> Sorted = Data->FrameMs;
	Sorted.Sort();
	const float Worst = Sorted.Num() > 0 ? Sorted.Last() : 0.f;
	const float Ms99 = Sorted.Num() > 0 ? Sorted[FMath::Clamp(FMath::FloorToInt(Sorted.Num() * 0.99f), 0, Sorted.Num() - 1)] : 0.f;

	Data->FpsText = FString::Printf(TEXT("%.0f FPS"), Frame > 0.0 ? 1000.0 / Frame : 0.0);
	Data->Lines[0] = FString::Printf(TEXT("Frame %.1f ms   1%% low %.0f fps   worst %.0f ms"), Frame, Ms99 > 0.f ? 1000.f / Ms99 : 0.f, Worst);
	Data->LineColors[0] = Fixed::TextNormal;

	// which part holds the frame back
	const TCHAR* Bound = TEXT("");
	const double Biggest = FMath::Max3(Game, Draw, Gpu);
	if (Biggest > Frame * 0.75)
	{
		Bound = Biggest == Gpu ? TEXT("  GPU bound") : Biggest == Draw ? TEXT("  draw bound") : TEXT("  CPU bound");
	}
	Data->Lines[1] = Gpu > 0.0
		? FString::Printf(TEXT("Game %.1f   Draw %.1f   GPU %.1f ms%s"), Game, Draw, Gpu, Bound)
		: FString::Printf(TEXT("Game %.1f   Draw %.1f ms   GPU n/a%s"), Game, Draw, Bound);
	Data->LineColors[1] = Fixed::TextNormal;

	const double Pct = Frame > 0.0 ? ModTotal / Frame * 100.0 : 0.0;
	Data->Lines[2] = FString::Printf(TEXT("Toolkit %.2f ms (%.1f%%)   tick %.2f  ui %.2f  hooks %.2f"), ModTotal, Pct, TickMs, UiMs, HooksMs);
	Data->LineColors[2] = Pct > 10.0 ? SpikeColor : Pct > 3.0 ? SlowColor : ModColor;

	const FString RegularNote = Data->RegularSpikes.Num() > 0
		? FString::Printf(TEXT("   (+%d regular, %.1f s)"), Data->RegularSpikes.Num(), Data->RegularPeriod) : FString();
	if (Data->Spikes.Num() == 0)
	{
		Data->Lines[3] = TEXT("No spikes in the last 60 s") + RegularNote;
		Data->LineColors[3] = GoodColor;
	}
	else
	{
		const TPair<double, float>& Last = Data->Spikes.Last();
		const double Ago = Now - Last.Key;
		Data->Lines[3] = FString::Printf(TEXT("Spikes (60 s): %d   last %.0f ms, %.0f s ago"), Data->Spikes.Num(), Last.Value, Ago);
		Data->LineColors[3] = Ago < 10.0 ? SpikeColor : SlowColor;
	}

	const FPlatformMemoryStats Mem = FPlatformMemory::GetStats();
	const double UsedGb = Mem.UsedPhysical / (1024.0 * 1024.0 * 1024.0);
	const double TotalGb = Mem.TotalPhysical / (1024.0 * 1024.0 * 1024.0);
	Data->Lines[4] = FString::Printf(TEXT("RAM %.1f GB (game)   %.0f GB in the PC"), UsedGb, TotalGb);
	Data->LineColors[4] = Fixed::TextDim;

	SumFrame = SumGame = SumDraw = SumGpu = 0.0;
	SumMod[0] = SumMod[1] = SumMod[2] = 0.0;
	SumCount = 0;
}
