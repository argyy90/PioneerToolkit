#include "PTNodeUpgrade.h"
#include "PTCompat.h"
#include "Misc/App.h"

#include "Buildables/FGBuildableGeneratorGeoThermal.h"
#include "Buildables/FGBuildableResourceExtractorBase.h"
#include "CollisionQueryParams.h"
#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "FGCharacterPlayer.h"
#include "FGInventoryComponent.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Resources/FGResourceNodeBase.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Subsystem/SubsystemActorManager.h"
#include "TimerManager.h"
#include "UObject/UObjectIterator.h"

#include "PTGameAccess.h"
#include "PTLog.h"
#include "PTNodeUpgradeUI.h"
#include "PTPerf.h"
#include "PTSubsystem.h"
#include "PTSafeFile.h"
#include "GameFramework/PlayerController.h"
#include "PTPermissions.h"
#include "Resources/FGResourceNode.h"

#define LOCTEXT_NAMESPACE "PTNodeUpgrade"

namespace
{
	/**
	 * Default prices, written to Saved/PioneerToolkit_NodeCosts.json when it does not exist.
	 * kind: solid (ore nodes), oil (crude oil nodes), well (resource well satellites), geyser.
	 * resource "" = every node of that kind without its own line. Amounts per step; several items per step are fine.
	 */
	const TCHAR* const NuDefaultCosts = TEXT(R"PTJSON({
	"version": 2,
	"refundPercent": 50,
	"nodes": [
		{ "kind": "solid",  "resource": "Desc_OreIron_C",     "toNormal": { "Desc_IronPlate_C": 450 },            "toPure": { "Desc_IronPlateReinforced_C": 150 } },
		{ "kind": "solid",  "resource": "Desc_OreCopper_C",   "toNormal": { "Desc_CopperSheet_C": 340 },          "toPure": { "Desc_CopperSheet_C": 900 } },
		{ "kind": "solid",  "resource": "Desc_Stone_C",       "toNormal": { "Desc_Cement_C": 225 },               "toPure": { "Desc_Cement_C": 600 } },
		{ "kind": "solid",  "resource": "Desc_Coal_C",        "toNormal": { "Desc_SteelIngot_C": 340 },           "toPure": { "Desc_SteelPlate_C": 225 } },
		{ "kind": "solid",  "resource": "Desc_OreGold_C",     "toNormal": { "Desc_GoldIngot_C": 133 },            "toPure": { "Desc_HighSpeedWire_C": 1700 } },
		{ "kind": "solid",  "resource": "Desc_RawQuartz_C",   "toNormal": { "Desc_Silica_C": 670 },               "toPure": { "Desc_QuartzCrystal_C": 600 } },
		{ "kind": "solid",  "resource": "Desc_Sulfur_C",      "toNormal": { "Desc_Gunpowder_C": 400 },            "toPure": { "Desc_CompactedCoal_C": 500 } },
		{ "kind": "solid",  "resource": "Desc_OreBauxite_C",  "toNormal": { "Desc_AluminumIngot_C": 530 },        "toPure": { "Desc_AluminumCasing_C": 900 } },
		{ "kind": "solid",  "resource": "Desc_OreUranium_C",  "toNormal": { "Desc_SteelPlateReinforced_C": 5 },   "toPure": { "Desc_ElectromagneticControlRod_C": 12 } },
		{ "kind": "solid",  "resource": "Desc_SAM_C",         "toNormal": { "Desc_SAMIngot_C": 50 },              "toPure": { "Desc_SAMFluctuator_C": 28 } },
		{ "kind": "oil",    "resource": "Desc_LiquidOil_C",   "toNormal": { "Desc_Plastic_C": 270 },              "toPure": { "Desc_Rubber_C": 670 } },
		{ "kind": "well",   "resource": "Desc_LiquidOil_C",   "toNormal": { "Desc_Plastic_C": 200 },              "toPure": { "Desc_Rubber_C": 500 } },
		{ "kind": "well",   "resource": "Desc_Water_C",       "toNormal": { "Desc_SteelPipe_C": 100 },            "toPure": { "Desc_SteelPlate_C": 95 } },
		{ "kind": "well",   "resource": "Desc_NitrogenGas_C", "toNormal": { "Desc_AluminumCasing_C": 270 },       "toPure": { "Desc_AluminumCasing_C": 680 } },
		{ "kind": "geyser", "resource": "",                   "toNormal": { "Desc_Stator_C": 30 },                "toPure": { "Desc_Motor_C": 20 } }
	]
}
)PTJSON");
	constexpr int32 NuCostVersion = 2;

	constexpr float NuLookDistance = 2000.f; // cm

	bool NuIsPurity(uint8 P) { return P == RP_Inpure || P == RP_Normal || P == RP_Pure; }
	EResourcePurity NuUp(EResourcePurity P) { return P == RP_Inpure ? RP_Normal : RP_Pure; }
	EResourcePurity NuDown(EResourcePurity P) { return P == RP_Pure ? RP_Normal : RP_Inpure; }
	/** purity forced by all nodes impure / normal / pure, -1 = off. While on, single nodes are not changed: the
	    originals the toolkit restores later would no longer match, and paid upgrades would be overwritten. */
	int32 NuLockedPurity(const UObject* Context)
	{
		const APTSubsystem* S = APTSubsystem::Get(Context);
		return S ? S->GetAllNodesPurity() : -1;
	}
	/** step 0 = impure -> normal, step 1 = normal -> pure */
	int32 NuStepUpFrom(EResourcePurity P) { return P == RP_Inpure ? 0 : P == RP_Normal ? 1 : INDEX_NONE; }
	int32 NuStepDownFrom(EResourcePurity P) { return P == RP_Pure ? 1 : P == RP_Normal ? 0 : INDEX_NONE; }

	TArray<FInventoryStack> NuToStacks(const TArray<FPTNodeItem>& Items)
	{
		TArray<FInventoryStack> Stacks;
		for (const FPTNodeItem& I : Items)
		{
			if (!I.Item || I.Amount <= 0) continue;
			const int32 StackSize = FMath::Max(1, UFGItemDescriptor::GetStackSize(I.Item));
			for (int32 Left = I.Amount; Left > 0; Left -= StackSize) Stacks.Emplace(FMath::Min(Left, StackSize), I.Item);
		}
		return Stacks;
	}
}

