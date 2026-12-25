// Game update protection (2.0.1): checks at the start of the game that the game classes the toolkit touches directly
// still look like the ones it was built against. A feature whose class or field changed is turned off (PTCompat).
#include "PTGameAccess.h"
#include "PTCompat.h"
#include "PTLog.h"
#include "Misc/CoreDelegates.h"
#include "Engine/Engine.h"
#include "UObject/UObjectGlobals.h"

#include "FGCharacterMovementComponent.h"
#include "FGSchematic.h"
#include "FGSchematicManager.h"
#include "Resources/FGResourceNode.h"
#include "Resources/FGResourceNodeBase.h"
#include "Buildables/FGBuildableGeneratorGeoThermal.h"
#include "Buildables/FGBuildableFactory.h"
#include "Buildables/FGBuildableGenerator.h"
#include "Buildables/FGBuildableGeneratorFuel.h"
#include "Buildables/FGBuildableManufacturer.h"
#include "Buildables/FGBuildableResourceExtractor.h"
#include "Buildables/FGBuildableResourceExtractorBase.h"
#include "Hologram/FGHologram.h"
#include "Hologram/FGConveyorLiftHologram.h"
#include "Hologram/FGVehiclePathSegmentHologram.h"
#include "WheeledVehicles/FGVehiclePathPreset.h"
#include "FGBuildableSubsystem.h"
#include "Resources/FGItemDescriptor.h"
#include "Resources/FGEquipmentDescriptor.h"
#include "Equipment/FGJetPack.h"
#include "Equipment/FGHoverPack.h"
#include "FGGameState.h"
#include "FGSaveSession.h"
#include "Buildables/FGCentralStorageContainer.h"
#include "Buildables/FGBuildableTrainPlatformCargo.h"
#include "FGCharacterBase.h"
#include "FGSkySphere.h"
#include "Creature/Enemy/FGCrabHatcher.h"
#include "Creature/FGCreatureDescriptor.h"
#include "FGPhotoModeComponent.h"
#include "FGHUD.h"
#include "FGGamePhaseManager.h"
#include "FGFactoryBlueprintTypes.h"
#include "FGRemoteCallObject.h"

namespace
{
	/** the game's class by its name (no StaticClass: some classes are not exported, e.g. UFGBlueprintSubCategory) */
	UClass* PT_GameClass(const TCHAR* CppName)
	{
		// "AFGSkySphere" -> /Script/FactoryGame.FGSkySphere
		return FindObject<UClass>(nullptr, *(FString(TEXT("/Script/FactoryGame.")) + (CppName + 1)));
	}

	/** native class size of the running game against the size the toolkit was compiled with */
	bool PT_CheckClass(EPTCompat Feature, const TCHAR* CppName, int32 CompiledSize, UClass*& OutClass)
	{
		OutClass = PT_GameClass(CppName);
		if (!OutClass)
		{
			PTCompat::Disable(Feature, FString::Printf(TEXT("class %s not found"), CppName));
			return false;
		}
		const int32 RunningSize = OutClass->GetPropertiesSize();
		if (RunningSize != CompiledSize)
		{
			PTCompat::Disable(Feature, FString::Printf(TEXT("class %s has another size (%d, toolkit: %d)"), CppName, RunningSize, CompiledSize));
			return false;
		}
		return true;
	}

	/** a saved field (UPROPERTY): still there, same place, same size */
	void PT_CheckMember(EPTCompat Feature, UClass* Class, const TCHAR* CppName, const TCHAR* Member, int32 CompiledOffset, int32 CompiledSize)
	{
		if (!Class) return;
		const FProperty* Prop = FindFProperty<FProperty>(Class, Member);
		if (!Prop)
		{
			PTCompat::Disable(Feature, FString::Printf(TEXT("%s::%s not found"), CppName, Member));
		}
		else if (Prop->GetOffset_ForInternal() != CompiledOffset || Prop->GetSize() != CompiledSize)
		{
			PTCompat::Disable(Feature, FString::Printf(TEXT("%s::%s moved (offset %d size %d, toolkit: %d / %d)"), CppName, Member,
				Prop->GetOffset_ForInternal(), Prop->GetSize(), CompiledOffset, CompiledSize));
		}
	}
}

