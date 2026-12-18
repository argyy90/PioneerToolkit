// Faster build menu search (Settings page, Performance card; on by default).
// Idea and inspiration: the Snappy Build Menu mod by slyfox (which steps of the menu can wait or be skipped).
// No code was copied; with Snappy installed, this stays off and Snappy does it.
//
// The game's search (Widget_BuildMenu.OnSearchCreateResults, a blueprint function) runs after every letter: it
// asks every recipe for its name, empties the result list and creates a brand new tile widget for every match.
// Putting a tile into the list builds its whole Slate tree and runs its Construct (about 1 ms per tile), so a short
// search like "r" with many building mods is a stutter of several hundred ms. Here that function runs as C++:
//  - recipe names are read once and kept (lower case, per game language),
//  - one tile per recipe is created once and kept together with its built Slate tree: the result list only ever
//    holds the matching tiles (in the game's order, like the game), and taking a tile out of the list or putting it
//    back in rebuilds nothing,
//  - tiles still to be built are built a few per frame, the ones of the current search first, the rest afterwards
//    in the background; the closed menu holds no extra tiles, so opening it costs what it costs in the game,
//  - everything else as in the game: same tile class, same click/hover events, first result highlighted with its
//    info box.
// Enter in the search bar only leaves the search bar (like any search field), it no longer takes the first result.
// First click after typing: leaving the search bar with a mouse click no longer runs the browser's commit handler
// (it moved the focus and turned on a mouse blocker, which ate that click).
//
// How: the blueprint functions get our C++ function as their native function (the original pointer is kept).
// OnSearchCreateResults is also marked native, so calls from other blueprint code reach it too; blueprint calls bring
// their parameters in the caller's script, ProcessEvent calls in the frame. ClearChildren is an engine function
// (already native): ours only acts for the one result list, every other panel goes straight to the engine.
// The game's own search still runs when the switch is off, for an empty search, or when something is missing.
// Every part checks names and parameters first: if the game changes, that part logs a line and stays as in the game.
// Nothing is patched while Snappy Build Menu is installed (it does the same, both at once would clash).
// Client only, changes nothing in the world or the save.

#include "PTBuildMenuSearch.h"
#include "PTBuildMenuOpen.h"
#include "PTSubsystem.h"
#include "PTLog.h"
#include "Dev/PTDev.h"
#include "FGRecipe.h"
#include "Blueprint/UserWidget.h"
#include "Components/PanelSlot.h"
#include "Components/PanelWidget.h"
#include "Components/Widget.h"
#include "Containers/Ticker.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Interfaces/IPluginManager.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "Modules/ModuleManager.h"
#include "Types/SlateEnums.h"
#include "UObject/UnrealType.h"

// named (not anonymous): the unity build merges the anonymous namespaces of several files
namespace PTBuildMenuSearchPrivate
{
	const TCHAR* BuildMenuPath = TEXT("/Game/FactoryGame/Interface/UI/InGame/BuildMenu/Prototype/Widget_BuildMenu.Widget_BuildMenu_C");
	const TCHAR* BrowserPath = TEXT("/Game/FactoryGame/Interface/UI/InGame/BuildMenu/Prototype/BPW_BuildMenu_Browser.BPW_BuildMenu_Browser_C");
	const TCHAR* RecipeButtonPath = TEXT("/Game/FactoryGame/Interface/UI/InGame/BuildMenu/Prototype/Widget_BuildMenuRecipeButton.Widget_BuildMenuRecipeButton_C");

	/** time for putting results into the list: at once per search, then per frame; building other tiles per frame */
	constexpr double SearchBudgetSeconds = 0.008;
	constexpr double FrameBudgetSeconds = 0.004;

	/** the result list's slots without the engine's RemoveChildAt (which throws the child's Slate tree away) */
	struct FPTPanelAccess : public UPanelWidget
	{
		static TArray<TObjectPtr<UPanelSlot>>& GetSlots(UPanelWidget* Panel) { return static_cast<FPTPanelAccess*>(Panel)->Slots; }
		static void SlotRemoved(UPanelWidget* Panel, UPanelSlot* PanelSlot) { static_cast<FPTPanelAccess*>(Panel)->OnSlotRemoved(PanelSlot); }
	};

	bool GEnabled = true;
	bool GInstalled = false;
	/** set while the game's own search runs on our request: the function passes straight on to the blueprint */
	bool GBypass = false;
	/** set while our search calls the browser's InitSearch: its ClearChildren changes nothing (the search sorts the list) */
	bool GInOurSearch = false;

