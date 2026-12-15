// "Length unlimited": belts and pipes are limited to 56 m (mMaxSplineLength of their hologram), conveyor lifts to
// 48 m (mMaximumHeight of the lift hologram, set when it is made). While on, the kinds checked in the menu panel
// (belts, pipes, lifts, power wires, vehicle paths; at least one) are raised, the others keep the game's limit.

#include "PTSubsystem.h"
#include "PTPerf.h"
#include "PTLog.h"

#include "Hologram/FGConveyorBeltHologram.h"
#include "Hologram/FGConveyorLiftHologram.h"
#include "Hologram/FGPipelineHologram.h"
#include "Hologram/FGVehiclePathSegmentHologram.h"
#include "Hologram/FGRailroadTrackHologram.h"
#include "Buildables/FGBuildableRailroadTrack.h"
#include "WheeledVehicles/FGVehiclePathSegment.h"
#include "WheeledVehicles/FGVehiclePathNode.h"
#include "WheeledVehicles/FGVehiclePathPreset.h"
#include "Components/SplineComponent.h"
#include "FGCharacterPlayer.h"
#include "Buildables/FGBuildableWire.h"
#include "EngineUtils.h"
#include "PTGameAccess.h"
#include "UObject/UObjectIterator.h"

namespace
{
	constexpr float UnlimitedLength = 10000000.f; // 100 km
	// vehicle path segments: 100 m in the game, raised to 1 km (not unlimited: every segment is traced onto the
	// ground along its whole length, and the autopilot works per segment)
	constexpr float PathSegmentLength = 100000.f;
	// railway tracks: dragged out up to 1 km, not unlimited (a track is one actor with a mesh every few meters and
	// its own collision, a 100 km piece would be very heavy to drag out and to place). Tested 15.12.2026: a piece far
	// over the game's length breaks the train network (station "unreachable", no power over the rails), so every
	// longer piece is split into normal pieces right after it is built (TickLongTrackSplit), like vehicle paths.
	constexpr float RailSegmentLength = 100000.f;
}

void APTSubsystem::SetBeltLengthUnlimited(bool bEnable)
{
	Settings.bBeltLengthUnlimited = bEnable;
	Settings.Save();
	ApplyBeltLength();
	if (bEnable && IsLengthTypeOn(4)) MarkCheck(PathSplitCheckFrame); // long vehicle paths that are already there
	if (bEnable && IsLengthTypeOn(5)) MarkCheck(TrackSplitCheckFrame); // long railway pieces that are already there
}

bool APTSubsystem::SetLengthTypeShown(int32 Type, bool bShown)
{
	Type = FMath::Clamp(Type, 0, NumLengthTypes - 1);
	if (!bShown && Settings.bLengthType[Type] && GetLengthTypeCount() <= 1) return false; // the last one stays on
	Settings.bLengthType[Type] = bShown;
	Settings.Save();
	ApplyBeltLength(); // gives the turned off kind its normal limit back, raises the turned on one
	if (bShown && Type == 4 && Settings.bBeltLengthUnlimited) MarkCheck(PathSplitCheckFrame);
	if (bShown && Type == 5 && Settings.bBeltLengthUnlimited) MarkCheck(TrackSplitCheckFrame);
	return true;
}

namespace
{
	/** kind of a raised object: 0 belt, 1 pipe, 2 lift, 4 vehicle path, 5 railway (3 = power wires, kept apart), -1 other */
	int32 LengthKindOf(const UObject* Object)
	{
		if (!Object) return -1;
		if (Object->IsA<AFGConveyorLiftHologram>()) return 2;
		if (Object->IsA<AFGConveyorBeltHologram>()) return 0;
		if (Object->IsA<AFGPipelineHologram>()) return 1;
		if (Object->IsA<AFGVehiclePathSegmentHologram>()) return 4;
		if (Object->IsA<AFGRailroadTrackHologram>()) return 5;
		return -1;
	}
}

