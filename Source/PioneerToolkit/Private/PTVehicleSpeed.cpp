// "Vehicles" card: full speed in curves and uphill, for trucks / tractors / explorers (autopilot) and for trains.
//
// Curves
//   Wheeled vehicles: the autopilot has a curvature speed limit curve (curvature -> max speed). It becomes flat and high.
//   Trains: no speed limit in curves, only extra rolling friction on curved track. Its coefficient becomes 0.
// Uphill
//   Gravity is not something to switch off, so the engine is made SlopeFactor times stronger and drag and rolling
//   resistance by the same factor: on flat ground both grow together (same top speed, same acceleration feel),
//   uphill gravity only counts 1/SlopeFactor as much. Braking is not touched.
// Only values of the game's components are changed (class templates and the vehicles in the world), every original
// is kept and given back when the option is turned off or the world ends.

#include "PTSubsystem.h"
#include "PTCompat.h"
#include "PTRemoteCallObject.h"
#include "PTLog.h"

#include "WheeledVehicles/FGVehicleAutopilotComponent.h"
#include "FGRailroadVehicleMovementComponent.h"
#include "FGLocomotiveMovementComponent.h"
#include "Curves/CurveFloat.h"
#include "UObject/UObjectIterator.h"

namespace
{
	constexpr float SlopeFactor = 5.f;
	constexpr float NoCurveLimitMs = 1000.f; // m/s, far above any vehicle

	template <typename T>
	T* VsStruct(UObject* Object, UClass* Class, const TCHAR* Name)
	{
		const FStructProperty* Prop = FindFProperty<FStructProperty>(Class, Name);
		// found by name: after a game update it must still be the same struct (game update protection)
		if (Prop && Prop->Struct != T::StaticStruct())
		{
			PTCompat::Disable(EPTCompat::VehicleSpeed, FString::Printf(TEXT("%s has another type"), Name));
			return nullptr;
		}
		return Prop ? Prop->ContainerPtrToValuePtr<T>(Object) : nullptr;
	}

	float* VsFloat(UObject* Object, UClass* Class, const TCHAR* Name)
	{
		const FFloatProperty* Prop = FindFProperty<FFloatProperty>(Class, Name);
		return Prop ? Prop->ContainerPtrToValuePtr<float>(Object) : nullptr;
	}

	/** the curve's own data (an external curve asset is copied in, so the asset itself is never changed) */
	FRuntimeFloatCurve VsLocalCopy(const FRuntimeFloatCurve& In)
	{
		FRuntimeFloatCurve Out = In;
		if (Out.ExternalCurve)
		{
			Out.EditorCurveData = Out.ExternalCurve->FloatCurve;
			Out.ExternalCurve = nullptr;
		}
		return Out;
	}

	FRuntimeFloatCurve VsScaled(const FRuntimeFloatCurve& In, float Factor)
	{
		FRuntimeFloatCurve Out = VsLocalCopy(In);
		for (FRichCurveKey& Key : Out.EditorCurveData.Keys)
		{
			Key.Value *= Factor;
			Key.ArriveTangent *= Factor;
			Key.LeaveTangent *= Factor;
		}
		if (Out.EditorCurveData.DefaultValue != MAX_flt) Out.EditorCurveData.DefaultValue *= Factor;
		return Out;
	}

	FRuntimeFloatCurve VsFlat(float Value)
	{
		FRuntimeFloatCurve Out;
		Out.EditorCurveData.AddKey(0.f, Value);
		return Out;
	}

	bool VsIsTemplate(const UObject* Object) { return Object->IsTemplate(); }
}

void APTSubsystem::KeepCurveAssetsAlive(const FPTVehicleSpeedOriginal& Orig)
{
	// a curve asset used by the original: while our copy replaces it, nothing else may hold it anymore, so the garbage
	// collector would delete it and the kept original would point to nothing (crash when it is used again)
	for (const FRuntimeFloatCurve* Curve : { &Orig.Curvature, &Orig.Tractive })
	{
		if (Curve->ExternalCurve) VehicleCurveKeepAlive.AddUnique(Curve->ExternalCurve);
	}
}

