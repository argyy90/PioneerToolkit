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
#include "FGRailroadTrackConnectionComponent.h"
#include "FGRailroadSubsystem.h"
#include "WheeledVehicles/FGVehiclePathSegment.h"
#include "WheeledVehicles/FGVehiclePathNode.h"
#include "WheeledVehicles/FGVehiclePathPreset.h"
#include "Components/SplineComponent.h"
#include "FGCharacterPlayer.h"
#include "Buildables/FGBuildableWire.h"
#include "EngineUtils.h"
#include "PTGameAccess.h"
#include "UObject/UObjectIterator.h"

extern float GPTLongPathNormalMax; // PTGameAccess.cpp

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
	if (!Settings.bBeltLengthUnlimited) { UpdateLongPathNormalMax(); return; }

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

void APTSubsystem::UpdateLongPathNormalMax()
{
	// normal vehicle path segment length (value before we raised it) for the long path hologram check, 0 = off
	float NormalMax = 0.f;
	if (IsLengthTypeOn(4))
	{
		for (const TPair<TWeakObjectPtr<UObject>, float>& Pair : BeltLengthOriginal)
		{
			const UObject* Object = Pair.Key.Get();
			if (Object && Object->IsA<AFGVehiclePathSegmentHologram>() && Pair.Value > 100.f) { NormalMax = Pair.Value; break; }
		}
	}
	GPTLongPathNormalMax = NormalMax;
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
	UpdateLongPathNormalMax();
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

		ConnectLooseTrackEnds(Track); // the start end of a long track is not connected by the game (see there)

		// what both ends are connected to (stations, other tracks, switches). Tested 15.12.2026: after Split the
		// connection at the start end only looked connected and trains derailed there. So the outer connections are
		// noted here and checked again right after the split and one frame later, when the old track is really gone
		// (a connection that still points to the old track counts as a second branch = a switch to nowhere).
		FVector EndLocation[2];
		struct FEndLink { TWeakObjectPtr<UFGRailroadTrackConnectionComponent> Other; TArray<TWeakObjectPtr<UFGRailroadTrackConnectionComponent>> Keep; };
		TArray<FEndLink> EndLinks[2];
		for (int32 End = 0; End < 2; ++End)
		{
			UFGRailroadTrackConnectionComponent* Connection = Track->GetConnection(End);
			EndLocation[End] = Connection ? Connection->GetConnectorLocation() : Track->GetActorLocation();
			if (!Connection) continue;
			for (UFGRailroadTrackConnectionComponent* Other : Connection->GetConnections())
			{
				if (!IsValid(Other)) continue;
				FEndLink& Link = EndLinks[End].AddDefaulted_GetRef();
				Link.Other = Other;
				// what the other side had besides our track (e.g. the other branches of a switch): stays as it is
				for (UFGRailroadTrackConnectionComponent* Kept : Other->GetConnections()) if (Kept && Kept != Connection) Link.Keep.Add(Kept);
			}
		}

		TArray<AFGBuildableRailroadTrack*> Parts;
		AFGBuildableRailroadTrack* Rest = Track;
		for (int32 i = 1; i < Pieces && IsValid(Rest); ++i)
		{
			// destroys Rest, returns the first part and the rest (connected to each other)
			const TArray<AFGBuildableRailroadTrack*> Split = AFGBuildableRailroadTrack::Split(Rest, Piece, true);
			if (Split.Num() < 2 || !IsValid(Split[0]) || !IsValid(Split[1])) { Rest = nullptr; break; }
			Parts.Add(Split[0]);
			Rest = Split[1];
		}
		if (IsValid(Rest)) Parts.Add(Rest);

		// the new piece end that sits where the old end was
		for (int32 End = 0; End < 2; ++End)
		{
			UFGRailroadTrackConnectionComponent* Best = nullptr;
			float BestDist = 50.f * 50.f; // within 50 cm
			for (AFGBuildableRailroadTrack* Part : Parts)
			{
				for (int32 PartEnd = 0; PartEnd < 2; ++PartEnd)
				{
					UFGRailroadTrackConnectionComponent* Candidate = Part->GetConnection(PartEnd);
					if (!Candidate) continue;
					const float Dist = FVector::DistSquared(Candidate->GetConnectorLocation(), EndLocation[End]);
					if (Dist < BestDist) { BestDist = Dist; Best = Candidate; }
				}
			}
			if (!Best) continue;
			for (const FEndLink& Link : EndLinks[End])
			{
				FPTTrackRelink& Relink = PendingTrackRelinks.AddDefaulted_GetRef();
				Relink.Other = Link.Other;
				Relink.Piece = Best;
				Relink.Keep = Link.Keep;
				Relink.End = End;
			}
			// nothing was connected but something lies right there (e.g. a station platform): connect like building does
			if (EndLinks[End].Num() == 0 && Best->GetConnections().Num() == 0)
			{
				TSet<UFGRailroadTrackConnectionComponent*> Own;
				for (AFGBuildableRailroadTrack* Part : Parts) { Own.Add(Part->GetConnection(0)); Own.Add(Part->GetConnection(1)); }
				UFGRailroadTrackConnectionComponent* Found = UFGRailroadTrackConnectionComponent::FindClosestOverlappingConnection(Best, Best->GetConnectorLocation(), 20.f, Own);
				if (Found && Best->CanConnectTo(Found))
				{
					FPTTrackRelink& Relink = PendingTrackRelinks.AddDefaulted_GetRef();
					Relink.Other = Found;
					Relink.Piece = Best;
					Relink.End = End;
					for (UFGRailroadTrackConnectionComponent* Kept : Found->GetConnections()) if (Kept) Relink.Keep.Add(Kept);
				}
			}
		}
		UE_LOG(LogPioneerToolkit, Display, TEXT("Long railway track: %.0f m split into %d pieces of %.0f m (game maximum %.0f m), ends: %d + %d connections"),
			Length / 100.f, Parts.Num(), Piece / 100.f, MaxLen / 100.f, EndLinks[0].Num(), EndLinks[1].Num());
	}
	if (PendingTrackRelinks.Num() > 0)
	{
		RepairTrackRelinks(false); // right away
		MarkCheck(TrackRelinkCheckFrame); // and once more next frame, when the old tracks are destroyed
	}
	return bWaiting;
}