	// --- Widget_BuildMenu ---
	UFunction* GSearchFunc = nullptr;
	FTextProperty* GSearchTextProp = nullptr;
	FNativeFuncPtr GOrigSearch = nullptr;
	FArrayProperty* GAvailableProp = nullptr;      // mAvailableRecipes
	FObjectPropertyBase* GAvailableInner = nullptr;
	FObjectPropertyBase* GBrowserProp = nullptr;   // mBrowser_Builder
	FBoolProperty* GSearchFocusedProp = nullptr;   // mIsSearchFocused (optional)
	UFunction* GBlockMouse = nullptr;
	UFunction* GCreateInfoBox = nullptr;          // (recipe)
	// --- BPW_BuildMenu_Browser ---
	UFunction* GInitSearch = nullptr;
	UFunction* GAddSearchResult = nullptr;        // (widget)
	FObjectPropertyBase* GResultListProp = nullptr; // mSearchNew
	UFunction* GCommitFunc = nullptr;
	FProperty* GCommitMethodProp = nullptr;
	FNativeFuncPtr GOrigCommit = nullptr;
	// --- Widget_BuildMenuRecipeButton ---
	UClass* GButtonClass = nullptr;
	FObjectPropertyBase* GButtonRecipeProp = nullptr; // mRecipe
	FMulticastDelegateProperty* GButtonClicked = nullptr;
	FMulticastDelegateProperty* GButtonHovered = nullptr;
	FMulticastDelegateProperty* GButtonStopHover = nullptr;
	UFunction* GSimulateHovered = nullptr;
	UFunction* GSimulateUnhovered = nullptr;
	UFunction* GResolveHotkey = nullptr;          // optional
	UFunction* GUpdateNewOverlay = nullptr;       // optional
	// --- UPanelWidget (engine) ---
	UFunction* GClearChildrenFunc = nullptr;
	FNativeFuncPtr GOrigClearChildren = nullptr;
	bool GFastReady = false;

	/** recipe -> its name in lower case, in the language of GNamesCulture */
	TMap<UClass*, FString> GNames;
	FString GNamesCulture;

	struct FTile
	{
		UUserWidget* Widget = nullptr;   // rooted while kept
		TSharedPtr<SWidget> Slate;       // keeps its built Slate tree alive while it is out of the list
	};
	/** recipe -> its kept tile */
	TMap<UClass*, FTile> GTiles;
	/** recipes in the list now, in list order */
	TArray<UClass*> GInList;
	/** results of the current search still to be put into the list (in order) */
	TArray<UClass*> GToAppend;
	/** recipes available now, in the game's order */
	TArray<UClass*> GOrder;
	TWeakObjectPtr<UUserWidget> GFirst;
	TWeakObjectPtr<UUserWidget> GMenu;
	TWeakObjectPtr<UObject> GBrowser;
	TWeakObjectPtr<UPanelWidget> GList;
	FTSTicker::FDelegateHandle GTicker;
	double GBackgroundStart = 0.0;

	/** last input was a mouse button press (not a key or a controller) */
	bool GLastInputMouseDown = false;

