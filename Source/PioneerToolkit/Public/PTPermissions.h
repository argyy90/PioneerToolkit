#pragma once

#include "CoreMinimal.h"

/**
 * Multiplayer admin panel (alex, 1.1.9): what joined clients may use. The host and, on a dedicated server, the game's
 * server admins can always use everything. Ids are stable: they are bits of a uint64 sent to the clients and the
 * JSON keys are saved in PioneerToolkit.json ("clientPermissions"). New ids go at the end; a missing key = allowed.
 */
enum class EPTPerm : uint8
{
	Fly = 0,
	NoClip = 1,
	Invincible = 2,
	Heal = 3,
	NoFallDamage = 4,
	NoRadiation = 5,
	HoverpackRange = 6,
	OneHitKill = 7,
	NoAmmo = 8,
	Teleport = 9,
	NoCost = 10,
	BuildLength = 11,
	StubbyLifts = 12,
	Blueprints = 13,
	DepotUpload = 14,
	NoPower = 15,
	NoFuel = 16,
	SinkEverything = 17,
	AllNodes = 18,
	NodeUpgrade = 19,
	FillTrash = 20,
	MassUpgrade = 21,
	Vehicles = 22,
	ResearchTime = 23,
	Unlock = 24,
	GiveItems = 25,
	InventorySlots = 26,
	TrashEverything = 27,
	TimeOfDay = 28,
	GameSpeed = 29,
	Weather = 30,
	IrisModel = 31,
	IrisMask = 32,
	IrisHideEquipment = 33,
	IrisWings = 34,
	TeleportToPlayer = 35,
	BringPlayer = 36,
	ClearInventory = 37,
	Count
};

namespace PTPerm
{
	/** pages of the admin window, in the order of the menu's sidebar; Iris last (under World) */
	enum EPage : int32 { PageMovement = 0, PageTeleport, PageFactory, PageResearch, PageItems, PageWorld, PageIris, NumPages };

	struct FInfo
	{
		EPTPerm Perm = EPTPerm::Count;
		const TCHAR* Key = TEXT("");  // JSON key
		int32 Page = 0;
		FText Group;                  // card title, the same as in the menu
		FText Label;                  // row, the same text as the menu's option where there is one
		bool bWorld = false;          // changes the world for everyone: "only me" = only the admin may switch it
	};

	/** every permission, in menu order */
	const TArray<FInfo>& All();
	const FInfo* Find(EPTPerm Perm);
	const FInfo* FindByKey(const FString& Key);
	inline uint64 Bit(EPTPerm Perm) { return 1ull << (uint8)Perm; }
	FText PageName(int32 Page);
	FString PageIcon(int32 Page);

	/** the permission a client request needs (false: none, always allowed) */
	bool ForGlobal(uint8 Key, EPTPerm& Out);
	bool ForAction(uint8 Action, EPTPerm& Out);
	/** EPTPlayerFlag bits a client may not use with this denied mask */
	uint8 DeniedPlayerFlags(uint64 Denied);
	/** menu texts (LOCTEXT key of a toggle, button row, slider or card title) that belong to a permission */
	bool ForMenuKey(const FString& TextKey, EPTPerm& Out);
}
