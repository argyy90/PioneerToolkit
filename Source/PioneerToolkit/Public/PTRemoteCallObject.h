#pragma once

#include "CoreMinimal.h"
#include "FGRemoteCallObject.h"

class AFGResourceNode;
class APlayerState;
class AFGBuildable;
class AFGBuildableFactory;
class UFGRecipe;
#include "PTPermissions.h"
#include "PTSessionStatsData.h"
#include "PTPlayerListData.h"
#include "PTActivityData.h"
#include "PTInspectData.h"
#include "PTSettings.h"
struct FPTStatsBaseline; // PTSessionStats.h
#include "PTRemoteCallObject.generated.h"

/** World-wide settings a client may change on the server (sent as a number, kept stable: client and server must agree) */
enum class EPTGlobal : uint8
{
	NoCost = 0,
	NoPower = 1,
	NoFuel = 2,
	GameSpeedActive = 3,
	GameSpeed = 4,
	Weather = 5,
	TimeOfDayPaused = 6,
	TimeOfDayHours = 7,
	NoResearchTime = 8,
	HardDriveTime = 9,
	SinkEverything = 10,
	TrashEverything = 11,
	BeltLengthUnlimited = 12,
	LengthType = 13,      // Value = kind * 2 + (on ? 1 : 0)
	StubbyLifts = 14,
	DepotUploadFast = 15,
	DepotUploadTier = 16,
	VehicleOption = 17,   // Value = option * 2 + (on ? 1 : 0)
	AllNodesPurity = 18,  // Value = purity * 2 + (on ? 1 : 0)
	NodeUpgradeEnabled = 19,
	InfButtons = 20,
	UnlockButtons = 21,
	TrainStationsRun = 22,
};

/** Per-player cheats (bits), the server checks them for each player */
namespace EPTPlayerFlag
{
	enum : uint8
	{
		NoFallDamage = 1 << 0,
		NoRadiation = 1 << 1,
		OneHitKill = 1 << 2,
		NoAmmo = 1 << 3,
		Hoverpack = 1 << 4,
		HoverpackNoDrift = 1 << 5, // part of Hoverpack: friction slider at "stops at once"
	};
}

/** Answer to a bring request (sent as a number, kept stable) */
enum class EPTBringAnswer : uint8
{
	Decline = 0,
	Accept = 1,
	Blocked = 2,   // "Others can bring me" is off: declined without asking
	NoAnswer = 3,  // the time ran out
	Busy = 4,      // another request is shown right now
};

/** How a player teleport went, told to the player it concerns (sent as a number, kept stable) */
enum class EPTPlayerTpResult : uint8
{
	WentTo = 0,        // you were teleported to {0}
	Asked = 1,         // request sent to {0}, waiting for the answer
	Brought = 2,       // {0} accepted and was brought to you
	Declined = 3,      // {0} declined
	Blocked = 4,       // {0} does not take teleport requests
	NoAnswer = 5,      // {0} did not answer
	InVehicle = 6,     // {0} sits in a vehicle or travels through a hypertube
	NotAvailable = 7,  // {0} is not there (offline, dead, respawning)
	Busy = 8,          // {0} has another request open
	Denied = 9,        // turned off by the host (admin panel)
	SelfInVehicle = 10,// you sit in a vehicle / hypertube: get out first
	Failed = 11,       // no free spot found next to {0}
	BroughtYou = 12,   // to the moved player: you were brought to {0}
};

/** One-off actions a client asks the server for (sent as a number, kept stable) */
enum class EPTAction : uint8
{
	CompleteMilestone = 0,
	AllMilestones = 1,
	AllResearch = 2,
	AllAlternates = 3,
	AllAwesomeShop = 4,
	BlueprintDesigners = 5,
	UnlockSchematic = 6,
	UnresearchSchematic = 7,
	UnlockResearchTree = 8,
	GiveItem = 9,
	AddInventorySlots = 10,
	ClearFillTrash = 11,
	ReloadBlueprints = 12,
	ClearInventory = 13,
	Heal = 14,
};

/**
 * Multiplayer bridge: a joined client asks the server to do something for its own player.
 * The game creates one per player controller, but only on a server that has Pioneer Toolkit installed,
 * so "no RCO on the client" means "the server does not have the toolkit" (then nothing world-changing works).
 * Rule (alex, 18.12.2026): mod installed on the server = every player may use it. A later "owner only" option
 * would be checked in one place: CanUse().
 */
UCLASS(NotBlueprintable)
class PIONEERTOOLKIT_API UPTRemoteCallObject : public UFGRemoteCallObject
{
	GENERATED_BODY()
public:
	/** Fly on/off for the owning player, with the fly speeds of the client (cm/s), so server and client move alike. */
	UFUNCTION(Server, Reliable)
	void Server_SetFly(bool bFly, float Speed, float SprintSpeed);

	/** Fly speeds only (preset changed or the game reset them). */
	UFUNCTION(Server, Reliable)
	void Server_SetFlySpeed(float Speed, float SprintSpeed);