APTNodeUpgradeSubsystem::APTNodeUpgradeSubsystem()
{
	PrimaryActorTick.bCanEverTick = false;
	ReplicationPolicy = ESubsystemReplicationPolicy::SpawnOnServer;
}

APTNodeUpgradeSubsystem* APTNodeUpgradeSubsystem::Get(const UObject* WorldContext)
{
	UWorld* World = WorldContext && GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	USubsystemActorManager* Manager = World ? World->GetSubsystem<USubsystemActorManager>() : nullptr;
	return Manager ? Manager->GetSubsystemActor<APTNodeUpgradeSubsystem>() : nullptr;
}

void APTNodeUpgradeSubsystem::BeginPlay()
{
	Super::BeginPlay();
	// costs (looks through all item classes) and saved purities once the level is fully loaded: no work while the
	// engine still loads in the background (suspect for the rare loading crash)
	StartWait = 0.f;
	StartWaitFrame = 0;
	GetWorldTimerManager().SetTimer(StartTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		// a timer that missed several 0.1 s steps (one loading frame of several seconds) runs that many times in one
		// frame: only the first call of a frame counts, and at most 0.1 s (see APTSubsystem::Tick)
		if (GFrameCounter == StartWaitFrame) return;
		StartWaitFrame = GFrameCounter;
		// each run counts its own 0.1 s (not the frame time: at 60 FPS that made the "15 s" last about 90 s, and the
		// window opened in that time had no prices, GitHub issue #1)
		StartWait += 0.1f;
		if (IsAsyncLoading() && StartWait < 15.f) return;
		if (IsAsyncLoading()) UE_LOG(LogPioneerToolkit, Warning, TEXT("Node upgrade: background loading still running after %.0f s, loading prices anyway"), StartWait);
		// clearing the timer frees this lambda (and its captured "this") while it still runs:
		// keep the pointer on the stack first and touch nothing of the lambda afterwards
		APTNodeUpgradeSubsystem* Self = this;
		Self->GetWorldTimerManager().ClearTimer(Self->StartTimer);
		// load outside UE_LOG: it skips its arguments when the log category is turned down, and then no prices
		// were ever loaded (GitHub issue #1)
		const FString CostStatus = Self->ReloadCosts();
		UE_LOG(LogPioneerToolkit, Display, TEXT("Node upgrade: %s"), *CostStatus);
		Self->RestoreAll();
	}), 0.1f, true);
}

void APTNodeUpgradeSubsystem::PostLoadGame_Implementation(int32 SaveVersion, int32 GameVersion)
{
	const int32 Before = Upgraded.Num();
	Upgraded.RemoveAll([](const FPTUpgradedNode& E) { return !IsValid(E.Node) || !NuIsPurity(E.Original) || !NuIsPurity(E.Current); });
	UE_LOG(LogPioneerToolkit, Display, TEXT("Node upgrade: %d upgraded nodes loaded (%d dropped)"), Upgraded.Num(), Before - Upgraded.Num());
}

void APTNodeUpgradeSubsystem::RestoreAll()
{
	// all nodes impure / normal / pure is on: every node keeps that purity; the upgraded purities are part of the
	// originals it restores when it is turned off
	if (NuLockedPurity(this) >= 0) return;
	TSet<AFGResourceNode*> Changed;
	for (const FPTUpgradedNode& E : Upgraded)
	{
		if (!IsValid(E.Node) || E.Node->GetResourcePurity() == (EResourcePurity)E.Current) continue;
		E.Node->SetResourcePurityOverride((EResourcePurity)E.Current);
		E.Node->FlushNetDormancy(); // multiplayer: nodes are dormant, send the new purity
		E.Node->ForceNetUpdate();
		Changed.Add(E.Node);
	}
	if (Changed.Num() > 0) FPTGameAccess::RefreshBuildingsOn(GetWorld(), Changed);
}

