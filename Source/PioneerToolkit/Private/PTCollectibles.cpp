// Collectibles on the map: somersloops, mercer spheres, hard drives (drop pods) and power slugs.
// The game's scannable subsystem (object scanner) knows every pickup and drop pod of the world, loaded or not,
// and which ones are collected / looted. UPTMapLayer paints them into the game's map (like the Atlas mod does).

#include "PTSubsystem.h"
#include "PTCompat.h"
#include "PTPerf.h"
#include "PTLog.h"

#include "FGItemPickup.h"
#include "FGScannableSubsystem.h"
#include "FGWorldScannableData.h"
#include "Subsystem/SubsystemActorManager.h"
#include "Resources/FGItemDescriptor.h"
#include "Engine/Texture2D.h"

namespace
{
	/** pickup actor class (BP_WAT1_C, BP_Crystal_mk2_C, ...) -> type */
	int32 ClassifyPickupClass(const UClass* Class)
	{
		if (!Class) return INDEX_NONE;
		const FString Name = Class->GetName();
		if (Name.Contains(TEXT("WAT1"))) return 0;          // Somersloop
		if (Name.Contains(TEXT("WAT2"))) return 1;          // Mercer Sphere
		if (Name.Contains(TEXT("Crystal_mk3"))) return 5;   // purple power slug
		if (Name.Contains(TEXT("Crystal_mk2"))) return 4;   // yellow power slug
		if (Name.Contains(TEXT("Crystal"))) return 3;       // blue power slug
		return INDEX_NONE;
	}
}

APTSubsystem* APTSubsystem::Get(const UObject* WorldContext)
{
	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	USubsystemActorManager* Manager = World ? World->GetSubsystem<USubsystemActorManager>() : nullptr;
	return Manager ? Manager->GetSubsystemActor<APTSubsystem>() : nullptr;
}

FText APTSubsystem::GetCollectibleName(int32 Type)
{
	switch (Type)
	{
	case 0: return NSLOCTEXT("PioneerToolkit", "T_Somersloops", "Somersloops");
	case 1: return NSLOCTEXT("PioneerToolkit", "T_Mercer_Spheres", "Mercer Spheres");
	case 2: return NSLOCTEXT("PioneerToolkit", "T_Hard_Drives", "Hard Drives");
	case 3: return NSLOCTEXT("PioneerToolkit", "T_Power_Slugs_blue", "Power Slugs (blue)");
	case 4: return NSLOCTEXT("PioneerToolkit", "T_Power_Slugs_yellow", "Power Slugs (yellow)");
	case 5: return NSLOCTEXT("PioneerToolkit", "T_Power_Slugs_purple", "Power Slugs (purple)");
	default: return FText::GetEmpty();
	}
}

UTexture2D* APTSubsystem::GetCollectibleIcon(int32 Type)
{
	static const TCHAR* ItemClasses[] = { TEXT("Desc_WAT1_C"), TEXT("Desc_WAT2_C"), TEXT("Desc_HardDrive_C"), TEXT("Desc_Crystal_C"), TEXT("Desc_Crystal_mk2_C"), TEXT("Desc_Crystal_mk3_C") };
	if (Type < 0 || Type >= NumCollectibleTypes) return nullptr;
	UClass* ItemClass = FindFirstObject<UClass>(ItemClasses[Type], EFindFirstObjectOptions::None);
	if (!ItemClass || !ItemClass->IsChildOf(UFGItemDescriptor::StaticClass())) return nullptr;
	return UFGItemDescriptor::GetSmallIcon(TSubclassOf<UFGItemDescriptor>(ItemClass));
}

void APTSubsystem::SetAllCollectiblesShown(bool bShow)
{
	for (bool& b : Settings.bCollectibleShown) b = bShow;
	Settings.Save();
}

FLinearColor APTSubsystem::GetCollectibleColor(int32 Type)
{
	switch (Type)
	{
	case 0: return FLinearColor(1.f, 0.12f, 0.12f);
	case 1: return FLinearColor(0.7f, 0.25f, 1.f);
	case 2: return FLinearColor(1.f, 0.85f, 0.1f);
	case 3: return FLinearColor(0.2f, 0.65f, 1.f);
	case 4: return FLinearColor(1.f, 0.95f, 0.35f);
	case 5: return FLinearColor(0.85f, 0.35f, 1.f);
	default: return FLinearColor::White;
	}
}