void APTSubsystem::SetVehicleSpeedOption(int32 Index, bool bEnable)
{
	if (ForwardGlobal(EPTGlobal::VehicleOption, (float)(FMath::Clamp(Index, 0, 3) * 2 + (bEnable ? 1 : 0)))) return;
	switch (Index)
	{
	case 0: Settings.bVehicleCurveFullSpeed = bEnable; break;
	case 1: Settings.bVehicleSlopeFullSpeed = bEnable; break;
	case 2: Settings.bTrainCurveFullSpeed = bEnable; break;
	default: Settings.bTrainSlopeFullSpeed = bEnable; break;
	}
	Settings.Save();
	ApplyVehicleSpeed();
}

void APTSubsystem::SetVehicleSpeedRow(int32 Kind, bool bEnable)
{
	const int32 Row = Kind == 0 ? 0 : 1;
	// on: vehicles and trains (the default), off: both
	if (GetVehicleSpeedOption(Row) == bEnable && GetVehicleSpeedOption(Row + 2) == bEnable) return;
	if (IsJoinedClient())
	{
		SetVehicleSpeedOption(Row, bEnable); // both go to the server
		SetVehicleSpeedOption(Row + 2, bEnable);
		return;
	}
	if (Row == 0) { Settings.bVehicleCurveFullSpeed = bEnable; Settings.bTrainCurveFullSpeed = bEnable; }
	else { Settings.bVehicleSlopeFullSpeed = bEnable; Settings.bTrainSlopeFullSpeed = bEnable; }
	Settings.Save();
	ApplyVehicleSpeed();
}

bool APTSubsystem::GetVehicleSpeedOption(int32 Index) const
{
	switch (Index)
	{
	case 0: return Settings.bVehicleCurveFullSpeed;
	case 1: return Settings.bVehicleSlopeFullSpeed;
	case 2: return Settings.bTrainCurveFullSpeed;
	default: return Settings.bTrainSlopeFullSpeed;
	}
}

