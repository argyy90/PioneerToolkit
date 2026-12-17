#pragma once

#include "CoreMinimal.h"
#include "HAL/PlatformTime.h"
#include <atomic>

/**
 * Cost of the toolkit itself, for the performance graph and its log. Scopes only measure while the graph is on
 * (GEnabled), then it is one timer read at start and end. Hooks can run on worker threads: their time is CPU time.
 * "Top" scopes add up to the categories; the others are parts of a top scope (details for the log).
 */
namespace PTPerf
{
	enum ECat : int32 { Tick = 0, UI = 1, Hooks = 2, CatCount = 3 };

#define PT_PERF_IDS(X) \
	X(SubTick,        "Subsystem tick",            Tick,  true) \
	X(PostTick,       "Post actor tick",           Tick,  true) \
	X(PurchasedCache, "tick: purchased cache",     Tick,  false) \
	X(GameUIButtons,  "tick: game window buttons", Tick,  false) \
	X(MamRefresh,     "tick: MAM refresh",         Tick,  false) \
	X(Inf,            "tick: fill/trash",          Tick,  false) \
	X(Collectibles,   "tick: collectibles scan",   Tick,  false) \
	X(SinkTable,      "tick: sink everything",     Tick,  false) \
	X(Discard,        "tick: discard override",    Tick,  false) \
	X(BeltLength,     "tick: belt length",         Tick,  false) \
	X(LiftHolograms,  "tick: lift holograms",      Tick,  false) \
	X(ResReveal,      "tick: resources on map",    Tick,  false) \
	X(Weather,        "tick: weather",             Tick,  false) \
	X(Fog,            "tick: no fog",              Tick,  false) \
	X(PlayerExtras,   "tick: player extras",       Tick,  false) \
	X(NoClip,         "tick: no clip",             Tick,  false) \
	X(ChatProcess,    "tick: chat process",        Tick,  false) \
	X(ChatSync,       "tick: chat sync",           Tick,  false) \
	X(ChatSave,       "tick: chat log save",       Tick,  false) \
	X(GameChat,       "tick: game chat hide",      Tick,  false) \
	X(GameSpeed,      "tick: game speed",          Tick,  false) \
	X(NodePurity,     "tick: node purity",         Tick,  false) \
	X(NodeHint,       "tick: node upgrade hint",   Tick,  false) \
	X(MenuOpen,       "menu open (build)",         Tick,  false) \
	X(MenuClose,      "menu close",                Tick,  false) \
	X(MenuTick,       "Menu (open) tick",          UI,    true) \
	X(EnemyTick,      "Health bars tick",          UI,    true) \
	X(EnemyPaint,     "Health bars paint",         UI,    true) \
	X(InfButtons,     "Fill/trash buttons",        UI,    true) \
	X(StationInfo,    "Station info box",          UI,    true) \
	X(GameButtons,    "Game window buttons",       UI,    true) \
	X(Chat,           "Chat window",               UI,    true) \
	X(MapLayer,       "Map layer paint",           UI,    true) \
	X(PerfGraph,      "Performance graph",         UI,    true) \
	X(HookAmmo,       "Hook: no ammo",             Hooks, true) \
	X(HookDamage,     "Hook: damage",              Hooks, true) \
	X(HookTrash,      "Hook: trash outputs",       Hooks, true) \
	X(HookDepot,      "Hook: depot upload",        Hooks, true)

#define PT_PERF_ENUM(Id, Name, Cat, Top) Id,
	enum EId : int32 { PT_PERF_IDS(PT_PERF_ENUM) Count };
#undef PT_PERF_ENUM

	const TCHAR* GetName(int32 Id);
	int32 GetCategory(int32 Id);
	bool IsTop(int32 Id);

	extern std::atomic<bool> GEnabled;
	extern std::atomic<bool> GResetRequested;
	extern std::atomic<uint64> GCycles[Count];
	extern std::atomic<uint32> GCalls[Count];

	inline void Add(int32 Id, uint64 Cycles)
	{
		GCycles[Id].fetch_add(Cycles, std::memory_order_relaxed);
		GCalls[Id].fetch_add(1, std::memory_order_relaxed);
	}

	struct FScope
	{
		int32 Id;
		uint64 Start;
		explicit FScope(int32 InId) : Id(InId), Start(GEnabled.load(std::memory_order_relaxed) ? FPlatformTime::Cycles64() : 0) {}
		~FScope() { if (Start) Add(Id, FPlatformTime::Cycles64() - Start); }
	};

	/** engine events between two samples (garbage collection, level streaming), counted by delegates */
	void InstallEngineWatch();
	struct FEngineEvents { float GcMs = 0.f; int32 GcCount = 0; int32 LevelsAdded = 0; int32 LevelsRemoved = 0; };
	FEngineEvents TakeEngineEvents();
}
