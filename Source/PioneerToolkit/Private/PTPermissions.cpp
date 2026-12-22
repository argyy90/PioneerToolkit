#include "PTPermissions.h"
#include "PTRemoteCallObject.h"

#define LOCTEXT_NAMESPACE "PioneerToolkit"

namespace PTPerm
{
	const TArray<FInfo>& All()
	{
		// built on first use (texts need the localization to be up)
		static TArray<FInfo> List;
		if (List.Num() > 0) return List;
		auto Add = [](EPTPerm P, const TCHAR* Key, int32 Page, const FText& Group, const FText& Label)
		{
			FInfo I;
			I.Perm = P; I.Key = Key; I.Page = Page; I.Group = Group; I.Label = Label;
			List.Add(I);
		};
		const FText GFly = LOCTEXT("GrpFly", "Fly");
		const FText GPlayer = LOCTEXT("GrpPlayer", "Player");
		const FText GCombat = LOCTEXT("GrpCombat", "Combat");
		Add(EPTPerm::Fly, TEXT("fly"), PageMovement, GFly, LOCTEXT("Fly", "Fly"));
		Add(EPTPerm::NoClip, TEXT("noClip"), PageMovement, GFly, LOCTEXT("NoClip", "No clip"));
		Add(EPTPerm::Invincible, TEXT("invincible"), PageMovement, GPlayer, LOCTEXT("Invincible", "Invincible"));
		Add(EPTPerm::Heal, TEXT("heal"), PageMovement, GPlayer, LOCTEXT("Heal", "Heal me"));
		Add(EPTPerm::NoFallDamage, TEXT("noFallDamage"), PageMovement, GPlayer, LOCTEXT("NoFallDamage", "No fall damage"));
		Add(EPTPerm::NoRadiation, TEXT("noRadiation"), PageMovement, GPlayer, LOCTEXT("NoRadiation", "No radiation"));
		Add(EPTPerm::Hoverpack, TEXT("hoverpackRange"), PageMovement, GPlayer, LOCTEXT("Hoverpack", "Hoverpack")); // key: name from before 2.0.1
		Add(EPTPerm::OneHitKill, TEXT("oneHitKill"), PageMovement, GCombat, LOCTEXT("OneHitKill", "One hit kill (creatures)"));
		Add(EPTPerm::NoAmmo, TEXT("noAmmo"), PageMovement, GCombat, LOCTEXT("NoAmmo", "No ammo"));

		Add(EPTPerm::Teleport, TEXT("teleport"), PageTeleport, LOCTEXT("TabTeleport", "Teleport"), LOCTEXT("PermTeleport", "Teleport (saved locations, map, back)"));
		Add(EPTPerm::TeleportToPlayer, TEXT("teleportToPlayer"), PageTeleport, LOCTEXT("TabTeleport", "Teleport"), LOCTEXT("PermTpToPlayer", "Teleport to a player"));
		Add(EPTPerm::BringPlayer, TEXT("bringPlayer"), PageTeleport, LOCTEXT("TabTeleport", "Teleport"), LOCTEXT("PermBringPlayer", "Bring a player (they must accept)"));

		const FText GBuilding = LOCTEXT("GrpBuilding", "Building");
		const FText GProduction = LOCTEXT("GrpProduction", "Production");
		const FText GNodes = LOCTEXT("GrpNodes", "Resource nodes");
		Add(EPTPerm::NoCost, TEXT("noCost"), PageFactory, GBuilding, LOCTEXT("NoCost", "No cost"));
		Add(EPTPerm::BuildLength, TEXT("buildLength"), PageFactory, GBuilding, LOCTEXT("BeltUnlimited", "Unlimited length"));
		Add(EPTPerm::StubbyLifts, TEXT("stubbyLifts"), PageFactory, GBuilding, LOCTEXT("StubbyLifts", "Stubby lifts"));
		Add(EPTPerm::Blueprints, TEXT("blueprints"), PageFactory, LOCTEXT("GrpBlueprints", "Blueprints"), LOCTEXT("PermBlueprints", "Load new blueprints"));
		Add(EPTPerm::NoPower, TEXT("noPower"), PageFactory, GProduction, LOCTEXT("NoPower", "No power"));
		Add(EPTPerm::NoFuel, TEXT("noFuel"), PageFactory, GProduction, LOCTEXT("NoFuel", "No fuel"));
		Add(EPTPerm::SinkEverything, TEXT("sinkEverything"), PageFactory, GProduction, LOCTEXT("SinkEverything", "Sink everything (AWESOME Sink)"));
		Add(EPTPerm::DepotUpload, TEXT("depotUpload"), PageFactory, GProduction, LOCTEXT("PermDepotUpload", "Depot upload speed"));
		Add(EPTPerm::AllNodes, TEXT("allNodes"), PageFactory, GNodes, LOCTEXT("PermAllNodes", "All nodes impure / normal / pure"));
		Add(EPTPerm::NodeUpgrade, TEXT("nodeUpgrade"), PageFactory, GNodes, LOCTEXT("NodeUpgradeToggle", "Node Upgrade"));
		Add(EPTPerm::FillTrash, TEXT("fillTrash"), PageFactory, LOCTEXT("GrpFillTrash", "Fill / trash"), LOCTEXT("PermFillTrash", "Fill / trash buttons"));
		Add(EPTPerm::MassUpgrade, TEXT("massUpgrade"), PageFactory, LOCTEXT("GrpMassUpgrade", "Mass upgrade"), LOCTEXT("MassUpgradeTool", "Mass upgrade tool"));
		Add(EPTPerm::Vehicles, TEXT("vehicles"), PageFactory, LOCTEXT("GrpVehicles", "Vehicles"), LOCTEXT("PermVehicles", "Vehicle and train options"));

		Add(EPTPerm::ResearchTime, TEXT("researchTime"), PageResearch, LOCTEXT("GrpResearchTime", "Research time"), LOCTEXT("PermResearchTime", "Research times (no research time, hard drive time)"));
		Add(EPTPerm::Unlock, TEXT("unlock"), PageResearch, LOCTEXT("GrpUnlock", "Unlock"), LOCTEXT("PermUnlock", "Unlock and unresearch (menu, MAM and HUB buttons)"));

		const FText GSlots = LOCTEXT("GrpSlots", "Inventory");
		Add(EPTPerm::GiveItems, TEXT("giveItems"), PageItems, LOCTEXT("GrpItemList", "Items"), LOCTEXT("PermGiveItems", "Give items"));
		Add(EPTPerm::InventorySlots, TEXT("inventorySlots"), PageItems, GSlots, LOCTEXT("PermInventorySlots", "Add inventory slots"));
		Add(EPTPerm::TrashEverything, TEXT("trashEverything"), PageItems, GSlots, LOCTEXT("TrashEverything", "Trash everything (trash can destroys any item)"));
		Add(EPTPerm::ClearInventory, TEXT("clearInventory"), PageItems, GSlots, LOCTEXT("PermClearInventory", "Clear inventory button"));

		Add(EPTPerm::TimeOfDay, TEXT("timeOfDay"), PageWorld, LOCTEXT("GrpTime", "Time"), LOCTEXT("PermTimeOfDay", "Change and pause the time of day"));
		Add(EPTPerm::GameSpeed, TEXT("gameSpeed"), PageWorld, LOCTEXT("GrpGame", "Game"), LOCTEXT("GameSpeedOn", "Speed up the game"));
		Add(EPTPerm::Weather, TEXT("weather"), PageWorld, LOCTEXT("GrpWeather", "Weather"), LOCTEXT("PermWeather", "Change the weather"));

		const FText GIris = LOCTEXT("PermGrpIris", "Iris look");
		Add(EPTPerm::IrisModel, TEXT("irisModel"), PageIris, GIris, LOCTEXT("PermIrisModel", "Iris model (seen by the others)"));
		Add(EPTPerm::IrisMask, TEXT("irisMask"), PageIris, GIris, LOCTEXT("IrisPioneerMask", "Pioneer mask"));
		Add(EPTPerm::IrisHideEquipment, TEXT("irisHideEquipment"), PageIris, GIris, LOCTEXT("PermIrisHide", "Hide gas mask, jetpack and blade runners"));
		Add(EPTPerm::IrisWings, TEXT("irisWings"), PageIris, GIris, LOCTEXT("PermIrisWings", "Wings (seen by the others)"));
		// what acts on the whole world (machines, nodes, research, time...): it cannot be on for one player only
		static const EPTPerm World[] = { EPTPerm::BuildLength, EPTPerm::StubbyLifts, EPTPerm::Blueprints, EPTPerm::DepotUpload,
			EPTPerm::NoPower, EPTPerm::NoFuel, EPTPerm::SinkEverything, EPTPerm::AllNodes, EPTPerm::NodeUpgrade, EPTPerm::FillTrash,
			EPTPerm::Vehicles, EPTPerm::ResearchTime, EPTPerm::Unlock, EPTPerm::TrashEverything, EPTPerm::TimeOfDay,
			EPTPerm::GameSpeed, EPTPerm::Weather };
		for (FInfo& I : List) for (EPTPerm W : World) if (I.Perm == W) I.bWorld = true;
		return List;
	}