// one class: its size must match, else the feature is off and its fields are not looked at
// (each feature in its own { } block: a class checked for two features gets its variables twice)
#define PT_CLASS(Feature, Class) \
	UClass* Class##_Running = nullptr; \
	const bool Class##_Ok = PT_CheckClass(EPTCompat::Feature, TEXT(#Class), (int32)sizeof(Class), Class##_Running); \
	(void)Class##_Ok; (void)Class##_Running
// one field of a checked class (only fields with UPROPERTY: the others are covered by the class size)
#define PT_MEMBER(Feature, Class, Member) \
	if (Class##_Ok) PT_CheckMember(EPTCompat::Feature, Class##_Running, TEXT(#Class), TEXT(#Member), (int32)STRUCT_OFFSET(Class, Member), (int32)sizeof(((Class*)nullptr)->Member))

void FPTGameAccess::CheckGameLayout()
{
	static bool bDone = false;
	if (bDone) return;
	bDone = true;

	const int32 Build = PTCompat::GameBuild();
	if (PTCompat::IsGameUpdated())
	{
		UE_LOG(LogPioneerToolkit, Warning, TEXT("Game update protection: game build %d, toolkit built for %d. Checking the game classes the toolkit uses."), Build, PTCompat::BuiltForGameBuild);
	}

	// the toolkit's own network object is built on the game's: if that changed, nothing of the toolkit is safe
	{
		UClass* Running = nullptr;
		if (!PT_CheckClass(EPTCompat::Fly, TEXT("UFGRemoteCallObject"), (int32)sizeof(UFGRemoteCallObject), Running))
		{
			for (int32 i = 0; i < (int32)EPTCompat::Count; ++i) PTCompat::Disable((EPTCompat)i, TEXT("UFGRemoteCallObject changed"));
		}
	}

	{
		// Fly
		PT_CLASS(Fly, UFGCharacterMovementComponent);
		PT_MEMBER(Fly, UFGCharacterMovementComponent, mMaxFlySprintSpeed);
		PT_MEMBER(Fly, UFGCharacterMovementComponent, mVerticalFlyingSpeed);
		PT_MEMBER(Fly, UFGCharacterMovementComponent, mVerticalFlyingSprintSpeed);
	}
	{
		// No research time, hard drive time
		PT_CLASS(ResearchTime, UFGSchematic);
		PT_MEMBER(ResearchTime, UFGSchematic, mTimeToComplete);
	}
	{
		// All nodes, Node Upgrade
		PT_CLASS(NodePurity, AFGResourceNode);
		PT_MEMBER(NodePurity, AFGResourceNode, mPurityOverride);
		PT_CLASS(NodePurity, AFGBuildableGeneratorGeoThermal);
		PT_MEMBER(NodePurity, AFGBuildableGeneratorGeoThermal, mExtractableResource);
		PT_CLASS(NodePurity, AFGNodeMeshActor);
		PT_MEMBER(NodePurity, AFGNodeMeshActor, mNodeActor);
	}
	{
		// Unlimited length, Stubby lifts, long vehicle paths
		PT_CLASS(BuildLength, AFGHologram);
		PT_CLASS(BuildLength, AFGConveyorLiftHologram);
		PT_MEMBER(BuildLength, AFGConveyorLiftHologram, mSnappedConnectionComponents);
		PT_MEMBER(BuildLength, AFGConveyorLiftHologram, mSnappedPassthroughs);
		PT_MEMBER(BuildLength, AFGConveyorLiftHologram, mTopTransform);
		PT_CLASS(BuildLength, AFGVehiclePathSegmentHologram);
		PT_MEMBER(BuildLength, AFGVehiclePathSegmentHologram, mPathSplineComponent);
		PT_MEMBER(BuildLength, AFGVehiclePathSegmentHologram, mCurrentPathValidationInfo);
		PT_MEMBER(BuildLength, AFGVehiclePathSegmentHologram, mCurrentPathValidationVehicleClass);
		PT_MEMBER(BuildLength, AFGVehiclePathSegmentHologram, mPathValidationResultToDisqualifier);
		PT_MEMBER(BuildLength, AFGVehiclePathSegmentHologram, mSplineMeshComponents);
		PT_CLASS(BuildLength, UFGVehiclePathPreset);
		PT_MEMBER(BuildLength, UFGVehiclePathPreset, mPathValidationConfig);
	}
	{
		// Mass upgrade tool (the item, and the belt repair after an upgrade)
		PT_CLASS(MassUpgrade, AFGBuildableSubsystem);
		PT_CLASS(MassUpgrade, UFGItemDescriptor);
		PT_MEMBER(MassUpgrade, UFGItemDescriptor, mCachedStackSize);
		PT_MEMBER(MassUpgrade, UFGItemDescriptor, mSmallIcon);
		PT_MEMBER(MassUpgrade, UFGItemDescriptor, mPersistentBigIcon);
		PT_CLASS(MassUpgrade, UFGEquipmentDescriptor);
		PT_MEMBER(MassUpgrade, UFGEquipmentDescriptor, mEquipmentClass);
	}
	{
		// Jetpack fuel with No cost
		PT_CLASS(JetpackFuel, AFGJetPack);
		PT_MEMBER(JetpackFuel, AFGJetPack, mSelectedFuelType);
		PT_MEMBER(JetpackFuel, AFGJetPack, mAllowedFuelTypes);
	}
	{
		// Hoverpack: its own fields are only read and written by name (PTHoverpack.cpp), the hooks also use the movement component's
		PT_CLASS(Hoverpack, AFGHoverPack);
		PT_CLASS(Hoverpack, UFGCharacterMovementComponent);
	}
	{
		// play time counter, autosave timer
		PT_CLASS(PlayTime, AFGGameState);
		PT_MEMBER(PlayTime, AFGGameState, mPlayDurationWhenLoaded);
		PT_CLASS(PlayTime, UFGSaveSession);
		PT_MEMBER(PlayTime, UFGSaveSession, mAutosaveInterval);
	}
	{
		// Depot upload
		PT_CLASS(DepotUpload, AFGCentralStorageContainer);
		PT_MEMBER(DepotUpload, AFGCentralStorageContainer, mUploadTimer);
		PT_MEMBER(DepotUpload, AFGCentralStorageContainer, mTimeToUpload);
	}
	{
		// Train stations keep running
		PT_CLASS(TrainStations, AFGBuildableTrainPlatform);
		PT_MEMBER(TrainStations, AFGBuildableTrainPlatform, mPlatformDockingStatus);
		PT_CLASS(TrainStations, AFGBuildableTrainPlatformCargo);
		PT_MEMBER(TrainStations, AFGBuildableTrainPlatformCargo, mInventory);
	}
	{
		// No fall damage
		PT_CLASS(FallDamage, AFGCharacterBase);
		PT_MEMBER(FallDamage, AFGCharacterBase, mFallDamageCurveOverride);
	}
	{
		// Weather
		PT_CLASS(Weather, AFGSkySphere);
		PT_MEMBER(Weather, AFGSkySphere, mTimeUntilNextWeatherState);
	}
	{
		// creature health bars and filter
		PT_CLASS(Creatures, AFGCrabHatcher);
		PT_MEMBER(Creatures, AFGCrabHatcher, mCurrentHealth);
		PT_CLASS(Creatures, UFGCreatureDescriptor);
		PT_MEMBER(Creatures, UFGCreatureDescriptor, mCreatureClass);
	}
	{
		// game events the toolkit listens to (a class used by several features is checked once for each)
		PT_CLASS(Notices, AFGGameState);
		PT_MEMBER(Notices, AFGGameState, mOnAutoSaveTimeNotification);
		PT_MEMBER(Notices, AFGGameState, mOnAutoSaveFinished);
	}
	{
		// machine inspect: public getters only, but some of them are inline (they read the fields where they were built)
		PT_CLASS(Inspect, AFGCharacterPlayer);
		PT_CLASS(Inspect, AFGBuildableFactory);
		PT_CLASS(Inspect, AFGBuildableManufacturer);
		PT_CLASS(Inspect, AFGBuildableResourceExtractorBase);
		PT_CLASS(Inspect, AFGBuildableResourceExtractor);
		PT_CLASS(Inspect, AFGBuildableGenerator);
		PT_CLASS(Inspect, AFGBuildableGeneratorFuel);
	}
	{
		// activity log: building
		PT_CLASS(ActivityBuild, AFGGameState);
		PT_MEMBER(ActivityBuild, AFGGameState, mOnActorsConstructedByPlayer);
	}
	{
		// unlocks: Iris moments, activity log
		PT_CLASS(Unlocks, AFGSchematicManager);
		PT_MEMBER(Unlocks, AFGSchematicManager, PurchasedSchematicDelegate);
		PT_MEMBER(Unlocks, AFGSchematicManager, PurchasedSchematicInstigatorDelegate);
	}
	{
		// photo mode
		PT_CLASS(PhotoMode, UFGPhotoModeComponent);
		PT_MEMBER(PhotoMode, UFGPhotoModeComponent, mOnPhotoModeToggled);
		PT_CLASS(PhotoMode, AFGHUD);
		PT_MEMBER(PhotoMode, AFGHUD, mOnPumpiModeChanged);
		PT_MEMBER(PhotoMode, AFGHUD, mOnPartialPumpiModeChanged);
	}
	{
		// Iris: space elevator moments
		PT_CLASS(IrisPhases, AFGGamePhaseManager);
		PT_MEMBER(IrisPhases, AFGGamePhaseManager, mOnCurrentGamePhaseUpdated);
		PT_MEMBER(IrisPhases, AFGGamePhaseManager, mOnGameCompleted);
	}
	{
		// keeping the blueprint sorting
		PT_CLASS(Blueprints, UFGBlueprintCategory);
		PT_MEMBER(Blueprints, UFGBlueprintCategory, mSubCategories);
		PT_MEMBER(Blueprints, UFGBlueprintCategory, mIsUndefined);
		PT_CLASS(Blueprints, UFGBlueprintSubCategory);
		PT_MEMBER(Blueprints, UFGBlueprintSubCategory, mBlueprintDescriptors);
		PT_MEMBER(Blueprints, UFGBlueprintSubCategory, mIsUndefined);
	}

	if (PTCompat::AnyOff())
	{
		UE_LOG(LogPioneerToolkit, Warning, TEXT("Game update protection: some features are turned off for this game session (game build %d, toolkit built for %d)"), Build, PTCompat::BuiltForGameBuild);
	}
	else
	{
		UE_LOG(LogPioneerToolkit, Display, TEXT("Game update protection: all game classes match (game build %d, toolkit built for %d)"), Build, PTCompat::BuiltForGameBuild);
	}
}

#undef PT_CLASS
#undef PT_MEMBER

void FPTGameAccess::ScheduleGameLayoutCheck()
{
	// the game's classes are complete once the engine is up; the toolkit's features only run in a world after that
	if (GEngine && GEngine->IsInitialized()) CheckGameLayout();
	else FCoreDelegates::OnPostEngineInit.AddStatic(&FPTGameAccess::CheckGameLayout);
}