// ---------------------------------------------------------------- costs

FString APTNodeUpgradeSubsystem::GetCostFilePath()
{
	return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("PioneerToolkit_NodeCosts.json"));
}

FString APTNodeUpgradeSubsystem::ReloadCosts()
{
	const FString Path = GetCostFilePath();
	// every step is recorded in CostDiag: the window shows it when no prices end up loaded (GitHub issue #1)
	FCostDiag& D = CostDiag;
	const int32 Calls = D.Calls + 1;
	D = FCostDiag();
	D.Calls = Calls;
	D.LastCallTime = GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.0;
	D.Path = FPaths::ConvertRelativePathToFull(Path);
	D.Save = TEXT("-");
	D.bExisted = IFileManager::Get().FileExists(*Path);
	FString Text;
	const PTSafeFile::EResult Loaded = PTSafeFile::LoadText(Path, Text);
	D.bLoadOk = Loaded == PTSafeFile::EResult::Ok;
	D.Bytes = D.bLoadOk ? Text.Len() : 0;
	if (Loaded == PTSafeFile::EResult::Unreadable)
	{
		// the player's file is there but in use: never written over; the prices we have stay, else the defaults for now
		if (Costs.Num() > 0) return D.Result = FString::Printf(TEXT("%s could not be read, the old prices are kept"), *FPaths::GetCleanFilename(Path));
		Text = NuDefaultCosts;
		D.bDefaults = true;
		D.Save = TEXT("skipped (file could not be read)");
	}
	else if (!D.bLoadOk)
	{
		Text = NuDefaultCosts;
		D.bDefaults = true;
		D.Save = PTSafeFile::SaveText(Path, Text) ? TEXT("ok") : TEXT("FAILED");
	}
	TSharedPtr<FJsonObject> Root;
	// a file from an older version of the default prices: replaced by the current defaults (the old one is kept as .old)
	{
		TSharedPtr<FJsonObject> Probe;
		double Version = 0.0;
		if (FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Probe) && Probe.IsValid()
			&& (!Probe->TryGetNumberField(TEXT("version"), Version) || Version < NuCostVersion))
		{
			// only replaced once the old file is safely kept as .old
			if (PTSafeFile::SaveText(Path + TEXT(".old"), Text))
			{
				Text = NuDefaultCosts;
				D.bDefaults = true;
				D.Save = PTSafeFile::SaveText(Path, Text) ? TEXT("ok (old version replaced)") : TEXT("FAILED (old version)");
			}
			else
			{
				D.Save = TEXT("FAILED (.old backup), old version kept");
			}
		}
	}
	bCostFileBroken = false;
	D.bParseOk = FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) && Root.IsValid();
	if (!D.bParseOk)
	{
		bCostFileBroken = true;
		// broken file: keep the prices we have (or the defaults on the first load)
		if (Costs.Num() == 0)
		{
			Root.Reset();
			FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(FString(NuDefaultCosts)), Root);
			D.bDefaults = true;
		}
		if (!Root.IsValid()) return D.Result = TEXT("cost file could not be read");
		if (Costs.Num() > 0) return D.Result = FString::Printf(TEXT("%s is not valid JSON, the old prices are kept"), *FPaths::GetCleanFilename(Path));
	}
	if (!Root->TryGetNumberField(TEXT("version"), D.Version)) D.Version = -1.0;
	// valid JSON but no "nodes" list (e.g. edited by hand): the prices we have stay
	if (!Root->HasTypedField<EJson::Array>(TEXT("nodes")) && Costs.Num() > 0)
	{
		D.bNodes = false;
		return D.Result = FString::Printf(TEXT("%s has no \"nodes\" list, the old prices are kept"), *FPaths::GetCleanFilename(Path));
	}

	TArray<FCost> NewCosts;
	double Percent = 50.0;
	Root->TryGetNumberField(TEXT("refundPercent"), Percent);
	const TArray<TSharedPtr<FJsonValue>>* Nodes = nullptr;
	int32 Unknown = 0;
	auto Skip = [&D](const FString& Why) { if (D.Skipped++ == 0) D.FirstSkip = Why; };
	D.bNodes = Root->TryGetArrayField(TEXT("nodes"), Nodes) && Nodes;
	if (D.bNodes)
	{
		D.NodesTotal = Nodes->Num();
		for (const TSharedPtr<FJsonValue>& V : *Nodes)
		{
			const TSharedPtr<FJsonObject> O = V.IsValid() && V->Type == EJson::Object ? V->AsObject() : nullptr;
			if (!O.IsValid()) { Skip(TEXT("line is not an object")); continue; }
			FCost C;
			FString Kind;
			if (!O->TryGetStringField(TEXT("kind"), Kind)) { Skip(TEXT("no \"kind\" text")); continue; }
			Kind = Kind.ToLower();
			C.Kind = Kind == TEXT("solid") ? 0 : Kind == TEXT("oil") ? 1 : Kind == TEXT("well") ? 2 : Kind == TEXT("geyser") ? 3 : -1;
			if (C.Kind < 0) { Skip(FString::Printf(TEXT("unknown kind '%s'"), *Kind)); continue; }
			FString Res;
			O->TryGetStringField(TEXT("resource"), Res);
			C.Resource = Res.IsEmpty() ? NAME_None : FName(*Res);
			const TCHAR* StepNames[2] = { TEXT("toNormal"), TEXT("toPure") };
			for (int32 Step = 0; Step < 2; ++Step)
			{
				const TSharedPtr<FJsonObject>* Items = nullptr;
				if (!O->TryGetObjectField(StepNames[Step], Items) || !Items) continue;
				for (const TPair<FString, TSharedPtr<FJsonValue>>& It : (*Items)->Values)
				{
					const int32 Amount = It.Value.IsValid() ? (int32)It.Value->AsNumber() : 0;
					if (Amount <= 0) continue;
					C.Steps[Step].Emplace(FName(*It.Key), Amount);
					if (!FindItemClass(FName(*It.Key))) ++Unknown;
				}
			}
			NewCosts.Add(MoveTemp(C));
			++D.Accepted;
		}
	}
	Costs = MoveTemp(NewCosts);
	RefundShare = FMath::Clamp((float)Percent / 100.f, 0.f, 1.f);
	OnChanged.Broadcast();
	D.Result = FString::Printf(TEXT("%d cost lines, refund %.0f %%%s"), Costs.Num(), RefundShare * 100.f,
		Unknown > 0 ? *FString::Printf(TEXT(", %d unknown item names"), Unknown) : TEXT(""));
	if (Costs.Num() == 0) UE_LOG(LogPioneerToolkit, Warning, TEXT("Node upgrade: no prices loaded: %s"), *CostDiagText());
	return D.Result;
}