	class FPTBuildMenuInput : public IInputProcessor
	{
	public:
		virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override {}
		virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent) override { GLastInputMouseDown = false; return false; }
		virtual bool HandleMouseButtonDownEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent) override { GLastInputMouseDown = true; return false; }
		virtual bool HandleMouseButtonDoubleClickEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent) override { GLastInputMouseDown = true; return false; }
		virtual bool HandleAnalogInputEvent(FSlateApplication& SlateApp, const FAnalogInputEvent& InAnalogInputEvent) override
		{
			if (FMath::Abs(InAnalogInputEvent.GetAnalogValue()) > 0.3f) GLastInputMouseDown = false;
			return false;
		}
		virtual const TCHAR* GetDebugName() const override { return TEXT("PioneerToolkitBuildMenuSearch"); }
	};

	// ---- calling blueprint functions ----

	int32 CountParms(const UFunction* Func)
	{
		int32 Count = 0;
		for (TFieldIterator<FProperty> It(Func); It && It->HasAnyPropertyFlags(CPF_Parm); ++It) ++Count;
		return Count;
	}

	/** the function with exactly this many parameters, or null */
	UFunction* FindFunc(const UClass* Class, const TCHAR* Name, int32 Parms)
	{
		UFunction* Func = Class ? Class->FindFunctionByName(Name, EIncludeSuperFlag::ExcludeSuper) : nullptr;
		return (Func && CountParms(Func) == Parms) ? Func : nullptr;
	}

	/** first parameter if it is an object/class parameter */
	FObjectPropertyBase* ObjectParm(const UFunction* Func)
	{
		return Func ? CastField<FObjectPropertyBase>(Func->PropertyLink) : nullptr;
	}

	void CallNoParams(UObject* Obj, UFunction* Func)
	{
		if (Obj && Func) Obj->ProcessEvent(Func, nullptr);
	}

	/** calls a function, its parameters filled by Fill(Parms) */
	template <typename TFill>
	void CallWith(UObject* Obj, UFunction* Func, TFill&& Fill)
	{
		if (!Obj || !Func) return;
		uint8* Parms = (uint8*)FMemory::Malloc(FMath::Max<int32>(Func->ParmsSize, 1), Func->GetMinAlignment());
		FMemory::Memzero(Parms, Func->ParmsSize);
		for (TFieldIterator<FProperty> It(Func); It && It->HasAnyPropertyFlags(CPF_Parm); ++It) It->InitializeValue_InContainer(Parms);
		Fill(Parms);
		Obj->ProcessEvent(Func, Parms);
		for (TFieldIterator<FProperty> It(Func); It && It->HasAnyPropertyFlags(CPF_Parm); ++It) It->DestroyValue_InContainer(Parms);
		FMemory::Free(Parms);
	}

	void CallWithObject(UObject* Obj, UFunction* Func, UObject* Arg)
	{
		FObjectPropertyBase* Prop = ObjectParm(Func);
		if (!Prop) return;
		CallWith(Obj, Func, [Prop, Arg](uint8* Parms) { Prop->SetObjectPropertyValue_InContainer(Parms, Arg); });
	}

	/** the game's own search (blueprint), for what the fast one does not do */
	void RunGameSearch(UObject* Menu, const FText& Text)
	{
		if (!Menu || !GSearchFunc || !GSearchTextProp) return;
		GSearchFunc->FunctionFlags &= ~FUNC_Native; // ProcessEvent then runs it as a script function (our function passes it on)
		{
			TGuardValue<bool> Guard(GBypass, true);
			CallWith(Menu, GSearchFunc, [&Text](uint8* Parms) { *GSearchTextProp->ContainerPtrToValuePtr<FText>(Parms) = Text; });
		}
		GSearchFunc->FunctionFlags |= FUNC_Native;
	}

	// ---- the result list ----

	/** takes the last child out of the list but keeps its Slate tree (RemoveChildAt without ReleaseSlateResources) */
	void SoftRemoveLast(UPanelWidget* List)
	{
		TArray<TObjectPtr<UPanelSlot>>& Slots = FPTPanelAccess::GetSlots(List);
		if (Slots.Num() == 0) return;
		UPanelSlot* PanelSlot = Slots.Pop(EAllowShrinking::No);
		if (!PanelSlot) return;
		if (PanelSlot->Content) PanelSlot->Content->Slot = nullptr;
		FPTPanelAccess::SlotRemoved(List, PanelSlot); // takes it out of the live Slate panel
		PanelSlot->ReleaseSlateResources(false);       // the slot's own pointer only, not the tile
		PanelSlot->Parent = nullptr;
		PanelSlot->Content = nullptr;
	}

	/** takes the list back to its first Keep results */
	void TrimList(UPanelWidget* List, int32 Keep)
	{
		bool bChanged = false;
		while (GInList.Num() > Keep && FPTPanelAccess::GetSlots(List).Num() > 0)
		{
			UClass* Recipe = GInList.Pop(EAllowShrinking::No);
			if (FTile* Tile = GTiles.Find(Recipe))
			{
				if (IsValid(Tile->Widget) && Tile->Widget->GetCachedWidget().IsValid()) Tile->Slate = Tile->Widget->GetCachedWidget();
				if (Tile->Widget == GFirst.Get()) { CallNoParams(Tile->Widget, GSimulateUnhovered); GFirst.Reset(); }
			}
			SoftRemoveLast(List);
			bChanged = true;
		}
		GInList.SetNum(FMath::Min(GInList.Num(), Keep), EAllowShrinking::No);
		if (bChanged) List->InvalidateLayoutAndVolatility();
	}

	void StopTicker()
	{
		if (GTicker.IsValid()) FTSTicker::GetCoreTicker().RemoveTicker(GTicker);
		GTicker.Reset();
	}

	/** tiles let go at closing, destroyed a few per frame (all at once made the closing frame spike) */
	TArray<FTile> GDying;
	FTSTicker::FDelegateHandle GDyingTicker;

	bool TickDying(float)
	{
		const double End = FPlatformTime::Seconds() + 0.0015;
		int32 Done = 0;
		while (Done < GDying.Num() && (Done == 0 || FPlatformTime::Seconds() < End))
		{
			FTile& Tile = GDying[Done++];
			Tile.Slate.Reset();
			if (IsValid(Tile.Widget)) Tile.Widget->RemoveFromRoot();
		}
		GDying.RemoveAt(0, Done, EAllowShrinking::No);
		if (GDying.Num() > 0) return true;
		GDying.Empty();
		GDyingTicker.Reset();
		return false;
	}

	/** lets all tiles still waiting go now */
	void FlushDying()
	{
		if (GDyingTicker.IsValid()) FTSTicker::GetCoreTicker().RemoveTicker(GDyingTicker);
		GDyingTicker.Reset();
		for (FTile& Tile : GDying)
		{
			Tile.Slate.Reset();
			if (IsValid(Tile.Widget)) Tile.Widget->RemoveFromRoot();
		}
		GDying.Empty();
	}

	/** lets all kept tiles go; bTakeOut also takes them out of the result list (the game fills it itself again) */
	void ReleaseTiles(bool bTakeOut, bool bLater = false)
	{
		StopTicker();
		if (!bLater) FlushDying();
		UPanelWidget* List = GList.Get();
		for (TPair<UClass*, FTile>& Pair : GTiles)
		{
			UUserWidget* Widget = Pair.Value.Widget;
			if (!IsValid(Widget)) continue;
			if (bTakeOut && List && Widget->GetParent() == List) Widget->RemoveFromParent();
			if (bLater) GDying.Add(MoveTemp(Pair.Value));
			else Widget->RemoveFromRoot();
		}
		if (bLater && GDying.Num() > 0 && !GDyingTicker.IsValid())
		{
			GDyingTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&TickDying));
		}
		GTiles.Reset(); // drops the kept Slate trees
		GInList.Reset();
		GToAppend.Reset();
		GOrder.Reset();
		GFirst.Reset();
		GMenu.Reset();
		GBrowser.Reset();
		GList.Reset();
	}

	const FString& RecipeName(UClass* Recipe)
	{
		const FString Culture = FInternationalization::Get().GetCurrentLanguage()->GetName();
		if (Culture != GNamesCulture) { GNames.Reset(); GNamesCulture = Culture; }
		if (const FString* Found = GNames.Find(Recipe)) return *Found;
		FString Name;
		if (Recipe->IsChildOf(UFGRecipe::StaticClass())) Name = UFGRecipe::GetRecipeName(TSubclassOf<UFGRecipe>(Recipe)).ToString().ToLower();
		return GNames.Add(Recipe, MoveTemp(Name));
	}

	/** the kept tile of a recipe, created like the game creates it (recipe set before it is built, events to the menu) */
	FTile* GetTile(UClass* Recipe)
	{
		if (FTile* Found = GTiles.Find(Recipe))
		{
			if (IsValid(Found->Widget)) return Found;
			GTiles.Remove(Recipe);
		}
		UUserWidget* Menu = GMenu.Get();
		APlayerController* PC = Menu ? Menu->GetOwningPlayer() : nullptr;
		if (!PC) return nullptr;
		UUserWidget* Widget = CreateWidget<UUserWidget>(PC, GButtonClass);
		if (!Widget) return nullptr;
		GButtonRecipeProp->SetObjectPropertyValue_InContainer(Widget, Recipe);
		auto Bind = [Menu, Widget](FMulticastDelegateProperty* Prop, const TCHAR* FuncName)
		{
			FScriptDelegate Delegate;
			Delegate.BindUFunction(Menu, FName(FuncName));
			Prop->AddDelegate(MoveTemp(Delegate), Widget);
		};
		Bind(GButtonClicked, TEXT("OnRecipeClicked"));
		Bind(GButtonHovered, TEXT("OnRecipeHovered"));
		Bind(GButtonStopHover, TEXT("OnStopHoveringRecipe"));
		Widget->AddToRoot(); // kept between searches; released when the menu or the world goes
		FTile& Tile = GTiles.Add(Recipe);
		Tile.Widget = Widget;
		return &Tile;
	}

	/** highlights the first result like the game does (bForce: also when it already is the first) */
	void UpdateFirst(bool bForce)
	{
		const FTile* Tile = GInList.Num() > 0 ? GTiles.Find(GInList[0]) : nullptr;
		UUserWidget* NewFirst = Tile ? Tile->Widget : nullptr;
		UUserWidget* OldFirst = GFirst.Get();
		if (NewFirst == OldFirst && !bForce) return;
		if (OldFirst && OldFirst != NewFirst) CallNoParams(OldFirst, GSimulateUnhovered);
		GFirst = NewFirst;
		if (!NewFirst) return;
		CallNoParams(NewFirst, GSimulateHovered);
		if (UUserWidget* Menu = GMenu.Get()) CallWithObject(Menu, GCreateInfoBox, GInList[0]);
	}

	/** puts pending results into the list until the time is used up; true: some added */
	bool AppendResults(double Budget)
	{
		UObject* Browser = GBrowser.Get();
		UPanelWidget* List = GList.Get();
		if (!Browser || !List) return false;
		const double End = FPlatformTime::Seconds() + Budget;
		int32 Done = 0;
		for (; Done < GToAppend.Num() && (Done == 0 || FPlatformTime::Seconds() < End); ++Done)
		{
			UClass* Recipe = GToAppend[Done];
			FTile* Tile = GetTile(Recipe);
			if (!Tile) continue;
			const bool bWasBuilt = Tile->Widget->GetCachedWidget().IsValid();
			CallWithObject(Browser, GAddSearchResult, Tile->Widget); // the game's own way into the list
			if (Tile->Widget->GetParent() != List) continue;
			GInList.Add(Recipe);
			Tile->Slate.Reset(); // the list holds it now (and a closed menu may throw it away, like the game's tiles)
			if (bWasBuilt)
			{
				// what the game's fresh tile does in Construct: hotkey number and "new" mark may have changed meanwhile
				CallNoParams(Tile->Widget, GResolveHotkey);
				CallNoParams(Tile->Widget, GUpdateNewOverlay);
			}
		}
		GToAppend.RemoveAt(0, Done, EAllowShrinking::No);
		return Done > 0;
	}

	bool TickBuild(float)
	{
		if (!GEnabled || !GMenu.IsValid() || !GList.IsValid())
		{
			GTicker.Reset();
			return false;
		}
		if (GToAppend.Num() > 0)
		{
			if (AppendResults(FrameBudgetSeconds)) UpdateFirst(false);
			return true;
		}
		// no background building: tiles nobody looked at only made closing (letting them go) and later openings slower
		GTicker.Reset();
		return false;
	}

	void StartTicker()
	{
		if (!GTicker.IsValid()) GTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&TickBuild));
	}

	/** the game emptied the result list (search cleared, menu closed): take the tiles out, keep them */
	void EmptyList()
	{
		GToAppend.Reset();
		if (UPanelWidget* List = GList.Get()) TrimList(List, 0);
		if (UUserWidget* Old = GFirst.Get()) CallNoParams(Old, GSimulateUnhovered);
		GFirst.Reset();
	}

	/** the list belongs to this menu and holds only our results (or it is emptied) */
	bool PrepareList(UUserWidget* Menu, UObject* Browser)
	{
		UPanelWidget* List = Cast<UPanelWidget>(GResultListProp->GetObjectPropertyValue_InContainer(Browser));
		if (!List) return false;
		if (GMenu.Get() != Menu || GBrowser.Get() != Browser || GList.Get() != List)
		{
			ReleaseTiles(true); // tiles send their events to their menu: new menu, new tiles
			GMenu = Menu;
			GBrowser = Browser;
			GList = List;
			GBackgroundStart = FPlatformTime::Seconds();
		}
		// something else changed the list: start it over (our tiles keep their Slate trees)
		bool bValid = List->GetChildrenCount() == GInList.Num();
		for (int32 i = 0; bValid && i < GInList.Num(); ++i)
		{
			const FTile* Tile = GTiles.Find(GInList[i]);
			bValid = Tile && List->GetChildAt(i) == Tile->Widget;
		}
		if (!bValid)
		{
			GInList.Reset();
			for (TPair<UClass*, FTile>& Pair : GTiles)
			{
				if (IsValid(Pair.Value.Widget) && Pair.Value.Widget->GetParent() == List && Pair.Value.Widget->GetCachedWidget().IsValid())
				{
					Pair.Value.Slate = Pair.Value.Widget->GetCachedWidget();
				}
			}
			while (List->GetChildrenCount() > 0)
			{
				UWidget* Child = List->GetChildAt(List->GetChildrenCount() - 1);
				const FTile* Tile = (Child && Child->IsA(GButtonClass)) ? GTiles.Find(Cast<UClass>(GButtonRecipeProp->GetObjectPropertyValue_InContainer(Child))) : nullptr;
				if (Tile && Tile->Widget == Child) SoftRemoveLast(List);
				else List->RemoveChildAt(List->GetChildrenCount() - 1);
			}
			List->InvalidateLayoutAndVolatility();
			GFirst.Reset();
		}

		// recipes available now, in the game's order
		GOrder.Reset();
		TSet<UClass*> Seen;
		FScriptArrayHelper Recipes(GAvailableProp, GAvailableProp->ContainerPtrToValuePtr<void>(Menu));
		for (int32 i = 0; i < Recipes.Num(); ++i)
		{
			UClass* Recipe = Cast<UClass>(GAvailableInner->GetObjectPropertyValue(Recipes.GetRawPtr(i)));
			if (!Recipe || Seen.Contains(Recipe)) continue;
			Seen.Add(Recipe);
			GOrder.Add(Recipe);
		}
		return true;
	}

	/** false: the game's search has to do it */
	bool FastSearch(UUserWidget* Menu, const FText& Text)
	{
		if (!GFastReady) return false;
		UObject* Browser = GBrowserProp->GetObjectPropertyValue_InContainer(Menu);
		if (!Browser || !Menu->GetOwningPlayer()) return false;
		const FString Query = Text.ToString().TrimStartAndEnd().ToLower();
		if (Query.IsEmpty()) return false; // the game shows the normal menu again
		if (!PrepareList(Menu, Browser)) return false;
		UPanelWidget* List = GList.Get();
		TArray<FString> Words;
		Query.ParseIntoArrayWS(Words);

		CallNoParams(Menu, GBlockMouse);
		{
			TGuardValue<bool> Guard(GInOurSearch, true);
			CallNoParams(Browser, GInitSearch); // hides the categories, scrolls to the top (its emptying is left to us)
		}

		TArray<UClass*> Results;
		for (UClass* Recipe : GOrder)
		{
			const FString& Name = RecipeName(Recipe);
			bool bMatch = !Name.IsEmpty();
			for (int32 w = 0; bMatch && w < Words.Num(); ++w) bMatch = Name.Contains(Words[w], ESearchCase::CaseSensitive);
			if (bMatch) Results.Add(Recipe);
		}
		// what is in the list already and still the same stays, the rest is taken out and put in anew (all in order)
		int32 Same = 0;
		while (Same < GInList.Num() && Same < Results.Num() && GInList[Same] == Results[Same]) ++Same;
		TrimList(List, Same);
		GToAppend.Reset();
		GToAppend.Append(Results.GetData() + Same, Results.Num() - Same);
		AppendResults(SearchBudgetSeconds);
		StartTicker(); // the rest of the results, then the background building
		UpdateFirst(true); // as in the game: first result highlighted, its info box shown
		return true;
	}

	void HandleSearch(UObject* Context, const FText& Text)
	{
		UUserWidget* Menu = Cast<UUserWidget>(Context);
		const double Start = FPlatformTime::Seconds();
		const bool bFast = GEnabled && Menu && FastSearch(Menu, Text);
		if (!bFast) RunGameSearch(Context, Text);
		if (PTDev::IsDeveloper())
		{
			UE_LOG(LogPioneerToolkit, Display, TEXT("Developer: build menu search \"%s\" (%s) took %.1f ms, %d in the list, %d to come, %d tiles kept"), *Text.ToString(),
				bFast ? TEXT("toolkit") : TEXT("game"), (FPlatformTime::Seconds() - Start) * 1000.0, GInList.Num(), GToAppend.Num(), GTiles.Num());
		}
	}

	/** OnSearchCreateResults, marked native: from blueprints the text is the next expression in the caller's script,
	 *  from ProcessEvent it is in this function's own frame */
	void Thunk_SearchCreate(UObject* Context, FFrame& Stack, RESULT_DECL)
	{
		if (Stack.Node == GSearchFunc)
		{
			if (GBypass) { GOrigSearch(Context, Stack, RESULT_PARAM); return; } // the game's own search, on our request
			const FText Text = *GSearchTextProp->ContainerPtrToValuePtr<FText>(Stack.Locals);
			HandleSearch(Context, Text);
			return;
		}
		P_GET_PROPERTY(FTextProperty, Z_Param_mText);
		P_FINISH;
		HandleSearch(Context, Z_Param_mText);
	}

	/** UPanelWidget::ClearChildren: for our result list the tiles are taken out but kept */
	void Thunk_ClearChildren(UObject* Context, FFrame& Stack, RESULT_DECL)
	{
		if (!GEnabled || !Context || Context != GList.Get()) { GOrigClearChildren(Context, Stack, RESULT_PARAM); return; }
		P_FINISH;
		if (!GInOurSearch) EmptyList();
	}

	// ---- Enter and the first click after typing ----

	int64 ReadCommitMethod(const void* Locals)
	{
		if (const FByteProperty* ByteProp = CastField<FByteProperty>(GCommitMethodProp)) return *ByteProp->ContainerPtrToValuePtr<uint8>(Locals);
		if (const FEnumProperty* EnumProp = CastField<FEnumProperty>(GCommitMethodProp))
		{
			return EnumProp->GetUnderlyingProperty()->GetSignedIntPropertyValue(EnumProp->ContainerPtrToValuePtr<void>(Locals));
		}
		return -1;
	}

	/** Enter: the keyboard focus goes from the search bar to the build menu (next frame, after the text box is done) */
	void LeaveSearchBar(UObject* Browser)
	{
		TWeakObjectPtr<UObject> WeakBrowser = Browser;
		FTSTicker::GetCoreTicker().AddTicker(TEXT("PioneerToolkitBuildMenuLeaveSearch"), 0.0f, [WeakBrowser](float)
		{
			UUserWidget* BrowserWidget = Cast<UUserWidget>(WeakBrowser.Get());
			if (!BrowserWidget) return false;
			// the menu that holds this browser (the build menu, or the customizer/blueprint tab's own)
			UUserWidget* Menu = BrowserWidget->GetTypedOuter<UUserWidget>();
			if (!Menu) Menu = BrowserWidget;
			if (GSearchFocusedProp && Menu->IsA(GSearchFocusedProp->GetOwnerClass())) GSearchFocusedProp->SetPropertyValue_InContainer(Menu, false);
			Menu->SetFocus();
			if (!Menu->HasAnyUserFocus() && !Menu->HasFocusedDescendants() && FSlateApplication::IsInitialized())
			{
				FSlateApplication::Get().ClearKeyboardFocus(EFocusCause::Cleared); // menu takes no focus: at least out of the search bar
			}
			if (PTDev::IsDeveloper())
			{
				UE_LOG(LogPioneerToolkit, Display, TEXT("Developer: build menu Enter, focus now on the menu: %d"), Menu->HasAnyUserFocus() ? 1 : 0);
			}
			return false;
		});
	}

	/** browser's search bar commit handler (called through its delegate, so always with its own frame) */
	void Thunk_Commit(UObject* Context, FFrame& Stack, RESULT_DECL)
	{
		if (GEnabled && Stack.Node == GCommitFunc && Stack.Locals)
		{
			const int64 Method = ReadCommitMethod(Stack.Locals);
			if (Method == ETextCommit::OnEnter)
			{
				LeaveSearchBar(Context); // like any search field: Enter only leaves it, the results stay
				return;
			}
			if (Method == ETextCommit::OnUserMovedFocus && GLastInputMouseDown)
			{
				return; // left the search bar with a click: the click goes to what was clicked
			}
		}
		GOrigCommit(Context, Stack, RESULT_PARAM);
	}

	// ---- setup ----

	void PatchSearch(UClass* MenuClass)
	{
		UFunction* Func = FindFunc(MenuClass, TEXT("OnSearchCreateResults"), 1);
		GSearchTextProp = Func ? CastField<FTextProperty>(Func->PropertyLink) : nullptr;
		GAvailableProp = FindFProperty<FArrayProperty>(MenuClass, TEXT("mAvailableRecipes"));
		GAvailableInner = GAvailableProp ? CastField<FObjectPropertyBase>(GAvailableProp->Inner) : nullptr;
		GBrowserProp = FindFProperty<FObjectPropertyBase>(MenuClass, TEXT("mBrowser_Builder"));
		GSearchFocusedProp = FindFProperty<FBoolProperty>(MenuClass, TEXT("mIsSearchFocused"));
		GBlockMouse = FindFunc(MenuClass, TEXT("BlockMouse"), 0);
		GCreateInfoBox = FindFunc(MenuClass, TEXT("CreateInfoBox"), 1);
		const bool bMenuOk = GSearchTextProp && GAvailableInner && GBrowserProp && GBlockMouse && ObjectParm(GCreateInfoBox)
			&& MenuClass->FindFunctionByName(TEXT("OnRecipeClicked")) && MenuClass->FindFunctionByName(TEXT("OnRecipeHovered"))
			&& MenuClass->FindFunctionByName(TEXT("OnStopHoveringRecipe"));

		UClass* BrowserClass = StaticLoadClass(UUserWidget::StaticClass(), nullptr, BrowserPath);
		GInitSearch = FindFunc(BrowserClass, TEXT("InitSearch"), 0);
		GAddSearchResult = FindFunc(BrowserClass, TEXT("AddSearchResult"), 1);
		GResultListProp = BrowserClass ? FindFProperty<FObjectPropertyBase>(BrowserClass, TEXT("mSearchNew")) : nullptr;
		const bool bBrowserOk = GInitSearch && ObjectParm(GAddSearchResult) && GResultListProp && GResultListProp->PropertyClass
			&& GResultListProp->PropertyClass->IsChildOf(UPanelWidget::StaticClass());

		GButtonClass = StaticLoadClass(UUserWidget::StaticClass(), nullptr, RecipeButtonPath);
		if (GButtonClass)
		{
			GButtonRecipeProp = FindFProperty<FObjectPropertyBase>(GButtonClass, TEXT("mRecipe"));
			GButtonClicked = FindFProperty<FMulticastDelegateProperty>(GButtonClass, TEXT("OnRecipeClicked"));
			GButtonHovered = FindFProperty<FMulticastDelegateProperty>(GButtonClass, TEXT("OnRecipeHovered"));
			GButtonStopHover = FindFProperty<FMulticastDelegateProperty>(GButtonClass, TEXT("OnStopHoveringRecipe"));
			GSimulateHovered = FindFunc(GButtonClass, TEXT("SimulateOnHovered"), 0);
			GSimulateUnhovered = FindFunc(GButtonClass, TEXT("SimulateOnUnhovered"), 0);
			GResolveHotkey = FindFunc(GButtonClass, TEXT("ResolveHotkeyIndex"), 0);
			GUpdateNewOverlay = FindFunc(GButtonClass, TEXT("UpdateNewItemOverlayVisibility"), 0);
		}
		const bool bButtonOk = GButtonClass && GButtonRecipeProp && GButtonClicked && GButtonHovered && GButtonStopHover && GSimulateHovered && GSimulateUnhovered;

		UFunction* ClearFunc = UPanelWidget::StaticClass()->FindFunctionByName(TEXT("ClearChildren"), EIncludeSuperFlag::ExcludeSuper);
		const bool bPanelOk = ClearFunc && ClearFunc->HasAnyFunctionFlags(FUNC_Native) && CountParms(ClearFunc) == 0 && ClearFunc->GetNativeFunc();

		if (!Func || !bMenuOk || !bBrowserOk || !bButtonOk || !bPanelOk)
		{
			UE_LOG(LogPioneerToolkit, Warning, TEXT("Build menu search: the game's build menu changed (menu %d, browser %d, tile %d, panel %d), its own search stays"),
				Func && bMenuOk ? 1 : 0, bBrowserOk ? 1 : 0, bButtonOk ? 1 : 0, bPanelOk ? 1 : 0);
			return;
		}

		GClearChildrenFunc = ClearFunc;
		GOrigClearChildren = ClearFunc->GetNativeFunc();
		ClearFunc->SetNativeFunc(&Thunk_ClearChildren);
		BrowserClass->AddToRoot();
		GButtonClass->AddToRoot();
		GSearchFunc = Func;
		GOrigSearch = Func->GetNativeFunc();
		Func->SetNativeFunc(&Thunk_SearchCreate);
		Func->FunctionFlags |= FUNC_Native; // blueprint calls go through the native function too
		GFastReady = true;
		UE_LOG(LogPioneerToolkit, Display, TEXT("Build menu search: fast search on (names kept, tiles kept with their Slate trees)"));
	}

	void PatchCommit()
	{
		UClass* BrowserClass = StaticLoadClass(UUserWidget::StaticClass(), nullptr, BrowserPath);
		UFunction* Found = nullptr;
		if (BrowserClass)
		{
			for (TFieldIterator<UFunction> It(BrowserClass, EFieldIteratorFlags::ExcludeSuper); It; ++It)
			{
				const FString Name = It->GetName();
				if (Name.StartsWith(TEXT("BndEvt__mSearchBar_")) && Name.EndsWith(TEXT("_OnTextComitted__DelegateSignature"))) { Found = *It; break; }
			}
		}
		FProperty* MethodProp = nullptr;
		if (Found)
		{
			for (TFieldIterator<FProperty> It(Found); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
			{
				const UEnum* Enum = nullptr;
				if (const FByteProperty* ByteProp = CastField<FByteProperty>(*It)) Enum = ByteProp->Enum;
				else if (const FEnumProperty* EnumProp = CastField<FEnumProperty>(*It)) Enum = EnumProp->GetEnum();
				if (Enum && Enum->GetName() == TEXT("ETextCommit")) MethodProp = *It;
			}
		}
		if (!Found || !MethodProp || Found->GetReturnProperty())
		{
			UE_LOG(LogPioneerToolkit, Warning, TEXT("Build menu search: search commit handler not found or changed, Enter and the first click after typing stay as in the game"));
			return;
		}
		BrowserClass->AddToRoot();
		GCommitFunc = Found;
		GCommitMethodProp = MethodProp;
		GOrigCommit = Found->GetNativeFunc();
		Found->SetNativeFunc(&Thunk_Commit);
		if (FSlateApplication::IsInitialized()) FSlateApplication::Get().RegisterInputPreProcessor(MakeShared<FPTBuildMenuInput>());
		UE_LOG(LogPioneerToolkit, Display, TEXT("Build menu search: Enter leaves the search bar, first click after typing counts"));
	}
}