void APTSubsystem::ApplyVehicleSpeed()
{
	if (IsJoinedClient() || PTCompat::IsOff(EPTCompat::VehicleSpeed)) return; // vehicles are driven by the server
	const bool bAny = Settings.bVehicleCurveFullSpeed || Settings.bVehicleSlopeFullSpeed || Settings.bTrainCurveFullSpeed || Settings.bTrainSlopeFullSpeed;
	if (!bAny && VehicleSpeedOriginal.Num() == 0) return;

	UClass* AutoClass = UFGVehicleAutopilotComponent::StaticClass();
	UClass* RailClass = UFGRailroadVehicleMovementComponent::StaticClass();
	UClass* LocoClass = UFGLocomotiveMovementComponent::StaticClass();
	int32 Changed = 0;

	// templates first (new vehicles copy them), then the vehicles in the world; every object is set from the original
	// of its template, so doing it again never stacks up
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		for (TObjectIterator<UFGVehicleAutopilotComponent> It; It; ++It)
		{
			UFGVehicleAutopilotComponent* C = *It;
			if (!IsValid(C) || VsIsTemplate(C) != (Pass == 0)) continue;
			UObject* Key = Pass == 0 ? C : C->GetArchetype();
			FPTVehicleSpeedOriginal* Orig = Key ? VehicleSpeedOriginal.Find(Key) : nullptr;
			FRuntimeFloatCurve* Curvature = VsStruct<FRuntimeFloatCurve>(C, AutoClass, TEXT("mCurvatureSpeedLimitCurve"));
			FRuntimeFloatCurve* Tractive = VsStruct<FRuntimeFloatCurve>(C, AutoClass, TEXT("mTractiveEffortCurve"));
			float* Drag = VsFloat(C, AutoClass, TEXT("mDragCoefficient"));
			float* Roll = VsFloat(C, AutoClass, TEXT("mRollingResistanceCoefficient"));
			if (!Curvature || !Tractive || !Drag || !Roll) continue;
			if (!Orig)
			{
				if (!bAny) continue; // nothing changed on it
				Orig = &VehicleSpeedOriginal.Add(Pass == 0 ? C : static_cast<UObject*>(C));
				Orig->Curvature = *Curvature;
				Orig->Tractive = *Tractive;
				Orig->Drag = *Drag;
				Orig->Roll = *Roll;
				KeepCurveAssetsAlive(*Orig);
			}
			const float K = Settings.bVehicleSlopeFullSpeed ? SlopeFactor : 1.f;
			*Curvature = Settings.bVehicleCurveFullSpeed ? VsFlat(NoCurveLimitMs) : Orig->Curvature;
			*Tractive = K > 1.f ? VsScaled(Orig->Tractive, K) : Orig->Tractive;
			*Drag = Orig->Drag * K;
			*Roll = Orig->Roll * K;
			++Changed;
		}

		for (TObjectIterator<UFGRailroadVehicleMovementComponent> It; It; ++It)
		{
			UFGRailroadVehicleMovementComponent* C = *It;
			if (!IsValid(C) || VsIsTemplate(C) != (Pass == 0)) continue;
			UObject* Key = Pass == 0 ? C : C->GetArchetype();
			FPTVehicleSpeedOriginal* Orig = Key ? VehicleSpeedOriginal.Find(Key) : nullptr;
			const bool bLoco = C->IsA(LocoClass);
			float* Drag = VsFloat(C, RailClass, TEXT("mDragCoefficient"));
			float* Roll = VsFloat(C, RailClass, TEXT("mRollingResistanceCoefficient"));
			float* CurveRes = VsFloat(C, RailClass, TEXT("mCurvatureResistanceCoefficient"));
			FRuntimeFloatCurve* Tractive = bLoco ? VsStruct<FRuntimeFloatCurve>(C, LocoClass, TEXT("mTractiveEffortCurve")) : nullptr;
			if (!Drag || !Roll || !CurveRes || (bLoco && !Tractive)) continue;
			if (!Orig)
			{
				if (!bAny) continue;
				Orig = &VehicleSpeedOriginal.Add(Pass == 0 ? C : static_cast<UObject*>(C));
				Orig->Drag = *Drag;
				Orig->Roll = *Roll;
				Orig->CurveRes = *CurveRes;
				if (Tractive) Orig->Tractive = *Tractive;
				KeepCurveAssetsAlive(*Orig);
			}

			const float K = Settings.bTrainSlopeFullSpeed ? SlopeFactor : 1.f;
			*CurveRes = Settings.bTrainCurveFullSpeed ? 0.f : Orig->CurveRes;
			*Drag = Orig->Drag * K;
			*Roll = Orig->Roll * K;
			if (Tractive) *Tractive = K > 1.f ? VsScaled(Orig->Tractive, K) : Orig->Tractive;
			++Changed;
		}
	}

	for (auto It = VehicleSpeedOriginal.CreateIterator(); It; ++It) if (!It->Key.IsValid()) It.RemoveCurrent();
	if (!bAny) { VehicleSpeedOriginal.Reset(); VehicleCurveKeepAlive.Reset(); } // everything is original again
	if (Changed != LastVehicleSpeedCount)
	{
		LastVehicleSpeedCount = Changed;
		UE_LOG(LogPioneerToolkit, Display, TEXT("Vehicle speed: %d vehicle parts set (curves %d/%d, uphill %d/%d for vehicles/trains)"), Changed,
			Settings.bVehicleCurveFullSpeed ? 1 : 0, Settings.bTrainCurveFullSpeed ? 1 : 0, Settings.bVehicleSlopeFullSpeed ? 1 : 0, Settings.bTrainSlopeFullSpeed ? 1 : 0);
	}
}

void APTSubsystem::RestoreVehicleSpeed()
{
	const FPTSettings Saved = Settings;
	Settings.bVehicleCurveFullSpeed = Settings.bVehicleSlopeFullSpeed = Settings.bTrainCurveFullSpeed = Settings.bTrainSlopeFullSpeed = false;
	ApplyVehicleSpeed();
	Settings.bVehicleCurveFullSpeed = Saved.bVehicleCurveFullSpeed;
	Settings.bVehicleSlopeFullSpeed = Saved.bVehicleSlopeFullSpeed;
	Settings.bTrainCurveFullSpeed = Saved.bTrainCurveFullSpeed;
	Settings.bTrainSlopeFullSpeed = Saved.bTrainSlopeFullSpeed;
}