FString APTNodeUpgradeSubsystem::CostDiagText() const
{
	const FCostDiag& D = CostDiag;
	FString S = FString::Printf(TEXT("path=%s existed=%s load=%s(%d) defaults=%s save=%s parse=%s version=%s nodes=%s accepted=%d skipped=%d"),
		*D.Path, D.bExisted ? TEXT("yes") : TEXT("no"), D.bLoadOk ? TEXT("ok") : TEXT("fail"), D.Bytes,
		D.bDefaults ? TEXT("yes") : TEXT("no"), *D.Save, D.bParseOk ? TEXT("ok") : TEXT("FAILED"),
		D.Version < 0.0 ? TEXT("none") : *FString::Printf(TEXT("%g"), D.Version),
		D.bNodes ? *FString::FromInt(D.NodesTotal) : TEXT("missing"), D.Accepted, D.Skipped);
	if (!D.FirstSkip.IsEmpty()) S += FString::Printf(TEXT(" (first: %s)"), *D.FirstSkip);
	S += FString::Printf(TEXT(" calls=%d at %.0fs"), D.Calls, D.LastCallTime);
	if (D.Calls == 0) S += TEXT(" - ReloadCosts never ran");
	if (D.bDefaults && D.Accepted == 0) S += TEXT(" - BUG: the built-in default prices gave 0 lines, please report");
	return S;
}

void APTNodeUpgradeSubsystem::EnsureCosts()
{
	if (Costs.Num() > 0) return;
	// load outside UE_LOG (see BeginPlay): a turned-down log category would skip the load
	const FString CostStatus = ReloadCosts();
	UE_LOG(LogPioneerToolkit, Warning, TEXT("Node upgrade: no costs loaded yet, loading now: %s"), *CostStatus);
}

TSubclassOf<UFGItemDescriptor> APTNodeUpgradeSubsystem::FindItemClass(FName Name)
{
	if (Name.IsNone()) return nullptr;
	if (const TWeakObjectPtr<UClass>* Cached = ItemClassCache.Find(Name))
	{
		if (Cached->IsValid()) return Cached->Get();
	}
	for (TObjectIterator<UClass> It; It; ++It)
	{
		if (It->GetFName() == Name && It->IsChildOf(UFGItemDescriptor::StaticClass()) && !It->HasAnyClassFlags(CLASS_NewerVersionExists))
		{
			ItemClassCache.Add(Name, *It);
			return *It;
		}
	}
	return nullptr;
}

int32 APTNodeUpgradeSubsystem::KindOf(const AFGResourceNode* Node)
{
	if (!Node) return -1;
	switch (Node->GetResourceNodeType())
	{
	case EResourceNodeType::Node: return Node->GetResourceForm() == EResourceForm::RF_SOLID ? 0 : 1;
	case EResourceNodeType::FrackingSatellite: return 2;
	case EResourceNodeType::Geyser: return 3;
	default: return -1;
	}
}

