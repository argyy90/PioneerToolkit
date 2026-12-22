// All resource nodes impure / normal / pure (saved per world in PioneerToolkit_NodePurity).
// Part of APTSubsystem (PTSubsystem.h); the actor itself, tick, menu, HUD and settings are in PTSubsystem.cpp.

#include "PTSubsystem.h"
#include "PTCompat.h"
#include "Engine/World.h"
#include "FGGameState.h"
#include "PTGameAccess.h"
#include "PTSafeFile.h"
#include "PTLog.h"
#include "EngineUtils.h"
#include "PTNodeUpgrade.h"
#include "PTPerf.h"
#include "Dom/JsonObject.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Resources/FGResourceNode.h"

static AFGGameState* PT_NodePurityGameState(const UObject* Ctx)
{
	const UWorld* World = Ctx ? Ctx->GetWorld() : nullptr;
	return World ? World->GetGameState<AFGGameState>() : nullptr;
}

void APTSubsystem::SetAllNodesPurity(int32 Purity, bool bEnable)
{
	if (Purity < 0 || Purity > 2) return;
	if (ForwardGlobal(EPTGlobal::AllNodesPurity, (float)(Purity * 2 + (bEnable ? 1 : 0)))) return;
	// safeguard: a single setting, so switching one on switches the others off; switching off one that is
	// not on (e.g. a second click on a stale menu) changes nothing
	int32 New = Settings.AllNodesPurity;
	if (bEnable) New = Purity;
	else if (Settings.AllNodesPurity == Purity) New = -1;
	if (New == Settings.AllNodesPurity) return;
	Settings.AllNodesPurity = New;
	if (New >= 0) Settings.NodePurityChoice = New;
	Settings.Save();
	// Node Upgrade is paused while one is on (see APTNodeUpgradeSubsystem): close its window, update the hint
	UPTNodeUpgradeWindow::CloseAny();
	NodeHintTimer = 0.f;
	ApplyNodePurity();
}

void APTSubsystem::SetNodePurityChoice(int32 Purity)
{
	if (Purity < 0 || Purity > 2) return;
	if (Settings.AllNodesPurity >= 0) { SetAllNodesPurity(Purity, true); return; } // on: switch the nodes now
	if (Settings.NodePurityChoice == Purity) return;
	Settings.NodePurityChoice = Purity;
	Settings.Save();
}

// The original purity overrides are kept in Saved/PioneerToolkit_NodePurity.json per save session while one of
// all nodes impure / normal / pure is on, because the override itself is saved with the game. They are recorded
// once, when the first mode goes on; switching directly to another mode keeps them, only "off" restores them.
// After "off" they stay in the file until the game was saved with the restored nodes: a save from while it was on
// (loaded without saving in between) still has the forced purities, and gets the originals back when it is loaded.
static FString PT_NodePurityFile()
{
	return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("PioneerToolkit_NodePurity.json"));
}