	const FInfo* Find(EPTPerm Perm)
	{
		for (const FInfo& I : All()) if (I.Perm == Perm) return &I;
		return nullptr;
	}

	const FInfo* FindByKey(const FString& Key)
	{
		for (const FInfo& I : All()) if (Key.Equals(I.Key, ESearchCase::IgnoreCase)) return &I;
		return nullptr;
	}

	FText PageName(int32 Page)
	{
		switch (Page)
		{
		case PageMovement: return LOCTEXT("TabMovement", "Movement & Player");
		case PageTeleport: return LOCTEXT("TabTeleport", "Teleport");
		case PageFactory: return LOCTEXT("TabFactory", "Factory");
		case PageResearch: return LOCTEXT("TabResearch", "Research");
		case PageItems: return LOCTEXT("TabItems", "Items");
		case PageWorld: return LOCTEXT("TabWorld", "World");
		default: return LOCTEXT("PermGrpIris", "Iris look");
		}
	}

	FString PageIcon(int32 Page)
	{
		static const TCHAR* Icons[] = { TEXT("movement"), TEXT("teleport"), TEXT("factory"), TEXT("research"), TEXT("items"), TEXT("world"), TEXT("iris") };
		return Page >= 0 && Page < NumPages ? Icons[Page] : TEXT("settings");
	}