void APTSubsystem::ApplyBeltLength()
{
	PTPerf::FScope PerfScope(PTPerf::BeltLength);
	static const FFloatProperty* BeltProp = FindFProperty<FFloatProperty>(AFGConveyorBeltHologram::StaticClass(), TEXT("mMaxSplineLength"));
	static const FFloatProperty* PipeProp = FindFProperty<FFloatProperty>(AFGPipelineHologram::StaticClass(), TEXT("mMaxSplineLength"));
	static const FFloatProperty* PathProp = FindFProperty<FFloatProperty>(AFGVehiclePathSegmentHologram::StaticClass(), TEXT("mMaxPathLength"));
	static const FFloatProperty* RailProp = FindFProperty<FFloatProperty>(AFGRailroadTrackHologram::StaticClass(), TEXT("mMaxLength"));
	auto PropFor = [](const UObject* Object) -> const FFloatProperty*
	{
		if (Object->IsA<AFGConveyorBeltHologram>()) return BeltProp;
		if (Object->IsA<AFGPipelineHologram>()) return PipeProp;
		if (Object->IsA<AFGVehiclePathSegmentHologram>()) return PathProp;
		if (Object->IsA<AFGRailroadTrackHologram>()) return RailProp;
		return nullptr;
	};

	// normal limits back for every kind that is off now (all of them when the main switch is off)
	if (!IsLengthTypeOn(3))
	{
		for (const TPair<TWeakObjectPtr<UClass>, FVector2f>& Pair : WireLengthOriginal)
		{
			if (UClass* Class = Pair.Key.Get())
			{
				AFGBuildableWire* Wire = Cast<AFGBuildableWire>(Class->GetDefaultObject());
				if (Wire) { Wire->mMaxLength = Pair.Value.X; Wire->mMaxPowerTowerLength = Pair.Value.Y; }
			}
		}
		WireLengthOriginal.Reset();
	}
	for (auto It = BeltLengthOriginal.CreateIterator(); It; ++It)
	{
		UObject* Object = It->Key.Get();
		if (!Object) { It.RemoveCurrent(); continue; }
		const int32 Kind = LengthKindOf(Object);
		if (Kind >= 0 && IsLengthTypeOn(Kind)) continue;
		if (AFGConveyorLiftHologram* Lift = Cast<AFGConveyorLiftHologram>(Object)) FPTGameAccess::SetLiftMaxHeight(Lift, It->Value);
		else if (const FFloatProperty* Prop = PropFor(Object)) Prop->SetPropertyValue_InContainer(Object, It->Value);
		It.RemoveCurrent();
	}
	if (!Settings.bBeltLengthUnlimited) return;

	auto Raise = [this, &PropFor](UObject* Object)
	{
		const FFloatProperty* Prop = Object ? PropFor(Object) : nullptr;
		if (!Prop || !IsLengthTypeOn(LengthKindOf(Object)) || BeltLengthOriginal.Contains(Object)) return;
		const float Target = Prop == PathProp ? PathSegmentLength : Prop == RailProp ? RailSegmentLength : UnlimitedLength;
		const float Current = Prop->GetPropertyValue_InContainer(Object);
		if (Current >= Target) return;
		BeltLengthOriginal.Add(Object, Current);
		Prop->SetPropertyValue_InContainer(Object, Target);
		if (Prop == RailProp) MarkCheck(TrackSplitCheckFrame); // normal track length known now: long pieces already built
	};
	// class defaults: every new belt / pipe hologram; power wires (the wire hologram takes its limits from the
	// wire buildable's defaults: normal poles and power towers)
	const bool bWires = IsLengthTypeOn(3);
	for (TObjectIterator<UClass> It; It; ++It)
	{
		if (It->IsChildOf(AFGBuildableWire::StaticClass()))
		{
			if (bWires && !It->HasAnyClassFlags(CLASS_Abstract) && !WireLengthOriginal.Contains(*It))
			{
				if (AFGBuildableWire* Wire = Cast<AFGBuildableWire>(It->GetDefaultObject()))
				{
					WireLengthOriginal.Add(*It, FVector2f(Wire->mMaxLength, Wire->mMaxPowerTowerLength));
					Wire->mMaxLength = UnlimitedLength;
					Wire->mMaxPowerTowerLength = UnlimitedLength;
				}
			}
			continue;
		}
		if ((It->IsChildOf(AFGConveyorBeltHologram::StaticClass()) || It->IsChildOf(AFGPipelineHologram::StaticClass())
			|| It->IsChildOf(AFGVehiclePathSegmentHologram::StaticClass()) || It->IsChildOf(AFGRailroadTrackHologram::StaticClass()))
			&& !It->HasAnyClassFlags(CLASS_Abstract))
		{
			Raise(It->GetDefaultObject(false));
		}
	}
	TickLengthHolograms();
}

