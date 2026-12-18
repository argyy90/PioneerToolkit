// "Sink everything": the AWESOME Sink takes every item, also the ones the game refuses (power shards, somersloops,
// hard drives, creature parts, ...). The sink subsystem keeps a table of points per item (mCachedResourceSinkPoints,
// built when the world starts); items missing there are added with points, and removed again when switched off.

#include "PTSubsystem.h"
#include "PTRemoteCallObject.h"
#include "PTPerf.h"
#include "PTLog.h"

#include "FGResourceSinkSubsystem.h"
#include "Resources/FGItemDescriptor.h"
#include "UObject/UObjectIterator.h"

namespace
{
	using FSinkTable = TMap<TSubclassOf<UFGItemDescriptor>, FResourceSinkValuePair32>;

	FSinkTable* GetSinkTable(AFGResourceSinkSubsystem* Sink)
	{
		static const FMapProperty* Prop = FindFProperty<FMapProperty>(AFGResourceSinkSubsystem::StaticClass(), TEXT("mCachedResourceSinkPoints"));
		return Sink && Prop ? Prop->ContainerPtrToValuePtr<FSinkTable>(Sink) : nullptr;
	}

	/** points for items the game does not sink (values from the Satisfactory community lists) */
	int32 PointsFor(const UClass* Item)
	{
		struct FEntry { const TCHAR* Name; int32 Points; };
		static const FEntry Table[] = {
			{ TEXT("Desc_HogParts_C"), 250 }, { TEXT("Desc_StingerParts_C"), 250 }, { TEXT("Desc_SpitterParts_C"), 250 }, { TEXT("Desc_HatcherParts_C"), 250 },
			{ TEXT("Desc_AlienProtein_C"), 500 },
			{ TEXT("Desc_Shroom_C"), 5 }, { TEXT("Desc_Berry_C"), 5 }, { TEXT("Desc_Nut_C"), 5 },
			{ TEXT("Desc_Crystal_C"), 1000 }, { TEXT("Desc_Crystal_mk2_C"), 2500 }, { TEXT("Desc_Crystal_mk3_C"), 5000 },
			{ TEXT("Desc_WAT2_C"), 5000 }, { TEXT("Desc_WAT1_C"), 5000 },
			{ TEXT("Desc_HardDrive_C"), 1000 },
			{ TEXT("Desc_CrystalShard_C"), 12160 },
			{ TEXT("Desc_HUBParts_C"), 1 },
		};
		const FString Name = Item ? Item->GetName() : FString();
		for (const FEntry& Entry : Table) if (Name == Entry.Name) return Entry.Points;
		return 1; // anything else
	}
}

void APTSubsystem::SetSinkEverything(bool bEnable)
{
	if (ForwardGlobal(EPTGlobal::SinkEverything, bEnable)) return;
	Settings.bSinkEverything = bEnable;
	Settings.Save();
	ApplySinkEverything();
	ApplyDiscardOverride();
}

void APTSubsystem::SetTrashEverything(bool bEnable)
{
	if (ForwardGlobal(EPTGlobal::TrashEverything, bEnable)) return;
	Settings.bTrashEverything = bEnable;
	Settings.Save();
	ApplyDiscardOverride();
}

void APTSubsystem::ApplyDiscardOverride()
{
	PTPerf::FScope PerfScope(PTPerf::Discard);
	// items flagged "can not be discarded" (power shards, somersloops, ...) are refused by the trash can and the sink:
	// while one of the toggles is on, every item is discardable (class defaults only, nothing is saved)
	static const FBoolProperty* Prop = FindFProperty<FBoolProperty>(UFGItemDescriptor::StaticClass(), TEXT("mCanBeDiscarded"));
	if (!Prop) return;
	const bool bOn = Settings.bSinkEverything || Settings.bTrashEverything;
	if (!bOn)
	{
		for (const TWeakObjectPtr<UClass>& Weak : DiscardChanged)
		{
			if (UClass* Class = Weak.Get()) Prop->SetPropertyValue_InContainer(Class->GetDefaultObject(), false);
		}
		DiscardChanged.Reset();
		return;
	}
	int32 Changed = 0;
	for (TObjectIterator<UClass> It; It; ++It)
	{
		UClass* Class = *It;
		if (!Class->IsChildOf(UFGItemDescriptor::StaticClass()) || Class->HasAnyClassFlags(CLASS_Abstract)) continue;
		UObject* Default = Class->GetDefaultObject(false);
		if (!Default || Prop->GetPropertyValue_InContainer(Default)) continue;
		Prop->SetPropertyValue_InContainer(Default, true);
		DiscardChanged.Add(Class);
		++Changed;
	}
	if (Changed > 0) UE_LOG(LogPioneerToolkit, Display, TEXT("Discard override: %d items can be trashed / sunk now"), Changed);
}

void APTSubsystem::ApplySinkEverything()
{
	PTPerf::FScope PerfScope(PTPerf::SinkTable);
	FSinkTable* Table = GetSinkTable(AFGResourceSinkSubsystem::Get(GetWorld()));
	if (!Table) return;
	if (Table->Num() == 0) return; // not built yet: try again later

	if (!Settings.bSinkEverything)
	{
		for (const TWeakObjectPtr<UClass>& Weak : SinkAddedItems)
		{
			if (UClass* Item = Weak.Get()) Table->Remove(TSubclassOf<UFGItemDescriptor>(Item));
		}
		if (SinkAddedItems.Num() > 0) UE_LOG(LogPioneerToolkit, Display, TEXT("Sink everything off: %d items removed from the sink table"), SinkAddedItems.Num());
		SinkAddedItems.Reset();
		return;
	}

	int32 Added = 0;
	for (const FPTItemEntry& Entry : GetItemList())
	{
		if (!Entry.Class || Table->Contains(Entry.Class)) continue;
		Table->Add(Entry.Class, FResourceSinkValuePair32(EResourceSinkTrack::RST_Default, PointsFor(Entry.Class.Get())));
		SinkAddedItems.Add(Entry.Class.Get());
		++Added;
	}
	if (Added > 0) UE_LOG(LogPioneerToolkit, Display, TEXT("Sink everything: %d items added to the sink table"), Added);
}