	bool ForGlobal(uint8 Key, EPTPerm& Out)
	{
		switch ((EPTGlobal)Key)
		{
		case EPTGlobal::NoCost: Out = EPTPerm::NoCost; return true;
		case EPTGlobal::NoPower: Out = EPTPerm::NoPower; return true;
		case EPTGlobal::NoFuel: Out = EPTPerm::NoFuel; return true;
		case EPTGlobal::GameSpeedActive:
		case EPTGlobal::GameSpeed: Out = EPTPerm::GameSpeed; return true;
		case EPTGlobal::Weather: Out = EPTPerm::Weather; return true;
		case EPTGlobal::TimeOfDayPaused:
		case EPTGlobal::TimeOfDayHours: Out = EPTPerm::TimeOfDay; return true;
		case EPTGlobal::NoResearchTime:
		case EPTGlobal::HardDriveTime: Out = EPTPerm::ResearchTime; return true;
		case EPTGlobal::SinkEverything: Out = EPTPerm::SinkEverything; return true;
		case EPTGlobal::TrashEverything: Out = EPTPerm::TrashEverything; return true;
		case EPTGlobal::BeltLengthUnlimited:
		case EPTGlobal::LengthType: Out = EPTPerm::BuildLength; return true;
		case EPTGlobal::StubbyLifts: Out = EPTPerm::StubbyLifts; return true;
		case EPTGlobal::DepotUploadFast:
		case EPTGlobal::DepotUploadTier: Out = EPTPerm::DepotUpload; return true;
		case EPTGlobal::VehicleOption:
		case EPTGlobal::TrainStationsRun: Out = EPTPerm::Vehicles; return true;
		case EPTGlobal::AllNodesPurity: Out = EPTPerm::AllNodes; return true;
		case EPTGlobal::NodeUpgradeEnabled: Out = EPTPerm::NodeUpgrade; return true;
		case EPTGlobal::InfButtons: Out = EPTPerm::FillTrash; return true;
		case EPTGlobal::UnlockButtons: Out = EPTPerm::Unlock; return true;
		default: return false;
		}
	}

	bool ForAction(uint8 Action, EPTPerm& Out)
	{
		switch ((EPTAction)Action)
		{
		case EPTAction::CompleteMilestone:
		case EPTAction::AllMilestones:
		case EPTAction::AllResearch:
		case EPTAction::AllAlternates:
		case EPTAction::AllAwesomeShop:
		case EPTAction::BlueprintDesigners:
		case EPTAction::UnlockSchematic:
		case EPTAction::UnresearchSchematic:
		case EPTAction::UnlockResearchTree: Out = EPTPerm::Unlock; return true;
		case EPTAction::GiveItem: Out = EPTPerm::GiveItems; return true;
		case EPTAction::AddInventorySlots: Out = EPTPerm::InventorySlots; return true;
		case EPTAction::ReloadBlueprints: Out = EPTPerm::Blueprints; return true;
		case EPTAction::ClearInventory: Out = EPTPerm::ClearInventory; return true;
		case EPTAction::Heal: Out = EPTPerm::Heal; return true;
		case EPTAction::ClearFillTrash: return false; // stopping always works
		default: return false;
		}
	}