void APTSubsystem::SetShowCollectibles(bool bShow)
{
	Settings.bShowCollectibles = bShow;
	Settings.Save();
	if (bShow) CollectibleTimer = 0.f; // scan right away
}

void APTSubsystem::SetCollectibleShown(int32 Type, bool bShow)
{
	if (Type < 0 || Type >= NumCollectibleTypes) return;
	Settings.bCollectibleShown[Type] = bShow;
	Settings.Save();
}

int32 APTSubsystem::GetCollectibleCount(int32 Type) const
{
	int32 Count = 0;
	for (const TPair<FString, FPTCollectible>& Pair : Collectibles) if (Pair.Value.Type == Type) ++Count;
	return Count;
}

void APTSubsystem::TickCollectibles(float RealDelta)
{
	PTPerf::FScope PerfScope(PTPerf::Collectibles);
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_Client) return;
	// scanning also runs with the markers off, so the counts in the filter are right when they are turned on
	CollectibleTimer -= RealDelta;
	if (CollectibleTimer > 0.f) return;
	CollectibleTimer = 3.f;
	ScanCollectibles();
}

void APTSubsystem::ScanCollectibles()
{
	UWorld* World = GetWorld();
	AFGScannableSubsystem* Scannables = World ? AFGScannableSubsystem::Get(World) : nullptr;
	if (!Scannables) return;

	// found by name: only used when they are still sets of GUIDs (game update protection), else the feature is off
	auto GuidSet = [](const TCHAR* Name) -> const FSetProperty*
	{
		const FSetProperty* Found = FindFProperty<FSetProperty>(AFGScannableSubsystem::StaticClass(), Name);
		const FStructProperty* Element = Found ? CastField<FStructProperty>(Found->ElementProp) : nullptr;
		if (Element && Element->Struct == TBaseStructure<FGuid>::Get() && Found->GetSize() == (int32)sizeof(TSet<FGuid>)) return Found;
		PTCompat::Disable(EPTCompat::Collectibles, FString::Printf(TEXT("%s not found or another type"), Name));
		return nullptr;
	};
	static const FSetProperty* DestroyedProp = GuidSet(TEXT("mDestroyedPickups"));
	static const FSetProperty* LootedProp = GuidSet(TEXT("mLootedDropPods"));
	if (PTCompat::IsOff(EPTCompat::Collectibles)) return;
	static const TSet<FGuid> NoGuids;
	const TSet<FGuid>& Destroyed = DestroyedProp ? *DestroyedProp->ContainerPtrToValuePtr<TSet<FGuid>>(Scannables) : NoGuids;
	const TSet<FGuid>& Looted = LootedProp ? *LootedProp->ContainerPtrToValuePtr<TSet<FGuid>>(Scannables) : NoGuids;

	// what is left in the world right now
	TMap<FString, FPTCollectible> Current;
	for (const FWorldScannableData& Pickup : Scannables->GetAvailableItemPickups())
	{
		if (Destroyed.Contains(Pickup.ActorGuid)) continue;
		const int32 Type = ClassifyPickupClass(Pickup.ActorClass.Get());
		if (Type == INDEX_NONE) continue;
		FPTCollectible& Entry = Current.Add(Pickup.ActorGuid.ToString());
		Entry.Type = Type;
		Entry.Location = Pickup.ActorLocation;
	}
	for (const FWorldScannableData& Pod : Scannables->GetAvailableDropPods())
	{
		if (Looted.Contains(Pod.ActorGuid)) continue;
		FPTCollectible& Entry = Current.Add(Pod.ActorGuid.ToString());
		Entry.Type = 2;
		Entry.Location = Pod.ActorLocation;
	}

	Collectibles = MoveTemp(Current);

	static bool bLogged = false;
	if (!bLogged)
	{
		bLogged = true;
		FString Counts;
		for (int32 t = 0; t < NumCollectibleTypes; ++t) Counts += FString::Printf(TEXT("%s %d, "), *GetCollectibleName(t).ToString(), GetCollectibleCount(t));
		UE_LOG(LogPioneerToolkit, Display, TEXT("Collectibles left: %s(%d pickups, %d drop pods in the world, destroyed list %s)"),
			*Counts, Scannables->GetAvailableItemPickups().Num(), Scannables->GetAvailableDropPods().Num(), DestroyedProp ? TEXT("found") : TEXT("MISSING"));
	}
}