void APTSubsystem::ApplyNodePurity()
{
	if (IsJoinedClient()) return; // node purity lives on the server
	// game update protection: the purity field may have changed, nothing is read or written (no original gets lost)
	if (PTCompat::IsOff(EPTCompat::NodePurity)) return;
	PTPerf::FScope PerfScope(PTPerf::NodePurity);
	UWorld* World = GetWorld();
	AFGGameState* GS = PT_NodePurityGameState(this);
	if (!World || !GS) return;

	// load the stored originals (every session's): if the file can not be read now, nothing is changed, so no
	// original gets lost; a broken file is kept as a copy
	TSharedPtr<FJsonObject> Root;
	switch (PTSafeFile::LoadJsonObject(PT_NodePurityFile(), Root))
	{
	case PTSafeFile::EResult::Ok: break;
	case PTSafeFile::EResult::Unreadable:
		UE_LOG(LogPioneerToolkit, Warning, TEXT("Node purity: originals file could not be read, nodes left as they are"));
		return;
	default: Root = MakeShared<FJsonObject>(); break;
	}
	const FString SessionName = FPTGameAccess::GetSessionName(GS);
	const FString Session = SessionName.IsEmpty() ? FString(TEXT("default")) : SessionName;
	TSharedPtr<FJsonObject> Originals;
	{
		const TSharedPtr<FJsonObject>* Found = nullptr;
		if (Root->TryGetObjectField(Session, Found) && Found && Found->IsValid()) Originals = *Found;
		else Originals = MakeShared<FJsonObject>();
	}

	const int32 Mode = Settings.AllNodesPurity; // -1 off, else the purity every node gets
	if (Mode < 0 && !Root->HasField(Session)) return; // off and nothing to restore
	auto SaveRoot = [&Root]()
	{
		FString Out;
		FJsonSerializer::Serialize(Root.ToSharedRef(), TJsonWriterFactory<>::Create(&Out));
		return PTSafeFile::SaveText(PT_NodePurityFile(), Out);
	};
	if (Mode >= 0)
	{
		// first the originals into the file, only then the nodes are changed: without a saved original nothing is forced
		bool bNewOriginals = false;
		for (TActorIterator<AFGResourceNode> It(World); It; ++It)
		{
			AFGResourceNode* Node = *It;
			if (!IsValid(Node)) continue;
			// only the first time: a node already forced by another mode keeps its real original
			const FString Key = Node->GetName();
			if (Originals->HasField(Key)) continue;
			Originals->SetNumberField(Key, FPTGameAccess::GetPurityOverride(Node));
			bNewOriginals = true;
		}
		if (bNewOriginals || !Root->HasField(Session))
		{
			Root->SetObjectField(Session, Originals);
			if (!SaveRoot())
			{
				UE_LOG(LogPioneerToolkit, Warning, TEXT("Node purity: originals could not be saved, nodes left as they are"));
				return;
			}
		}
	}

	bool bChanged = false;
	for (TActorIterator<AFGResourceNode> It(World); It; ++It)
	{
		AFGResourceNode* Node = *It;
		if (!IsValid(Node)) continue;
		const FString Key = Node->GetName();
		const uint8 Current = FPTGameAccess::GetPurityOverride(Node);

		if (Mode >= 0)
		{
			if (!Originals->HasField(Key)) continue; // appeared after the originals were saved: left alone
			if (Current != (uint8)Mode)
			{
				Node->SetResourcePurityOverride((EResourcePurity)Mode);
				Node->FlushNetDormancy(); // multiplayer: nodes are dormant, send the new purity
				Node->ForceNetUpdate();
				bChanged = true;
			}
		}
		else
		{
			double Original = 0.0;
			if (Originals->TryGetNumberField(Key, Original))
			{
				if (Current != (uint8)Original)
				{
					Node->SetResourcePurityOverride((EResourcePurity)(uint8)Original);
					Node->FlushNetDormancy(); // multiplayer: nodes are dormant, send the new purity
					Node->ForceNetUpdate();
					bChanged = true;
				}
			}
		}
	}

	// while on: the originals stay in the file (saved above). Off: restored, and forgotten once the game is saved
	// (CheckNodePurityForget); until then a reload of an older save restores them again
	if (Mode < 0) NodePurityForgetAfter = FPlatformTime::Seconds();
	else NodePurityForgetAfter = -1.0;

	if (bChanged) FPTGameAccess::RefreshAllExtractors(World);
}

void APTSubsystem::CheckNodePurityForget()
{
	// cheap: one comparison per tick until the game saved after "off"
	if (NodePurityForgetAfter < 0.0 || GPTLastSaveTime <= NodePurityForgetAfter) return;
	NodePurityForgetAfter = -1.0;
	if (Settings.AllNodesPurity >= 0 || IsJoinedClient()) return; // switched on again: the originals are needed
	const AFGGameState* GS = PT_NodePurityGameState(this);
	if (!GS) return;
	TSharedPtr<FJsonObject> Root;
	if (PTSafeFile::LoadJsonObject(PT_NodePurityFile(), Root) != PTSafeFile::EResult::Ok) return; // kept: restoring again is harmless
	const FString SessionName = FPTGameAccess::GetSessionName(GS);
	const FString Session = SessionName.IsEmpty() ? FString(TEXT("default")) : SessionName;
	if (!Root->HasField(Session)) return;
	Root->RemoveField(Session);
	FString Out;
	FJsonSerializer::Serialize(Root.ToSharedRef(), TJsonWriterFactory<>::Create(&Out));
	if (PTSafeFile::SaveText(PT_NodePurityFile(), Out)) UE_LOG(LogPioneerToolkit, Display, TEXT("Node purity: game saved with the original purities, stored originals of '%s' removed"), *Session);
}

