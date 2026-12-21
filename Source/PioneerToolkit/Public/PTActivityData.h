#pragma once

#include "CoreMinimal.h"
#include "PTActivityData.generated.h"

/**
 * Admin activity log (2.0.1): what happened in a multiplayer game. The kind of an entry, sent as a number and written
 * to the log file: keep the values stable, new ones at the end.
 */
enum class EPTActivity : uint8
{
	Join = 0,
	Leave = 1,
	Death = 2,
	Build = 3,      // Count x What (building class path)
	Dismantle = 4,  // Count x What (building class path)
	Purchase = 5,   // a milestone / MAM research / AWESOME Shop purchase; What = schematic class path
	Toolkit = 6,    // a toolkit option of a joined player; Code = EPTActivityTool or GlobalBase + EPTGlobal or ActionBase + EPTAction
	Denied = 7,     // tried something the admin panel turned off; Code = EPTPerm
	Admin = 8,      // admin panel change; Code = EPTPerm (AdminAll = set all), Flag 1 = all players, 2 = only me
	Count
};

/** Toolkit entries: which option (Code). Flag: 0 = none, 1 = on, 2 = off; What: value, class path or player name */
namespace EPTActivityTool
{
	enum : uint8
	{
		Fly = 1,
		NoClip = 2,
		Invincible = 3,
		Teleport = 4,
		TeleportToPlayer = 5, // What = target player
		BringPlayer = 6,      // What = target player
		NodeUpgrade = 7,      // Flag 1 = up, 2 = down; What = resource class path
		MassUpgrade = 8,      // What = the result line
		FillTrash = 9,        // Flag 1 = fill, 2 = trash, 0 = stop; What = building class path
		// player cheats: FlagBase + bit index of EPTPlayerFlag (no fall damage, no radiation, one hit kill, no ammo, hoverpack range, hoverpack no drift)
		FlagBase = 20,
		// a world option of the toolkit: GlobalBase + EPTGlobal
		GlobalBase = 100,
		// an action (unlock, give items...): ActionBase + EPTAction
		ActionBase = 150,
	};
}

namespace PTActivityCode
{
	/** Admin entries: "set all" (Flag 1 = all players, 2 = only me) */
	constexpr uint8 AdminAll = 255;
}

/** One line of the activity log (server: the buffer and the file; sent to a server admin's window) */
USTRUCT()
struct PIONEERTOOLKIT_API FPTActivityEntry
{
	GENERATED_BODY()
	/** counts up on the server (a client asks for everything after the last one it has) */
	UPROPERTY() int32 Id = 0;
	/** UTC, seconds since 1970 */
	UPROPERTY() int64 Time = 0;
	/** EPTActivity */
	UPROPERTY() uint8 Type = 0;
	UPROPERTY() uint8 Code = 0;
	UPROPERTY() uint8 Flag = 0;
	/** player name */
	UPROPERTY() FString Who;
	/** detail: a class path (shown with the game's name for it), a value or a name */
	UPROPERTY() FString What;
	UPROPERTY() int32 Count = 0;
};
