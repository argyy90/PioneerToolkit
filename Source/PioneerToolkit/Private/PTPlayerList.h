// Player list (2.0.1): data of the "Players" window (UI/SPTPlayerList).
// - The server (host / dedicated server) builds one entry per player: location, health, state, online time.
// - A joined client asks for it with UPTRemoteCallObject::Server_RequestPlayerList while the window is open (every 2 s)
//   and gets Client_PlayerList; nothing is sent while the window is closed.
// - Online time: the server notes when each player logged in (FGameModeEvents::GameModePostLoginEvent, module start).
#pragma once

#include "CoreMinimal.h"
#include "PTPlayerListData.h"

class UWorld;

namespace PTPlayerList
{
	/** rows of the window (more players are counted in a note) */
	constexpr int32 MaxRows = 16;

	/** module start: notes the login time of every player (server side) */
	void InstallLoginHook();

	/** where the world is owned (host, dedicated server): one entry per player */
	void Build(UWorld* World, TArray<FPTPlayerListEntry>& Out);

	/** the newest entries (host: built now by APTSubsystem::RequestPlayerList; joined client: the server's last answer) */
	void Store(const TArray<FPTPlayerListEntry>& Entries);
	const TArray<FPTPlayerListEntry>& GetLatest();
	/** counts up with every Store (the window reads the list again) */
	int32 GetRevision();
	/** forgets the stored entries (window closed, world ended) */
	void Clear();
}