const APTNodeUpgradeSubsystem::FCost* APTNodeUpgradeSubsystem::FindCost(const AFGResourceNode* Node) const
{
	const int32 Kind = KindOf(Node);
	if (Kind < 0) return nullptr;
	const UClass* Res = Node->GetResourceClass();
	const FName ResName = Res ? Res->GetFName() : NAME_None;
	const FCost* Any = nullptr;
	for (const FCost& C : Costs)
	{
		if (C.Kind != Kind) continue;
		if (!C.Resource.IsNone() && C.Resource == ResName) return &C; // own line wins
		if (C.Resource.IsNone() && !Any) Any = &C;
	}
	return Any;
}

bool APTNodeUpgradeSubsystem::HasCost(const AFGResourceNode* Node) const
{
	return FindCost(Node) != nullptr;
}

bool APTNodeUpgradeSubsystem::GetStepCost(const AFGResourceNode* Node, int32 Step, TArray<FPTNodeItem>& Out)
{
	Out.Reset();
	const FCost* C = FindCost(Node);
	if (!C || Step < 0 || Step > 1 || C->Steps[Step].Num() == 0) return false;
	for (const TPair<FName, int32>& P : C->Steps[Step])
	{
		FPTNodeItem I;
		I.Item = FindItemClass(P.Key);
		I.Amount = P.Value;
		if (!I.Item) { Out.Reset(); return false; }
		Out.Add(I);
	}
	return true;
}

void APTNodeUpgradeSubsystem::GetRefund(FPTUpgradedNode& Entry, int32 Step, TArray<FPTNodeItem>& Out) const
{
	Out.Reset();
	for (const FPTNodeItem& P : Entry.Paid(Step))
	{
		FPTNodeItem I;
		I.Item = P.Item;
		I.Amount = FMath::Clamp(FMath::FloorToInt((double)P.Amount * RefundShare), 0, P.Amount);
		if (I.Item && I.Amount > 0) Out.Add(I);
	}
}

// ---------------------------------------------------------------- nodes

bool APTNodeUpgradeSubsystem::CanChange(const AFGResourceNode* Node)
{
	if (PTCompat::IsOff(EPTCompat::NodePurity)) return false; // game update protection
	return IsValid(Node) && KindOf(Node) >= 0 && NuIsPurity((uint8)Node->GetResourcePurity());
}

AFGResourceNode* APTNodeUpgradeSubsystem::ResolveNode(AActor* Actor)
{
	if (!IsValid(Actor) || PTCompat::IsOff(EPTCompat::NodePurity)) return nullptr; // game update protection
	AFGResourceNode* Node = Cast<AFGResourceNode>(Actor);
	if (!Node)
	{
		if (const AFGNodeMeshActor* Mesh = Cast<AFGNodeMeshActor>(Actor)) Node = Cast<AFGResourceNode>(Mesh->mNodeActor.Get());
		else if (const AFGBuildableResourceExtractorBase* Extractor = Cast<AFGBuildableResourceExtractorBase>(Actor)) Node = Cast<AFGResourceNode>(Extractor->GetExtractableResource().GetObject());
		else if (const AFGBuildableGeneratorGeoThermal* Geo = Cast<AFGBuildableGeneratorGeoThermal>(Actor)) Node = Cast<AFGResourceNode>(FPTGameAccess::GetGeoThermalNode(Geo));
	}
	return CanChange(Node) ? Node : nullptr;
}

AFGResourceNode* APTNodeUpgradeSubsystem::FindLookedAtNode(AFGCharacterPlayer* Character)
{
	if (!IsValid(Character)) return nullptr;
	if (AFGResourceNode* Node = ResolveNode(Character->GetBestUsableActor())) return Node;
	UWorld* World = Character->GetWorld();
	if (!World) return nullptr;
	const FVector From = Character->GetCameraComponentWorldLocation();
	const FVector To = From + Character->GetCameraComponentForwardVector() * NuLookDistance;
	FCollisionQueryParams Params(FName(TEXT("PTNodeLook")), false, Character);
	FHitResult Hit;
	return World->LineTraceSingleByChannel(Hit, From, To, ECC_Visibility, Params) ? ResolveNode(Hit.GetActor()) : nullptr;
}

FPTUpgradedNode* APTNodeUpgradeSubsystem::Find(const AFGResourceNode* Node)
{
	return Upgraded.FindByPredicate([Node](const FPTUpgradedNode& E) { return E.Node.Get() == Node; });
}

void APTNodeUpgradeSubsystem::SetPurity(AFGResourceNode* Node, EResourcePurity Purity)
{
	Node->SetResourcePurityOverride(Purity);
	Node->FlushNetDormancy(); // multiplayer: nodes are dormant, send the new purity
	Node->ForceNetUpdate();
	TSet<AFGResourceNode*> Nodes;
	Nodes.Add(Node);
	FPTGameAccess::RefreshBuildingsOn(GetWorld(), Nodes);
	OnChanged.Broadcast();
}