void APTSubsystem::TickLengthHolograms()
{
	PTPerf::FScope PerfScope(PTPerf::LiftHolograms);
	// holograms that are out right now (lifts get their limit when they are made, so every new one)
	UWorld* World = GetWorld();
	if (!World || !Settings.bBeltLengthUnlimited) return;
	static const FFloatProperty* BeltProp = FindFProperty<FFloatProperty>(AFGConveyorBeltHologram::StaticClass(), TEXT("mMaxSplineLength"));
	static const FFloatProperty* PipeProp = FindFProperty<FFloatProperty>(AFGPipelineHologram::StaticClass(), TEXT("mMaxSplineLength"));
	for (TActorIterator<AFGHologram> It(World); It; ++It)
	{
		AFGHologram* Hologram = *It;
		if (!IsValid(Hologram) || BeltLengthOriginal.Contains(Hologram)) continue;
		const int32 Kind = LengthKindOf(Hologram);
		if (Kind < 0 || !IsLengthTypeOn(Kind)) continue; // turned off in the "Unlimited length" panel
		if (AFGConveyorLiftHologram* Lift = Cast<AFGConveyorLiftHologram>(Hologram))
		{
			BeltLengthOriginal.Add(Lift, FPTGameAccess::SetLiftMaxHeight(Lift, UnlimitedLength));
			continue;
		}
		static const FFloatProperty* PathProp = FindFProperty<FFloatProperty>(AFGVehiclePathSegmentHologram::StaticClass(), TEXT("mMaxPathLength"));
		static const FFloatProperty* RailProp = FindFProperty<FFloatProperty>(AFGRailroadTrackHologram::StaticClass(), TEXT("mMaxLength"));
		const FFloatProperty* Prop = Hologram->IsA<AFGConveyorBeltHologram>() ? BeltProp : Hologram->IsA<AFGPipelineHologram>() ? PipeProp
			: Hologram->IsA<AFGVehiclePathSegmentHologram>() ? PathProp : Hologram->IsA<AFGRailroadTrackHologram>() ? RailProp : nullptr;
		if (!Prop) continue;
		const float Target = Prop == PathProp ? PathSegmentLength : Prop == RailProp ? RailSegmentLength : UnlimitedLength;
		const float Current = Prop->GetPropertyValue_InContainer(Hologram);
		if (Current >= Target) continue;
		BeltLengthOriginal.Add(Hologram, Current);
		Prop->SetPropertyValue_InContainer(Hologram, Target);
	}
	// holograms that are gone
	for (auto It = BeltLengthOriginal.CreateIterator(); It; ++It) if (!It->Key.IsValid()) It.RemoveCurrent();
}

// "Stubby lifts": the game lets a lift be very short only between two stacked splitters / mergers
// (mMinimumHeightWithVerticalConnection). While on, every new lift hologram gets that short minimum.

void APTSubsystem::SetStubbyLifts(bool bEnable)
{
	Settings.bStubbyLifts = bEnable;
	Settings.Save();
	if (bEnable)
	{
		TickStubbyLifts();
		return;
	}
	for (const TPair<TWeakObjectPtr<AFGConveyorLiftHologram>, float>& Pair : StubbyLiftOriginal)
	{
		if (AFGConveyorLiftHologram* Lift = Pair.Key.Get()) FPTGameAccess::SetLiftMinHeight(Lift, Pair.Value);
	}
	StubbyLiftOriginal.Reset();
}

void APTSubsystem::TickStubbyLifts()
{
	UWorld* World = GetWorld();
	if (!World || !Settings.bStubbyLifts) return;
	for (TActorIterator<AFGConveyorLiftHologram> It(World); It; ++It)
	{
		AFGConveyorLiftHologram* Lift = *It;
		if (!IsValid(Lift) || StubbyLiftOriginal.Contains(Lift)) continue;
		// half a snap step above the stacked-splitter minimum (150 + 50 = 200 cm, same as FlexSplines stubby lifts)
		const float Short = FPTGameAccess::GetLiftMinHeightVertical(Lift) + 0.5f * FPTGameAccess::GetLiftStepHeight(Lift);
		const float Before = FPTGameAccess::SetLiftMinHeight(Lift, Short);
		StubbyLiftOriginal.Add(Lift, Before);
		static bool bLogged = false;
		if (!bLogged)
		{
			bLogged = true;
			UE_LOG(LogPioneerToolkit, Display, TEXT("Stubby lifts: minimum height %.0f -> %.0f cm (step %.0f)"), Before, Short, FPTGameAccess::GetLiftStepHeight(Lift));
		}
	}
	for (auto It = StubbyLiftOriginal.CreateIterator(); It; ++It) if (!It->Key.IsValid()) It.RemoveCurrent();
}

