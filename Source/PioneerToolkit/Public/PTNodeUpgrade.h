#pragma once

#include "CoreMinimal.h"
#include "FGSaveInterface.h"
#include "Resources/FGItemDescriptor.h"
#include "Resources/FGResourceNode.h"
#include "Subsystem/ModSubsystem.h"
#include "PTNodeUpgrade.generated.h"

class AFGCharacterPlayer;

/** What happened when a node was changed (shown in the window and in the chat) */
UENUM()
enum class EPTNodeResult : uint8
{
	Done,
	NoNode,       // nothing usable looked at / not a node that can change
	NoCost,       // no cost defined for this node (cost file)
	AlreadyPure,
	AtOriginal,   // already impure, nothing lower
	MissingItems,
	NoSpace,      // refund does not fit in the inventory
	Locked        // all nodes impure / normal / pure is on: single nodes are not changed
};

USTRUCT()
struct PIONEERTOOLKIT_API FPTNodeItem
{
	GENERATED_BODY()

	UPROPERTY(SaveGame)
	TSubclassOf<UFGItemDescriptor> Item = nullptr;

	UPROPERTY(SaveGame)
	int32 Amount = 0;
};

/** One node changed by the toolkit; saved with the game */
USTRUCT()
struct PIONEERTOOLKIT_API FPTUpgradedNode
{
	GENERATED_BODY()

	UPROPERTY(SaveGame)
	TObjectPtr<AFGResourceNode> Node = nullptr;

	/** purity before the first upgrade (lowest it can go back to) */
	UPROPERTY(SaveGame)
	uint8 Original = RP_MAX;

	UPROPERTY(SaveGame)
	uint8 Current = RP_MAX;

	/** items that were really paid, per step: refunds come from these */
	UPROPERTY(SaveGame)
	TArray<FPTNodeItem> PaidToNormal;

	UPROPERTY(SaveGame)
	TArray<FPTNodeItem> PaidToPure;

	TArray<FPTNodeItem>& Paid(int32 Step) { return Step == 0 ? PaidToNormal : PaidToPure; }
};

/** Everything the window shows for one node */
struct FPTNodePreview
{
	bool bValid = false;
	/** all nodes impure / normal / pure is on: nothing can be changed (LockedPurity = that purity) */
	bool bLocked = false;
	EResourcePurity LockedPurity = RP_MAX;
	bool bHasCost = false;
	/** why there is no price for the next step (shown under "No upgrade cost", so a screenshot tells the cause) */
	FString NoCostReason;
	EResourcePurity Purity = RP_MAX;
	EResourcePurity Original = RP_MAX;
	// next step up
	bool bCanUpgrade = false;
	EResourcePurity UpPurity = RP_MAX;
	struct FLine { TSubclassOf<UFGItemDescriptor> Item; int32 Need = 0; int32 Have = 0; };
	TArray<FLine> Cost;
	bool bAffordable = false;
	/** below its own purity (downgraded before): the step back up is free */
	bool bFreeBackUp = false;
	// one step down
	bool bCanDowngrade = false;
	EResourcePurity DownPurity = RP_MAX;
	TArray<FPTNodeItem> Refund;
	bool bRefundFits = false;

	/** multiplayer: the server makes the preview for a joined client and sends it as bytes */
	void Serialize(FArchive& Ar);
};

/**
 * Node purity upgrades: look at a resource node (or a machine on it), press the key, pay items, the node goes up one
 * purity step. Downgrading gives back part of what was paid. Costs come from Saved/PioneerToolkit_NodeCosts.json.
 */
UCLASS()
class PIONEERTOOLKIT_API APTNodeUpgradeSubsystem : public AModSubsystem, public IFGSaveInterface
{
	GENERATED_BODY()

public:
	APTNodeUpgradeSubsystem();
	static APTNodeUpgradeSubsystem* Get(const UObject* WorldContext);