static void PT_SerializeItemClass(FArchive& Ar, TSubclassOf<UFGItemDescriptor>& Class)
{
	FString Path;
	if (Ar.IsSaving() && Class) Path = Class->GetPathName();
	Ar << Path;
	if (Ar.IsLoading()) Class = Path.IsEmpty() ? nullptr : TSubclassOf<UFGItemDescriptor>(LoadObject<UClass>(nullptr, *Path));
}

void FPTNodePreview::Serialize(FArchive& Ar)
{
	auto Bool = [&Ar](bool& B) { uint8 V = B ? 1 : 0; Ar << V; B = V != 0; };
	auto SerPurity = [&Ar](EResourcePurity& P) { uint8 V = (uint8)P; Ar << V; P = (EResourcePurity)FMath::Min<uint8>(V, (uint8)RP_MAX); };
	Bool(bValid); Bool(bLocked); SerPurity(LockedPurity); Bool(bHasCost); Ar << NoCostReason;
	SerPurity(Purity); SerPurity(Original); Bool(bCanUpgrade); SerPurity(UpPurity);
	int32 Num = Cost.Num();
	Ar << Num;
	if (Ar.IsLoading()) Cost.SetNum(FMath::Clamp(Num, 0, 64));
	for (FLine& L : Cost) { PT_SerializeItemClass(Ar, L.Item); Ar << L.Need; Ar << L.Have; }
	Bool(bAffordable); Bool(bFreeBackUp); Bool(bCanDowngrade); SerPurity(DownPurity);
	Num = Refund.Num();
	Ar << Num;
	if (Ar.IsLoading()) Refund.SetNum(FMath::Clamp(Num, 0, 64));
	for (FPTNodeItem& R : Refund) { PT_SerializeItemClass(Ar, R.Item); Ar << R.Amount; }
	Bool(bRefundFits);
}

FPTNodePreview APTNodeUpgradeSubsystem::MakePreview(AFGResourceNode* Node, AFGCharacterPlayer* Character)
{
	FPTNodePreview P;
	UFGInventoryComponent* Inv = IsValid(Character) ? Character->GetInventory() : nullptr;
	if (!CanChange(Node) || !Inv) return P;
	P.bValid = true;
	const int32 Locked = NuLockedPurity(this);
	if (Locked >= 0)
	{
		P.bLocked = true;
		P.LockedPurity = (EResourcePurity)Locked;
		P.Purity = Node->GetResourcePurity();
		P.Original = P.Purity;
		return P;
	}
	EnsureCosts();
	P.bHasCost = HasCost(Node);
	P.Purity = Node->GetResourcePurity();
	FPTUpgradedNode* Entry = Find(Node);
	P.Original = Entry ? (EResourcePurity)Entry->Original : P.Purity;

	const int32 UpStep = NuStepUpFrom(P.Purity);
	if (UpStep != INDEX_NONE)
	{
		P.bCanUpgrade = true;
		P.UpPurity = NuUp(P.Purity);
		TArray<FPTNodeItem> Cost;
		if ((uint8)P.Purity < (uint8)P.Original)
		{
			P.bFreeBackUp = true; // back up to its own purity: free
			P.bAffordable = true;
		}
		else if (GetStepCost(Node, UpStep, Cost))
		{
			const bool bFree = Inv->GetNoBuildCost();
			P.bAffordable = true;
			for (const FPTNodeItem& I : Cost)
			{
				FPTNodePreview::FLine& L = P.Cost.AddDefaulted_GetRef();
				L.Item = I.Item;
				L.Need = I.Amount;
				L.Have = bFree ? FMath::Max(I.Amount, Inv->GetNumItems(I.Item)) : Inv->GetNumItems(I.Item);
				P.bAffordable &= L.Have >= L.Need;
			}
		}
		else
		{
			P.bHasCost = false;
			// why there is no price: plain technical text for bug reports (shown in the window, logged once per node type and step)
			const UClass* Res = Node->GetResourceClass();
			const FString ResName = Res ? Res->GetName() : TEXT("?");
			static const TCHAR* KindNames[4] = { TEXT("solid"), TEXT("oil"), TEXT("well"), TEXT("geyser") };
			const int32 Kind = KindOf(Node);
			const FString KindName = Kind >= 0 && Kind < 4 ? KindNames[Kind] : TEXT("?");
			const TCHAR* StepName = UpStep == 0 ? TEXT("toNormal") : TEXT("toPure");
			const FString File = FPaths::GetCleanFilename(GetCostFilePath());
			if (Costs.Num() == 0)
			{
				P.NoCostReason = FString::Printf(TEXT("no prices loaded: %s"), *CostDiagText());
			}
			else if (const FCost* C = FindCost(Node))
			{
				if (C->Steps[UpStep].Num() == 0)
				{
					P.NoCostReason = FString::Printf(TEXT("the %s line for kind=%s resource=%s has no items"), StepName, *KindName, *ResName);
				}
				else
				{
					FString Unknown;
					for (const TPair<FName, int32>& It : C->Steps[UpStep])
					{
						if (!FindItemClass(It.Key)) Unknown += (Unknown.IsEmpty() ? TEXT("'") : TEXT(", '")) + It.Key.ToString() + TEXT("'");
					}
					P.NoCostReason = FString::Printf(TEXT("unknown item %s in the %s line for resource=%s"), *Unknown, StepName, *ResName);
				}
			}
			else
			{
				P.NoCostReason = FString::Printf(TEXT("no line for kind=%s resource=%s in %s (%d lines loaded)"), *KindName, *ResName, *File, Costs.Num());
			}
			if (bCostFileBroken) P.NoCostReason += TEXT("; cost file is not valid JSON, old/default prices used");
			const FString Key = FString::Printf(TEXT("%d|%s|%d"), Kind, *ResName, UpStep);
			if (!NoCostLogged.Contains(Key))
			{
				NoCostLogged.Add(Key);
				UE_LOG(LogPioneerToolkit, Warning, TEXT("Node upgrade: no cost: %s"), *P.NoCostReason);
			}
		}
	}
	const int32 DownStep = NuStepDownFrom(P.Purity);
	if (DownStep != INDEX_NONE)
	{
		P.bCanDowngrade = true;
		P.DownPurity = NuDown(P.Purity);
		if (Entry && (uint8)P.Purity > Entry->Original) GetRefund(*Entry, DownStep, P.Refund);
		const TArray<FInventoryStack> Stacks = NuToStacks(P.Refund);
		P.bRefundFits = Stacks.Num() == 0 || Inv->HasEnoughSpaceForStacks(Stacks);
	}
	return P;
}