namespace PTBuildMenuSearch
{
	bool IsSnappyInstalled()
	{
		if (FModuleManager::Get().IsModuleLoaded(TEXT("SnappyBuildMenu"))) return true;
		const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("SnappyBuildMenu"));
		return Plugin.IsValid() && Plugin->IsEnabled();
	}

	void Install()
	{
		if (PTBuildMenuSearchPrivate::GInstalled) return; // the patches stay for the whole game session (the classes are kept loaded)
		PTBuildMenuSearchPrivate::GInstalled = true;
		UClass* MenuClass = StaticLoadClass(UUserWidget::StaticClass(), nullptr, PTBuildMenuSearchPrivate::BuildMenuPath);
		if (!MenuClass)
		{
			UE_LOG(LogPioneerToolkit, Warning, TEXT("Build menu search: Widget_BuildMenu not found, the build menu stays as in the game"));
			return;
		}
		PTDev::DumpBuildMenu(MenuClass); // developer only: what the build menu blueprints contain, to a file
		PTDev::WatchBuildMenu(MenuClass); // developer only: frame times when the build menu opens
		if (IsSnappyInstalled())
		{
			UE_LOG(LogPioneerToolkit, Display, TEXT("Build menu search: Snappy Build Menu is installed, it handles the build menu"));
			PTDev::ProfileBuildMenu(); // developer only: to compare with Snappy's opening
			return;
		}
		MenuClass->AddToRoot(); // never unloaded: the swapped functions must stay
		PTBuildMenuSearchPrivate::PatchSearch(MenuClass);
		PTBuildMenuSearchPrivate::PatchCommit();
		PTBuildMenuOpen::Install(MenuClass); // the opening: steps nobody sees (same switch)
		PTDev::ProfileBuildMenu(); // developer only, after the patches (it leaves patched functions alone)
	}

	bool IsEnabled() { return PTBuildMenuSearchPrivate::GEnabled; }

	void OnBrowserClosing(UObject* Browser)
	{
		using namespace PTBuildMenuSearchPrivate;
		if (!GEnabled || !Browser || Browser != GBrowser.Get() || GTiles.Num() == 0) return;
		// the menu closes (and opens with an empty search): take the results out of the list while their Slate trees still
		// exist, so the opening does not build them again for a list nobody sees. Then let all kept tiles go: hundreds of
		// live tiles bound to the menu made every later opening slower. The next search builds its tiles again, a few per
		// frame, and keeps them only while the menu is open.
		const int32 Count = GInList.Num();
		const int32 Kept = GTiles.Num();
		EmptyList();
		ReleaseTiles(false, true); // destroyed a few per frame after the closing
		if (PTDev::IsDeveloper())
		{
			UE_LOG(LogPioneerToolkit, Display, TEXT("Developer: build menu closing, %d results taken out of the list, %d kept tiles released"), Count, Kept);
		}
	}

	void SetEnabled(bool bEnable)
	{
		if (!bEnable) PTBuildMenuSearchPrivate::ReleaseTiles(true); // the game fills the list with its own tiles again
		PTBuildMenuSearchPrivate::GEnabled = bEnable;
	}

	void OnWorldEnd()
	{
		// the kept tiles belong to this world's player: let them go before the world is cleaned up
		PTBuildMenuSearchPrivate::ReleaseTiles(false);
	}
}

void APTSubsystem::SetFastBuildMenuSearch(bool bEnable)
{
	if (Settings.bFastBuildMenuSearch == bEnable) return;
	Settings.bFastBuildMenuSearch = bEnable;
	Settings.Save();
	PTBuildMenuSearch::SetEnabled(bEnable);
}
