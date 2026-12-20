// Admin activity log (2.0.1): what the players did in a multiplayer game, for the host and the server admins.
// - Recorded only where the world is owned (host of a listen server, dedicated server) and only when something happens:
//   game events (join / leave, death, build / dismantle, purchases) and every toolkit request of a joined player
//   (UPTRemoteCallObject), also the refused ones, plus changes in the admin panel. No timers that look for changes.
// - Building in a row is summed up per player and building (2 s): "built 48x Foundation" instead of 48 lines.
// - Kept in a ring buffer (activityLogMax entries, default 2000) and written every 10 s to
//   Saved/Logs/PioneerToolkit_Activity.log (one JSON object per line, the session name in each). A restarted server reads
//   the last entries of its session back.
// - Host: the window reads the buffer. Server admin on a dedicated server: the window asks the server for the entries
//   after the last one it has (UPTRemoteCallObject::Server_RequestActivity, every 2 s while it is open), nothing else is sent.
// Window: UI/SPTActivityLog.
#pragma once

#include "CoreMinimal.h"
#include "PTActivityData.h"

class UWorld;
class UClass;
class AActor;
class APlayerState;
struct FDismantleLightweightBundle;

namespace PTActivity
{
	/** module start: join / leave and death hooks (they check the world themselves) */
	void InstallHooks();

	/** where the world is owned (host after loading, dedicated server): starts recording for this world */
	void OnWorldStarted(UWorld* World);
	/** world ends: pending entries to the file, recording stops */
	void OnWorldEnd(UWorld* World);
	/** settings of the host / server (activityLog, activityLogBuild, activityLogMax) */
	void Configure(bool bEnabled, bool bBuild, int32 MaxEntries);

	/** records for this world right now (the host or dedicated server of a running world, switched on) */
	bool IsRecording();

	/** a new entry (server). Who: player name. Ignored when not recording. */
	void Add(EPTActivity Type, const FString& Who, int32 Code = 0, int32 Flag = 0, const FString& What = FString(), int32 Count = 0);
	/** player name for an entry (empty player state: "?") */
	FString NameOf(const APlayerState* Player);
	FString NameOf(const AActor* PlayerOrPawn);
	/** a class as text for What: its path (the window shows the game's name for it) */
	FString ClassText(const UClass* Class);

	/** admin panel changes: whose change it is while it runs (a server admin's request); else the host */
	struct FScopedAdmin
	{
		explicit FScopedAdmin(const FString& Name);
		~FScopedAdmin();
	private:
		FString Previous;
	};
	/** the admin panel's list changed from Old to New (server); one line per option, one for "set all" */
	void OnPermissionsChanged(uint64 OldDenied, uint64 NewDenied, const FString& HostName);

	/** server: entries after AfterId, at most MaxNum (oldest first); bMore = there are more */
	void GetAfter(int32 AfterId, int32 MaxNum, TArray<FPTActivityEntry>& Out, bool& bMore);
	/** a number for this recording (a restarted server starts its ids again): the client starts over when it changes */
	int32 GetEpoch();

	/** joined client (server admin): an answer of the server */
	void ReceiveFromServer(int32 Epoch, const TArray<FPTActivityEntry>& Entries);
	/** what the window shows: host = the buffer, joined client = what the server sent */
	const TArray<FPTActivityEntry>& GetShown();
	/** counts up with every change of GetShown() */
	int32 GetRevision();
	/** joined client: the newest id it has (-1 = none) and the server's epoch it belongs to */
	int32 GetClientLastId();
	int32 GetClientEpoch();
	/** joined client: forget what the server sent (another game) */
	void ClearClient();

	/** text of an entry without time and player ("built 48x Foundation") */
	FText Describe(const FPTActivityEntry& Entry);
	/** the game's name for a class path (building, item, schematic), else a readable form of the path */
	FText NameForPath(const FString& Path);

	/** someone dismantles (hook on the build gun's server request): summed up like building */
	void OnDismantle(const AActor* Instigator, const TArray<AActor*>& Actors, const TArray<FDismantleLightweightBundle>& Bundles);

	/** a world option of a joined player (UPTRemoteCallObject::Server_SetGlobal): name, on / off or value */
	void AddGlobal(const FString& Who, uint8 Key, float Value);
	/** an action of a joined player (UPTRemoteCallObject::Server_Action) */
	void AddAction(const FString& Who, uint8 Action, const UClass* Class, int32 Amount);

	/** developer test: some made-up entries (recorded even without other players) */
	void AddTestEntries(int32 Num);
}