EPTNodeResult APTNodeUpgradeSubsystem::Upgrade(AFGResourceNode* Node, AFGCharacterPlayer* Character)
{
	UFGInventoryComponent* Inv = IsValid(Character) ? Character->GetInventory() : nullptr;
	if (!CanChange(Node) || !Inv) return EPTNodeResult::NoNode;
	if (NuLockedPurity(this) >= 0) return EPTNodeResult::Locked;
	const EResourcePurity Now = Node->GetResourcePurity();
	const int32 Step = NuStepUpFrom(Now);
	if (Step == INDEX_NONE) return EPTNodeResult::AlreadyPure;
	FPTUpgradedNode* Entry = Find(Node);
	// below its own purity (downgraded before): going back up is free
	const bool bBackUp = Entry && (uint8)Now < Entry->Original;
	TArray<FPTNodeItem> Cost;
	if (!bBackUp)
	{
		EnsureCosts();
		if (!GetStepCost(Node, Step, Cost)) return EPTNodeResult::NoCost;
		if (Inv->GetNoBuildCost()) Cost.Reset(); // "No cost": free, nothing to refund later
		for (const FPTNodeItem& I : Cost)
		{
			if (!Inv->HasItems(I.Item, I.Amount)) return EPTNodeResult::MissingItems;
		}
		for (const FPTNodeItem& I : Cost) Inv->Remove(I.Item, I.Amount);
	}

	if (!Entry)
	{
		Entry = &Upgraded.AddDefaulted_GetRef();
		Entry->Node = Node;
		Entry->Original = (uint8)Now;
	}
	const EResourcePurity New = NuUp(Now);
	Entry->Paid(Step) = Cost;
	Entry->Current = (uint8)New;
	if (Entry->Current == Entry->Original) Upgraded.RemoveAll([Node](const FPTUpgradedNode& E) { return E.Node.Get() == Node; }); // back to its own purity
	SetPurity(Node, New);
	UE_LOG(LogPioneerToolkit, Display, TEXT("Node upgrade: %s %d -> %d"), *Node->GetName(), (int32)Now, (int32)New);
	return EPTNodeResult::Done;
}

EPTNodeResult APTNodeUpgradeSubsystem::Downgrade(AFGResourceNode* Node, AFGCharacterPlayer* Character)
{
	UFGInventoryComponent* Inv = IsValid(Character) ? Character->GetInventory() : nullptr;
	if (!CanChange(Node) || !Inv) return EPTNodeResult::NoNode;
	if (NuLockedPurity(this) >= 0) return EPTNodeResult::Locked;
	const EResourcePurity Now = Node->GetResourcePurity();
	const int32 Step = NuStepDownFrom(Now);
	if (Step == INDEX_NONE) return EPTNodeResult::AtOriginal; // already impure

	// any node can go down, also below its own purity; only steps that were paid give something back
	FPTUpgradedNode* Entry = Find(Node);
	TArray<FPTNodeItem> Refund;
	if (Entry && (uint8)Now > Entry->Original) GetRefund(*Entry, Step, Refund);
	const TArray<FInventoryStack> Stacks = NuToStacks(Refund);
	if (Stacks.Num() > 0 && !Inv->HasEnoughSpaceForStacks(Stacks)) return EPTNodeResult::NoSpace;
	if (Stacks.Num() > 0) Inv->AddStacks(Stacks);

	if (!Entry)
	{
		Entry = &Upgraded.AddDefaulted_GetRef();
		Entry->Node = Node;
		Entry->Original = (uint8)Now;
	}
	const EResourcePurity New = NuDown(Now);
	Entry->Paid(Step).Reset();
	Entry->Current = (uint8)New;
	if (Entry->Current == Entry->Original) Upgraded.RemoveAll([Node](const FPTUpgradedNode& E) { return E.Node.Get() == Node; }); // back to its own purity
	SetPurity(Node, New);
	UE_LOG(LogPioneerToolkit, Display, TEXT("Node upgrade: %s %d -> %d (refund %d stacks)"), *Node->GetName(), (int32)Now, (int32)New, Stacks.Num());
	return EPTNodeResult::Done;
}