	/** No clip: collision of the owning player on the server. */
	UFUNCTION(Server, Reliable)
	void Server_SetCollision(bool bEnable);

	/** A world-wide setting (EPTGlobal), done by the host's toolkit as if the host changed it. */
	UFUNCTION(Server, Reliable)
	void Server_SetGlobal(uint8 Key, float Value);

	/** A one-off action (EPTAction), done by the host's toolkit for the owning player. */
	UFUNCTION(Server, Reliable)
	void Server_Action(uint8 Action, UClass* Class, int32 Amount);

	/** The owning player's per-player cheats (EPTPlayerFlag bits); sent when they change and after joining. */
	UFUNCTION(Server, Reliable)
	void Server_SetPlayerFlags(uint8 Flags);

	/**
	 * Does this player (or a weapon / inventory / equipment of a player) have the cheat on?
	 * The player of this machine: our own toggles (LocalPlayerFlags). A joined client's player on the server: what it sent.
	 */
	static bool HasPlayerFlag(const AActor* Actor, uint8 Flag);
	/** Our own toggles, set by APTSubsystem every frame */
	static uint8 LocalPlayerFlags;

	/** The owning player's hoverpack values (FPTHoverpack); sent when they change and after joining. */
	UFUNCTION(Server, Reliable)
	void Server_SetHoverpack(float Speed, float SprintSpeed, float Acceleration, float Friction, float VerticalFriction, float SearchRadius);
	/** the hoverpack values of an actor's player; false = that player has the switch off (or may not use it) */
	static bool GetHoverpack(const AActor* Actor, FPTHoverpack& Out);
	/** the values of the player of this machine, set by APTSubsystem */
	static FPTHoverpack LocalHoverpack;

	/** Node Upgrade window of a joined client: the server makes the preview / changes the node and answers */
	UFUNCTION(Server, Reliable)
	void Server_NodePreview(AFGResourceNode* Node);
	UFUNCTION(Server, Reliable)
	void Server_NodeChange(AFGResourceNode* Node, bool bUp);
	UFUNCTION(Client, Reliable)
	void Client_NodePreview(AFGResourceNode* Node, const TArray<uint8>& Data);
	UFUNCTION(Client, Reliable)
	void Client_NodeResult(AFGResourceNode* Node, uint8 Result, bool bUp, uint8 NewPurity);

	/** Mass upgrade window of a joined client: the server scans the same network again and changes the chosen groups */
	UFUNCTION(Server, Reliable)
	void Server_MassUpgrade(AFGBuildable* Start, bool bCross, const TArray<FString>& Keys, const TArray<TSubclassOf<UFGRecipe>>& Recipes);
	UFUNCTION(Client, Reliable)
	void Client_MassResult(const FText& Line, bool bError);

	/** Fill / trash buttons of a joined client */
	UFUNCTION(Server, Reliable)
	void Server_SetInfMode(class UFGInventoryComponent* Inventory, int32 Slot, uint8 Mode);
	UFUNCTION(Server, Reliable)
	void Server_SetInfChosen(class UFGInventoryComponent* Inventory, int32 Slot, UClass* Item);

	/** Item list of a joined client: the host sends the paths of all its item classes (in parts) */
	UFUNCTION(Server, Reliable)
	void Server_RequestItemList();
	UFUNCTION(Client, Reliable)
	void Client_ItemPaths(const TArray<FString>& Paths, bool bLast);

	/** Our Iris look, for the other players */
	UFUNCTION(Server, Reliable)
	void Server_SetLook(int8 Model, bool bPioneerMask, uint8 HiddenSlots, uint8 Wings);

	/** Invincible for the owning player. */
	UFUNCTION(Server, Reliable)
	void Server_SetGod(bool bGod);

	/** Admin panel: the whole "clients may not use" mask (EPTPerm bits); only a server admin on a dedicated server
	 *  (the host changes it directly) */
	UFUNCTION(Server, Reliable)
	void Server_SetClientDenied(uint64 Denied);

	/** Server: one option of the admin panel, merged into the server's current list there
	 *  (two quick clicks before the answer arrives no longer undo each other) */
	UFUNCTION(Server, Reliable)
	void Server_SetClientAllowed(uint8 Perm, bool bAllowed);

	/** Server: switches off what joined players have on and may no longer use (after the admin panel changed) */
	static void EnforcePermsForAll(const UObject* WorldContext);
	void EnforcePerms();

	/** Server: this player is a server admin of a dedicated server (may use and change everything) */
	bool IsServerAdminPlayer() const;

	/** Teleports the owning player. */
	UFUNCTION(Server, Reliable)
	void Server_Teleport(FVector Location, float Yaw);