	uint8 DeniedPlayerFlags(uint64 Denied)
	{
		uint8 Flags = 0;
		if (Denied & Bit(EPTPerm::NoFallDamage)) Flags |= EPTPlayerFlag::NoFallDamage;
		if (Denied & Bit(EPTPerm::NoRadiation)) Flags |= EPTPlayerFlag::NoRadiation;
		if (Denied & Bit(EPTPerm::OneHitKill)) Flags |= EPTPlayerFlag::OneHitKill;
		if (Denied & Bit(EPTPerm::NoAmmo)) Flags |= EPTPlayerFlag::NoAmmo;
		if (Denied & Bit(EPTPerm::Hoverpack)) Flags |= EPTPlayerFlag::Hoverpack | EPTPlayerFlag::HoverpackNoDrift;
		return Flags;
	}

	bool ForMenuKey(const FString& TextKey, EPTPerm& Out)
	{
		static TMap<FString, EPTPerm> Keys;
		if (Keys.Num() == 0)
		{
			Keys.Add(TEXT("Fly"), EPTPerm::Fly);
			Keys.Add(TEXT("NoClip"), EPTPerm::NoClip);
			Keys.Add(TEXT("Invincible"), EPTPerm::Invincible);
			Keys.Add(TEXT("Heal"), EPTPerm::Heal);
			Keys.Add(TEXT("NoFallDamage"), EPTPerm::NoFallDamage);
			Keys.Add(TEXT("NoRadiation"), EPTPerm::NoRadiation);
			Keys.Add(TEXT("Hoverpack"), EPTPerm::Hoverpack);
			Keys.Add(TEXT("OneHitKill"), EPTPerm::OneHitKill);
			Keys.Add(TEXT("NoAmmo"), EPTPerm::NoAmmo);
			Keys.Add(TEXT("GrpTeleports"), EPTPerm::Teleport);
			Keys.Add(TEXT("GrpPosition"), EPTPerm::Teleport);
			Keys.Add(TEXT("TpBackLabel"), EPTPerm::Teleport);
			Keys.Add(TEXT("TpPlayerGo"), EPTPerm::TeleportToPlayer);
			Keys.Add(TEXT("TpPlayerBring"), EPTPerm::BringPlayer);
			Keys.Add(TEXT("NoCost"), EPTPerm::NoCost);
			Keys.Add(TEXT("BeltUnlimited"), EPTPerm::BuildLength);
			Keys.Add(TEXT("StubbyLifts"), EPTPerm::StubbyLifts);
			Keys.Add(TEXT("BpReloadLabel"), EPTPerm::Blueprints);
			Keys.Add(TEXT("DepotUploadPrefix"), EPTPerm::DepotUpload);
			Keys.Add(TEXT("NoPower"), EPTPerm::NoPower);
			Keys.Add(TEXT("NoFuel"), EPTPerm::NoFuel);
			Keys.Add(TEXT("SinkEverything"), EPTPerm::SinkEverything);
			Keys.Add(TEXT("AllNodesPrefix"), EPTPerm::AllNodes);
			Keys.Add(TEXT("NodeUpgradeToggle"), EPTPerm::NodeUpgrade);
			Keys.Add(TEXT("InfButtons"), EPTPerm::FillTrash);
			Keys.Add(TEXT("MassUpgradeTool"), EPTPerm::MassUpgrade);
			Keys.Add(TEXT("MassUpgradeGive"), EPTPerm::MassUpgrade);
			Keys.Add(TEXT("GrpVehicles"), EPTPerm::Vehicles);
			Keys.Add(TEXT("TrainStationsRun"), EPTPerm::Vehicles);
			Keys.Add(TEXT("NoResearchTime"), EPTPerm::ResearchTime);
			Keys.Add(TEXT("HddTime"), EPTPerm::ResearchTime);
			Keys.Add(TEXT("UnlockButtonsToggle"), EPTPerm::Unlock);
			Keys.Add(TEXT("GrpUnlock"), EPTPerm::Unlock);
			Keys.Add(TEXT("GrpItemList"), EPTPerm::GiveItems);
			Keys.Add(TEXT("TrashEverything"), EPTPerm::TrashEverything);
			Keys.Add(TEXT("ClearInvToggle"), EPTPerm::ClearInventory);
			Keys.Add(TEXT("TimeOfDay"), EPTPerm::TimeOfDay);
			Keys.Add(TEXT("PauseTime"), EPTPerm::TimeOfDay);
			Keys.Add(TEXT("GameSpeedOn"), EPTPerm::GameSpeed);
			Keys.Add(TEXT("GameSpeedValue"), EPTPerm::GameSpeed);
			Keys.Add(TEXT("GrpWeather"), EPTPerm::Weather);
			Keys.Add(TEXT("IrisPioneerMask"), EPTPerm::IrisMask);
		}
		if (const EPTPerm* P = Keys.Find(TextKey)) { Out = *P; return true; }
		return false;
	}
}

#undef LOCTEXT_NAMESPACE