void APTSubsystem::RepairTrackRelinks(bool bFinal)
{
	// end connections of split railway tracks: the outer side must point to the new end piece and to nothing of the
	// old track (a leftover counts as a second branch, the train takes it and derails)
	int32 Fixed = 0;
	for (const FPTTrackRelink& Relink : PendingTrackRelinks)
	{
		UFGRailroadTrackConnectionComponent* Other = Relink.Other.Get();
		UFGRailroadTrackConnectionComponent* Piece = Relink.Piece.Get();
		if (!IsValid(Other) || !IsValid(Piece)) continue;
		for (UFGRailroadTrackConnectionComponent* Side : { Other, Piece })
		{
			UFGRailroadTrackConnectionComponent* Wanted = Side == Other ? Piece : Other;
			for (UFGRailroadTrackConnectionComponent* C : Side->GetConnections())
			{
				if (C == Wanted) continue;
				const AFGBuildableRailroadTrack* CTrack = IsValid(C) ? C->GetTrack() : nullptr;
				const bool bGone = !IsValid(C) || !IsValid(CTrack) || CTrack->IsActorBeingDestroyed();
				// outer side: what it had besides the old track; new piece: every outer link of this end (old switch branches)
				const bool bKept = Side == Other
					? Relink.Keep.ContainsByPredicate([C](const TWeakObjectPtr<UFGRailroadTrackConnectionComponent>& K) { return K.Get() == C; })
					: PendingTrackRelinks.ContainsByPredicate([C, Piece](const FPTTrackRelink& R) { return R.Piece.Get() == Piece && R.Other.Get() == C; });
				if (bGone || !bKept)
				{
					if (C) Side->RemoveConnection(C);
					++Fixed;
				}
			}
			Side->ClearInvalidConnections(); // entries the engine already cleared (null)
		}
		if (!Other->GetConnections().Contains(Piece)) { Other->AddConnection(Piece); ++Fixed; }
		if (bFinal)
		{
			UE_LOG(LogPioneerToolkit, Display, TEXT("Long railway track: end %d now %d / %d connections (outer / new piece)"),
				Relink.End, Other->GetConnections().Num(), Piece->GetConnections().Num());
		}
	}
	if (bFinal)
	{
		UE_LOG(LogPioneerToolkit, Display, TEXT("Long railway track: %d end connection fixes"), Fixed);
		PendingTrackRelinks.Reset();
	}
	// the train network (pathfinding, signal blocks, power over the rails) is built again from the connections
	if (AFGRailroadSubsystem* Railroad = AFGRailroadSubsystem::Get(GetWorld())) Railroad->Debug_MarkAllGraphsForFullRebuild();
}