	/** Players panel (PTPlayerTeleport.cpp): the owning player goes to another player (the server finds the spot) */
	UFUNCTION(Server, Reliable)
	void Server_TeleportToPlayer(APlayerState* Target);
	/** ... or asks another player to be brought here; that player answers with Server_BringAnswer */
	UFUNCTION(Server, Reliable)
	void Server_BringPlayer(APlayerState* Target);
	/** the owning player's answer to a bring request (EPTBringAnswer) */
	UFUNCTION(Server, Reliable)
	void Server_BringAnswer(int32 RequestId, uint8 Answer);
	/** to the owning player: someone wants to bring them (toast with the accept / decline keys) */
	UFUNCTION(Client, Reliable)
	void Client_BringRequest(int32 RequestId, const FString& FromName);
	/** to the owning player: how a player teleport went (EPTPlayerTpResult, the other player's name) */
	UFUNCTION(Client, Reliable)
	void Client_PlayerTpResult(uint8 Result, const FString& Name);
	/** to the owning player: the server moved them (so the client follows at once and gets a "Back" spot) */
	UFUNCTION(Client, Reliable)
	void Client_PlayerTpMoved(FVector Location, float Yaw, FVector From, float FromYaw);

	/** Session statistics of a joined client (PTSessionStats.cpp): bBaselineOnly = right after joining, the server
	 *  notes where "this session" starts for this player; else it answers with this session and the whole save */
	UFUNCTION(Server, Reliable)
	void Server_RequestSessionStats(bool bBaselineOnly);
	UFUNCTION(Client, Reliable)
	void Client_SessionStats(const FPTStatsData& Session, const FPTStatsData& Save);

	/** Player list window of a joined client (PTPlayerList.cpp): asked every 2 s while it is open, the server answers
	 *  with location, health, state and online time of every player */
	UFUNCTION(Server, Reliable)
	void Server_RequestPlayerList();
	UFUNCTION(Client, Reliable)
	void Client_PlayerList(const TArray<FPTPlayerListEntry>& Entries);

	/** Machine inspect of a joined client (PTInspect.cpp): asked every 0.5 s while it looks at a machine; only reads */
	UFUNCTION(Server, Reliable)
	void Server_RequestInspect(AFGBuildableFactory* Machine);
	UFUNCTION(Client, Reliable)
	void Client_Inspect(AFGBuildableFactory* Machine, const FPTInspectValues& Values);

	/** Activity log window of a server admin (PTActivity.cpp): the entries after AfterId of the recording Epoch (another
	 *  epoch = everything again), asked every 2 s while it is open; bMore = ask again, there are more */
	UFUNCTION(Server, Reliable)
	void Server_RequestActivity(int32 Epoch, int32 AfterId);
	UFUNCTION(Client, Reliable)
	void Client_Activity(int32 Epoch, const TArray<FPTActivityEntry>& Entries, bool bMore);

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginDestroy() override;

	/** Applies the fly speeds to a movement component (client and server use the same numbers). */
	static void ApplyFlySpeeds(class UFGCharacterMovementComponent* Move, float Speed, float SprintSpeed);

private:
	/** The one place that decides whether this player may use the toolkit on this server. */
	bool CanUse() const;
	/** ... and this part of it (admin panel: the host can forbid options for joined players) */
	bool CanUse(EPTPerm Perm) const;
	/** CanUse(Perm) for a request of the player: a refusal goes to the activity log (PTActivity.cpp) */
	bool Allowed(EPTPerm Perm);
	/** this player's name for the activity log */
	FString ActivityName();
	/** activity log: last refusal line per option (at most one every 10 s) and the last answer to the window */
	TMap<uint8, double> LastDeniedLog;
	double LastActivitySentTime = -100.0;
	/** EnforcePerms runs: what it switches off is the admin's doing, not a request of the player */
	bool bEnforcing = false;
	/** the look as the player chose it (the server shows only what the admin panel allows) */
	void ApplyLook();
	int8 RawModel = -1;
	bool bRawPioneerMask = false;
	uint8 RawHiddenSlots = 0;
	uint8 RawWings = 0;
	bool bHasLook = false;
	bool bWantGod = false;

	/** Server: keeps fly speeds and collision applied while this player flies. The game resets them (mode changes,
	 *  older client moves arriving after Server_SetFly), and different numbers on server and client = the server keeps
	 *  pulling the player back (lag while flying). */
	void KeepFlyApplied();
	void StartKeepTimer();
	void StopKeepTimer();

	/** the player an actor belongs to: itself, its instigator (weapons, equipment) or its owner (inventories) */
	static const AController* FindPlayer(const AActor* Actor);
	uint8 PlayerFlags = 0;
	FPTHoverpack Hoverpack;
	bool bItemListSent = false;
	/** Session statistics: this player's numbers when they joined (server) and the last answer's time */
	TSharedPtr<FPTStatsBaseline> StatsBaseline;
	double LastStatsSentTime = -100.0;
	/** Player list: time of the last answer (at most twice a second per player) */
	double LastPlayerListSentTime = -100.0;
	/** Machine inspect: time of the last answer */
	double LastInspectSentTime = -100.0;
	bool bWantFly = false;
	bool bWantNoCollision = false;
	float WantSpeed = 0.f;
	float WantSprint = 0.f;
	FTimerHandle KeepTimer;

	/** Needed for the RCO to replicate (same as SML's own RCO). */
	UPROPERTY(Replicated)
	int32 DummyReplicatedField = 0;
};