// Long vehicle paths: the game's path drawing only works for segments up to its normal length (100 m), longer ones
// are drawn red although they are valid and driven fine. So a longer segment that was just built is split by the
// game's own Split into equal pieces of at most that length: same path, normal colors, normal pathfinding.
bool APTSubsystem::TickLongPathSplit()
{
	UWorld* World = GetWorld();
	if (!World || !HasAuthority()) return false;
	// normal maximum of the game (the value before we raised it), 100 m if unknown
	float MaxLen = 10000.f;
	for (const TPair<TWeakObjectPtr<UObject>, float>& Pair : BeltLengthOriginal)
	{
		const UObject* Object = Pair.Key.Get();
		if (Object && Object->IsA<AFGVehiclePathSegmentHologram>() && Pair.Value > 100.f) { MaxLen = Pair.Value; break; }
	}
	static const FBoolProperty* LegacyProp = FindFProperty<FBoolProperty>(AFGVehiclePathSegment::StaticClass(), TEXT("mIsLegacyPath"));

	TArray<AFGVehiclePathSegment*> TooLong;
	bool bWaiting = false;
	for (TActorIterator<AFGVehiclePathSegment> It(World); It; ++It)
	{
		AFGVehiclePathSegment* Segment = *It;
		const USplineComponent* Spline = IsValid(Segment) ? Segment->GetSplineComponent() : nullptr;
		if (!Spline || Spline->GetSplineLength() <= MaxLen + 50.f) continue;
		if (LegacyProp && LegacyProp->GetPropertyValue_InContainer(Segment)) continue; // converted old routes: leave them
		if (Segment->GetVehicles().Num() > 0) { bWaiting = true; continue; } // a vehicle is on it right now: later
		TooLong.Add(Segment);
	}
	for (AFGVehiclePathSegment* Segment : TooLong)
	{
		const float Length = Segment->GetSplineComponent()->GetSplineLength();
		const int32 Pieces = FMath::CeilToInt(Length / MaxLen);
		const float Piece = Length / Pieces;
		AFGVehiclePathSegment* Rest = Segment;
		int32 Done = 0;
		for (int32 i = 1; i < Pieces && IsValid(Rest); ++i)
		{
			AFGVehiclePathNode* Node = Rest->Split(Piece); // destroys Rest, first part arrives at Node, the rest leaves it
			if (!Node) break;
			++Done;
			Rest = nullptr;
			for (AFGVehiclePathSegment* Leaving : Node->GetLeavingConnections())
			{
				if (IsValid(Leaving)) { Rest = Leaving; break; }
			}
		}
		UE_LOG(LogPioneerToolkit, Display, TEXT("Long vehicle path: %.0f m split into %d pieces of %.0f m"), Length / 100.f, Done + 1, Piece / 100.f);
	}
	return bWaiting;
}

// Long railway tracks: a track piece longer than the game allows breaks the train network (pathfinding says the station
// is unreachable, the third rail gives no power). So a longer piece that was just built is split by the game's own
// Split into equal pieces of at most the normal length: same track, normal network, normal power.
bool APTSubsystem::TickLongTrackSplit()
{
	UWorld* World = GetWorld();
	if (!World || !HasAuthority()) return false;
	// normal maximum of the game (the value before we raised it); nothing to do without it
	// (the blueprint hologram of the game has the real value, the C++ base class only a default)
	float MaxLen = 0.f;
	for (const TPair<TWeakObjectPtr<UObject>, float>& Pair : BeltLengthOriginal)
	{
		const UObject* Object = Pair.Key.Get();
		if (!Object || !Object->IsA<AFGRailroadTrackHologram>() || Pair.Value <= 100.f) continue;
		const bool bBlueprint = !Object->GetClass()->HasAnyClassFlags(CLASS_Native);
		if (bBlueprint) { MaxLen = Pair.Value; break; }
		if (MaxLen <= 0.f) MaxLen = Pair.Value;
	}
	if (MaxLen <= 0.f) return false; // track hologram not loaded yet: ApplyBeltLength marks this check again once it is

	TArray<AFGBuildableRailroadTrack*> TooLong;
	bool bWaiting = false;
	for (TActorIterator<AFGBuildableRailroadTrack> It(World); It; ++It)
	{
		AFGBuildableRailroadTrack* Track = *It;
		if (!IsValid(Track) || Track->GetIsOwnedByPlatform() || Track->GetLength() <= MaxLen + 50.f) continue;
		if (Track->IsOccupied()) { bWaiting = true; continue; } // a train is on it right now: later
		TooLong.Add(Track);
	}
	for (AFGBuildableRailroadTrack* Track : TooLong)
	{
		const float Length = Track->GetLength();
		const int32 Pieces = FMath::CeilToInt(Length / MaxLen);
		const float Piece = Length / Pieces;
		AFGBuildableRailroadTrack* Rest = Track;
		int32 Done = 0;
		for (int32 i = 1; i < Pieces && IsValid(Rest); ++i)
		{
			// destroys Rest, returns the first part and the rest (connected to each other and to the network)
			const TArray<AFGBuildableRailroadTrack*> Parts = AFGBuildableRailroadTrack::Split(Rest, Piece, true);
			if (Parts.Num() < 2 || !IsValid(Parts[1])) break;
			++Done;
			Rest = Parts[1];
		}
		UE_LOG(LogPioneerToolkit, Display, TEXT("Long railway track: %.0f m split into %d pieces of %.0f m (game maximum %.0f m)"), Length / 100.f, Done + 1, Piece / 100.f, MaxLen / 100.f);
	}
	return bWaiting;
}