void APTSubsystem::ConnectLooseTrackEnds(AFGBuildableRailroadTrack* Track)
{
	// Log 15.12.2026 (three tests): right after building a track longer than the game allows, its START end is connected
	// to nothing ("ends: 0 + 1 connections"), although it was snapped to a station / track. Trains derail there.
	// So a loose end is connected to the closest free connection that lies on it and faces the other way.
	UWorld* World = GetWorld();
	if (!World || !IsValid(Track)) return;
	for (int32 End = 0; End < 2; ++End)
	{
		UFGRailroadTrackConnectionComponent* Mine = Track->GetConnection(End);
		if (!Mine || Mine->GetConnections().Num() > 0) continue;
		const FVector Location = Mine->GetConnectorLocation();
		const FVector Normal = Mine->GetConnectorNormal();
		UFGRailroadTrackConnectionComponent* Best = nullptr;
		float BestDist = 150.f; // cm
		for (TActorIterator<AFGBuildableRailroadTrack> It(World); It; ++It)
		{
			AFGBuildableRailroadTrack* Other = *It;
			if (!IsValid(Other) || Other == Track) continue;
			for (int32 OtherEnd = 0; OtherEnd < 2; ++OtherEnd)
			{
				UFGRailroadTrackConnectionComponent* Candidate = Other->GetConnection(OtherEnd);
				if (!Candidate) continue;
				const float Dist = FVector::Dist(Candidate->GetConnectorLocation(), Location);
				if (Dist < BestDist) { BestDist = Dist; Best = Candidate; }
			}
		}
		if (!Best)
		{
			UE_LOG(LogPioneerToolkit, Display, TEXT("Railway track end %d: loose, nothing within 1.5 m"), End);
			continue;
		}
		const float Facing = FVector::DotProduct(Normal, Best->GetConnectorNormal());
		const bool bCan = Mine->CanConnectTo(Best);
		const int32 TheirLinks = Best->GetConnections().Num();
		const bool bPlatform = Best->GetTrack() && Best->GetTrack()->GetIsOwnedByPlatform();
		// connect when it faces the other way (a real joint); a free end, or the end of a station platform
		const bool bConnect = Facing < -0.9f && (TheirLinks == 0 || bPlatform);
		UE_LOG(LogPioneerToolkit, Display, TEXT("Railway track end %d: loose, closest %s end %.0f cm away, facing %.2f, it has %d connections, platform %d, CanConnectTo %d -> %s"),
			End, *GetNameSafe(Best->GetOwner()), BestDist, Facing, TheirLinks, bPlatform ? 1 : 0, bCan ? 1 : 0, bConnect ? TEXT("connected") : TEXT("left alone"));
		if (bConnect) Mine->AddConnection(Best);
	}
}