	// IFGSaveInterface
	virtual void PreSaveGame_Implementation(int32 SaveVersion, int32 GameVersion) override {}
	virtual void PostSaveGame_Implementation(int32 SaveVersion, int32 GameVersion) override {}
	virtual void PreLoadGame_Implementation(int32 SaveVersion, int32 GameVersion) override {}
	virtual void PostLoadGame_Implementation(int32 SaveVersion, int32 GameVersion) override;
	virtual void GatherDependencies_Implementation(TArray<UObject*>& OutDependentObjects) override {}
	virtual bool NeedTransform_Implementation() override { return false; }
	virtual bool ShouldSave_Implementation() const override { return true; }

	FPTNodePreview MakePreview(AFGResourceNode* Node, AFGCharacterPlayer* Character);
	EPTNodeResult Upgrade(AFGResourceNode* Node, AFGCharacterPlayer* Character);
	EPTNodeResult Downgrade(AFGResourceNode* Node, AFGCharacterPlayer* Character);
	bool HasCost(const AFGResourceNode* Node) const;

	/** reads the cost file again (writes the default one if it is missing); returns a short status line */
	FString ReloadCosts();
	static FString GetCostFilePath();

	/** node itself, its mesh, a miner / extractor / geothermal generator on it */
	static AFGResourceNode* ResolveNode(AActor* Actor);
	/** what the player looks at (the game's "use" target first, then a short trace) */
	static AFGResourceNode* FindLookedAtNode(AFGCharacterPlayer* Character);
	static bool CanChange(const AFGResourceNode* Node);

	static FText PurityName(EResourcePurity Purity);
	static FText ResultText(EPTNodeResult Result, bool bUp, EResourcePurity NewPurity);

	/** fired after every change (window refresh, look-at hint) */
	FSimpleMulticastDelegate OnChanged;

protected:
	virtual void BeginPlay() override;

private:
	struct FCost
	{
		int32 Kind = 0;      // 0 solid, 1 oil node, 2 resource well satellite, 3 geyser
		FName Resource;      // NAME_None = every resource of this kind
		TArray<TPair<FName, int32>> Steps[2];
	};

	FPTUpgradedNode* Find(const AFGResourceNode* Node);
	const FCost* FindCost(const AFGResourceNode* Node) const;
	bool GetStepCost(const AFGResourceNode* Node, int32 Step, TArray<FPTNodeItem>& Out);
	void GetRefund(FPTUpgradedNode& Entry, int32 Step, TArray<FPTNodeItem>& Out) const;
	void SetPurity(AFGResourceNode* Node, EResourcePurity Purity);
	void RestoreAll();
	TSubclassOf<UFGItemDescriptor> FindItemClass(FName Name);
	static int32 KindOf(const AFGResourceNode* Node);

	UPROPERTY(SaveGame)
	TArray<FPTUpgradedNode> Upgraded;

	TArray<FCost> Costs;
	float RefundShare = 0.5f;
	TMap<FName, TWeakObjectPtr<UClass>> ItemClassCache;
	/** resources (per kind and step) whose missing cost was already written to the log, so the window does not spam it */
	TSet<FString> NoCostLogged;
	/** the last load of the cost file was not valid JSON (old or default prices are used) */
	bool bCostFileBroken = false;
	/** what the last ReloadCosts did, step by step: shown in the window when no prices are loaded (GitHub issue #1) */
	struct FCostDiag
	{
		FString Path;           // absolute path of the cost file
		bool bExisted = false;  // file was there before the load
		bool bLoadOk = false;   // file could be read
		int32 Bytes = 0;        // characters read from the file
		bool bDefaults = false; // the built-in default prices were used as text
		FString Save;           // "-" not tried, "ok" or "FAILED"
		bool bParseOk = false;  // JSON could be read
		double Version = -1.0;  // "version" field, -1 = missing
		bool bNodes = false;    // "nodes" array found
		int32 NodesTotal = 0;
		int32 Accepted = 0;
		int32 Skipped = 0;
		FString FirstSkip;      // why the first line was skipped
		int32 Calls = 0;        // ReloadCosts calls since the world started
		double LastCallTime = 0.0;
		FString Result;
	} CostDiag;
	/** short technical summary of CostDiag for the window */
	FString CostDiagText() const;
	/** costs not loaded yet (window opened before the start timer ran, or the load failed): load them now */
	void EnsureCosts();
	FTimerHandle StartTimer;
	float StartWait = 0.f;
	uint64 StartWaitFrame = 0;
};
