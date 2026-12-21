// "Extractors on the world grid": miners, oil extractors, well extractors / pressurizers and geothermal generators are
// placed exactly on the middle of their resource node, and nodes sit anywhere. The game already turns them by the
// world's directions, only their position is off the grid. With the switch on, the hologram moves to the nearest whole
// meter of the world grid (at most 0.5 m per axis): the same 1 m steps machines have on foundations that were placed
// on the world grid (Ctrl). The height stays the node's.
//
// Local only: the building player's hologram decides where the machine goes, the server gets the finished position.
// Not touched: water extractors (they have their own placement, no node), replacing a machine by another tier (keeps the
// old place), a locked hologram (nudging) and everything that is already built.

#include "CoreMinimal.h"
#include "Patching/NativeHookManager.h"

#include "Hologram/FGResourceExtractorHologram.h"
#include "Resources/FGExtractableResourceInterface.h"
#include "GameFramework/Pawn.h"
#include "UObject/UnrealType.h"
#include "PTLog.h"
#include "PTSubsystem.h"

namespace
{
	/** the 1 m grid of machines on foundations; foundations on the world grid sit at multiples of 8 m */
	constexpr double WorldGridStep = 100.0;

	/** the resource the hologram snapped to (protected field, read by its name: nothing happens if a game update removes it) */
	const IFGExtractableResourceInterface* SnappedResource(const AFGResourceExtractorHologram* Hologram)
	{
		static const FInterfaceProperty* Prop = FindFProperty<FInterfaceProperty>(AFGResourceExtractorHologram::StaticClass(), TEXT("mSnappedExtractableResource"));
		if (!Prop) return nullptr;
		const FScriptInterface* Value = Prop->ContainerPtrToValuePtr<FScriptInterface>(Hologram);
		return Value ? Cast<IFGExtractableResourceInterface>(Value->GetObject()) : nullptr;
	}

	void SnapToWorldGrid(AFGResourceExtractorHologram* Hologram, const FHitResult& Hit)
	{
		const APTSubsystem* Sub = APTSubsystem::Get(Hologram);
		if (!Sub || !Sub->GetExtractorWorldGrid()) return;
		// multiplayer host: only our own building, not the holograms of the others
		const APawn* Builder = Hologram->GetConstructionInstigator();
		if (Builder && !Builder->IsLocallyControlled()) return;
		const IFGExtractableResourceInterface* Resource = SnappedResource(Hologram);
		if (!Resource) return;

		// the same steps as the game's TrySnapToActor, with the grid in between: AdjustForGround fits the legs to the
		// ground and raises the machine if needed, so it has to start from the node's own height again
		const FVector NodeLocation = Resource->GetPlacementLocation(Hit.Location);
		FVector Location(FMath::GridSnap(NodeLocation.X, WorldGridStep), FMath::GridSnap(NodeLocation.Y, WorldGridStep), NodeLocation.Z);
		FRotator Rotation(0.0, Hologram->GetActorRotation().Yaw, 0.0);
		Hologram->AdjustForGround(Location, Rotation);
		Hologram->SetActorLocationAndRotation(Location, Rotation);

		static bool bLogged = false;
		if (!bLogged)
		{
			bLogged = true;
			UE_LOG(LogPioneerToolkit, Display, TEXT("Extractor world grid: %s moved from %s to %s"), *GetNameSafe(Hologram), *NodeLocation.ToCompactString(), *Location.ToCompactString());
		}
	}
}

void PT_InstallExtractorGridHook()
{
#if !WITH_EDITOR
	// returns true when the hologram snapped to a node; water extractors override the function and are not hooked
	SUBSCRIBE_METHOD_VIRTUAL_AFTER(AFGResourceExtractorHologram::TrySnapToActor, GetMutableDefault<AFGResourceExtractorHologram>(),
		[](const bool& bSnapped, AFGResourceExtractorHologram* Self, const FHitResult& Hit)
	{
		if (bSnapped && Self) SnapToWorldGrid(Self, Hit);
	});
#endif
}