// ---------------------------------------------------------------- texts

FText APTNodeUpgradeSubsystem::PurityName(EResourcePurity Purity)
{
	switch (Purity)
	{
	case RP_Inpure: return LOCTEXT("Impure", "Impure");
	case RP_Normal: return LOCTEXT("Normal", "Normal");
	case RP_Pure: return LOCTEXT("Pure", "Pure");
	default: return FText::GetEmpty();
	}
}

FText APTNodeUpgradeSubsystem::ResultText(EPTNodeResult Result, bool bUp, EResourcePurity NewPurity)
{
	switch (Result)
	{
	case EPTNodeResult::Done:
		return FText::Format(bUp ? LOCTEXT("Upgraded", "Node upgraded to {0}") : LOCTEXT("Downgraded", "Node downgraded to {0}"), PurityName(NewPurity));
	case EPTNodeResult::NoCost: return LOCTEXT("NoCost", "No upgrade cost is set for this node (see PioneerToolkit_NodeCosts.json)");
	case EPTNodeResult::AlreadyPure: return LOCTEXT("AlreadyPure", "This node is already pure");
	case EPTNodeResult::AtOriginal: return LOCTEXT("AtOriginal", "This node is already impure");
	case EPTNodeResult::MissingItems: return LOCTEXT("MissingItems", "Not enough items");
	case EPTNodeResult::NoSpace: return LOCTEXT("NoSpace", "Not enough inventory space for the refund");
	case EPTNodeResult::Locked:
		return FText::Format(LOCTEXT("NodesLocked", "Paused: all nodes are set to {0} (menu, Factory page). Turn that off to change single nodes."), PurityName(NewPurity));
	default: return LOCTEXT("NoNode", "Look at a resource node (or a machine on it)");
	}
}

#undef LOCTEXT_NAMESPACE

bool APTSubsystem::NodeKeyPressed(APlayerController* PC)
{
	// own edge detection on the key state: works even when the game's input did not report "just pressed"
	const bool bDown = PC && PC->IsInputKeyDown(Settings.NodeUpgradeKey.Key);
	const bool bPressed = bDown && !bNodeKeyWasDown;
	bNodeKeyWasDown = bDown;
	if (!bPressed && !(PC && PC->WasInputKeyJustPressed(Settings.NodeUpgradeKey.Key) && !bDown)) return false;
	return IsBindingFor(PTBind::NodeUpgrade, WithHeldModifiers(PC, Settings.NodeUpgradeKey.Key));
}

void APTSubsystem::TickNodeHint(float RealDelta)
{
	// "Press [Y] to upgrade this node" under the game's look-at prompt: only for nodes that can still go up
	NodeHintTimer -= RealDelta;
	if (NodeHintTimer > 0.f) return;
	NodeHintTimer = 0.1f;
	PTPerf::FScope PerfScope(PTPerf::NodeHint);
	FText Key;
	AFGCharacterPlayer* Player = GetPlayer();
	if (Settings.bNodeUpgradeEnabled && Settings.AllNodesPurity < 0 && Player && Settings.NodeUpgradeKey.IsValid() && !IsPermDenied(EPTPerm::NodeUpgrade))
	{
		const AFGResourceNode* Node = APTNodeUpgradeSubsystem::ResolveNode(Player->GetBestUsableActor());
		const APTNodeUpgradeSubsystem* NodeSub = APTNodeUpgradeSubsystem::Get(this);
		// a joined client has no node upgrade subsystem (server only, it holds the prices): show the line for every
		// node that can still go up, the window then asks the server for the price
		const bool bHasCost = IsJoinedClient() ? true : (NodeSub && NodeSub->HasCost(Node));
		if (Node && Node->GetResourcePurity() != RP_Pure && bHasCost) Key = Settings.NodeUpgradeKey.GetDisplayName();
	}
	UPTNodeHintRow::SetKey(Key);
}

void APTSubsystem::SetNodeUpgradeEnabled(bool bEnable)
{
	if (ForwardGlobal(EPTGlobal::NodeUpgradeEnabled, bEnable ? 1.f : 0.f)) return;
	Settings.bNodeUpgradeEnabled = bEnable;
	Settings.Save();
	NodeHintTimer = 0.f; // show / hide the "Press Y" line
	if (!bEnable) UPTNodeUpgradeWindow::CloseAny();
	PushServerState();
}
