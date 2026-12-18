// Faster build menu opening (same settings switch as the faster search, on by default).
// Idea and inspiration: the Snappy Build Menu mod by slyfox (which steps of the menu can wait or be skipped).
// No code was copied; with Snappy installed, this stays off and Snappy does it.
//
// Every time the build menu opens, the game rebuilds it (measured with many building mods: about 60 ms of blueprint
// work in one frame). Three parts of that are work nobody sees:
//  - the subcategory list is set up twice in a row for the same category (SetupCategoryButtons already does it,
//    Construct calls SetupSubCategoryButtons again right after): the second one, in the same frame, is skipped,
//  - the hidden Blueprints tab builds its whole category list (BPW_BlueprintMenu "Generate Sub Catgeories") while
//    the Build tab is shown: it is built at the end of the frame if the Blueprints tab is shown then, else when
//    the Blueprints tab is shown,
//  - the hidden Customizer tab sets up its categories, settings and swatches (BPW_Customiser SetupCategories): the
//    same as the Blueprints tab, set up at the end of the frame if it is shown then, else when it is shown,
//  - search results left in the result list at closing are built again at the next opening (the search is empty
//    then): they are taken out of the list when the menu closes,
//  - the build gun's recipe list is fetched three times in a row (FGBuildGun::GetAvailableRecipes): within one
//    frame the first answer is reused,
//  - the controller grid navigation of the browser is set up once per subcategory (SetupGridNavigation, ~1.7 ms
//    each): only the last request of a frame is done, at the end of that frame.
// How: the blueprint functions get our C++ function as their native function (marked native, so blueprint calls
// reach it too); the original runs unless the step is skipped. GetAvailableRecipes is native already: ours reads its
// parameters like the generated code does. Every part checks names and parameters first and stays as in the game
// if something does not match. Client only, changes nothing in the world or the save.

#include "PTBuildMenuOpen.h"
#include "PTBuildMenuSearch.h"
#include "PTLog.h"
#include "Dev/PTDev.h"
#include "Blueprint/UserWidget.h"
#include "Components/PanelWidget.h"
#include "Containers/Ticker.h"
#include "Misc/CoreDelegates.h"
#include "Equipment/FGBuildGun.h"
#include "FGCustomizationRecipe.h"
#include "FGRecipe.h"
#include "UObject/Stack.h"
#include "UObject/UnrealType.h"

// named (not anonymous): the unity build merges the anonymous namespaces of several files
namespace PTBuildMenuOpenPrivate
{
	const TCHAR* BlueprintMenuPath = TEXT("/Game/FactoryGame/Interface/UI/InGame/BuildMenu/Blueprints/BPW_BlueprintMenu.BPW_BlueprintMenu_C");
	const TCHAR* CustomiserPath = TEXT("/Game/FactoryGame/Interface/UI/InGame/Customiser/BPW_Customiser.BPW_Customiser_C");
	const TCHAR* BrowserPath = TEXT("/Game/FactoryGame/Interface/UI/InGame/BuildMenu/Prototype/BPW_BuildMenu_Browser.BPW_BuildMenu_Browser_C");

	/** a wrapped blueprint function: Before false skips it (only functions without out parameters or return value) */
	struct FWrap
	{
		FNativeFuncPtr Orig = nullptr;
		TFunction<bool(UObject*, uint8*)> Before;
		TFunction<void(UObject*, uint8*)> After;
	};
	TMap<UFunction*, FWrap> GWraps;

	// --- Widget_BuildMenu ---
	UClass* GMenuClass = nullptr;
	FObjectPropertyBase* GSelectedCategoryProp = nullptr; // mSelectedBuildCategory
	FObjectPropertyBase* GBrowserProp = nullptr;          // mBrowser_Builder
	FByteProperty* GModeProp = nullptr;                   // mBuildMenuMode
	int64 GBlueprintMode = -1;
	// --- BPW_BuildMenu_Browser ---
	FObjectPropertyBase* GSubContainerProp = nullptr;     // mSubCategoriesContainer
	// --- BPW_BlueprintMenu ---
	UFunction* GGenerateFunc = nullptr;
	FObjectPropertyBase* GGenerateParm = nullptr;
	// --- FGBuildGun ---
	FNativeFuncPtr GOrigGetRecipes = nullptr;

	// state
	uint64 GLastSubSetupFrame = MAX_uint64;
	TWeakObjectPtr<UObject> GLastSubSetupMenu;
	TWeakObjectPtr<UObject> GLastSubSetupCategory;
	TWeakObjectPtr<UUserWidget> GPendingBlueprintMenu;
	TWeakObjectPtr<UObject> GPendingBlueprintCategory;
	FTSTicker::FDelegateHandle GPendingTicker;
	bool GRunningPending = false;
	TWeakObjectPtr<UObject> GRecipesGun;
	uint64 GRecipesFrame = MAX_uint64;
	TArray<TSubclassOf<UFGRecipe>> GRecipes;
	TArray<TSubclassOf<UFGCustomizationRecipe>> GCustomizationRecipes;
	// --- BPW_BuildMenu_Browser.SetupGridNavigation(bool, bool, UWidget*) ---
	UFunction* GGridFunc = nullptr;
	FBoolProperty* GGridParm1 = nullptr;
	FBoolProperty* GGridParm2 = nullptr;
	FObjectPropertyBase* GGridParm3 = nullptr;
	struct FGridRequest { bool b1 = false; bool b2 = false; TWeakObjectPtr<UObject> Ignore; };
	TMap<TWeakObjectPtr<UObject>, FGridRequest> GGridRequests;
	bool GGridRunning = false;
	int32 GGridSkipped = 0;
	// developer counters, logged once per opening
	int32 GSkippedSubSetups = 0;
	int32 GRecipeCacheHits = 0;

	bool Enabled() { return PTBuildMenuSearch::IsEnabled(); }

	void Thunk_Wrap(UObject* Context, FFrame& Stack, RESULT_DECL)
	{
		UFunction* Func = Stack.CurrentNativeFunction;
		FWrap* Wrap = Func ? GWraps.Find(Func) : nullptr;
		if (!Wrap) return; // cannot happen: only wrapped functions point here
		if (Stack.Node == Func && Stack.Code == Func->Script.GetData())
		{
			// its own frame (ProcessEvent): parameters in Locals
			if (Wrap->Before && !Wrap->Before(Context, Stack.Locals)) return;
			Wrap->Orig(Context, Stack, RESULT_PARAM);
			if (Wrap->After) Wrap->After(Context, Stack.Locals);
			return;
		}
		// called from blueprint code: the parameters are the next expressions in the caller's script
		uint8* Parms = (uint8*)FMemory::Malloc(FMath::Max<int32>(Func->ParmsSize, 1), Func->GetMinAlignment());
		FMemory::Memzero(Parms, FMath::Max<int32>(Func->ParmsSize, 1));
		for (TFieldIterator<FProperty> It(Func); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
		{
			It->InitializeValue_InContainer(Parms);
			Stack.Step(Stack.Object, It->ContainerPtrToValuePtr<uint8>(Parms));
		}
		P_FINISH;
		Context->ProcessEvent(Func, Parms); // comes back here with its own frame
		for (TFieldIterator<FProperty> It(Func); It && It->HasAnyPropertyFlags(CPF_Parm); ++It) It->DestroyValue_InContainer(Parms);
		FMemory::Free(Parms);
	}

	/** wraps a blueprint function with exactly Parms in-parameters (no out, no return); false if not as expected */
	bool Wrap(UClass* Class, const TCHAR* Name, int32 Parms, TFunction<bool(UObject*, uint8*)> Before, TFunction<void(UObject*, uint8*)> After)
	{
		UFunction* Func = Class ? Class->FindFunctionByName(FName(Name), EIncludeSuperFlag::ExcludeSuper) : nullptr;
		if (!Func || Func->HasAnyFunctionFlags(FUNC_Native | FUNC_Delegate) || !Func->GetNativeFunc() || Func->Script.Num() == 0) return false;
		int32 Count = 0;
		for (TFieldIterator<FProperty> It(Func); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
		{
			if (It->HasAnyPropertyFlags(CPF_OutParm | CPF_ReferenceParm | CPF_ReturnParm)) return false;
			++Count;
		}
		if (Count != Parms) return false;
		FWrap& W = GWraps.Add(Func);
		W.Orig = Func->GetNativeFunc();
		W.Before = MoveTemp(Before);
		W.After = MoveTemp(After);
		Func->SetNativeFunc(&Thunk_Wrap);
		Func->FunctionFlags |= FUNC_Native;
		return true;
	}

	// ---- the subcategory list set up twice ----

	UPanelWidget* SubContainer(UObject* Menu)
	{
		UObject* Browser = GBrowserProp->GetObjectPropertyValue_InContainer(Menu);
		return Browser ? Cast<UPanelWidget>(GSubContainerProp->GetObjectPropertyValue_InContainer(Browser)) : nullptr;
	}

	bool BeforeSubSetup(UObject* Menu, uint8*)
	{
		UObject* Category = GSelectedCategoryProp->GetObjectPropertyValue_InContainer(Menu);
		if (Enabled() && GLastSubSetupFrame == GFrameCounter && GLastSubSetupMenu.Get() == Menu && GLastSubSetupCategory.Get() == Category)
		{
			const UPanelWidget* Container = SubContainer(Menu);
			if (Container && Container->GetChildrenCount() > 0)
			{
				++GSkippedSubSetups;
				return false; // the same list again in the same frame
			}
		}
		return true;
	}

	void AfterSubSetup(UObject* Menu, uint8*)
	{
		GLastSubSetupFrame = GFrameCounter;
		GLastSubSetupMenu = Menu;
		GLastSubSetupCategory = GSelectedCategoryProp->GetObjectPropertyValue_InContainer(Menu);
	}

	// ---- the hidden Blueprints tab ----

	UUserWidget* OwningMenu(UObject* Widget)
	{
		UUserWidget* Menu = Widget ? Widget->GetTypedOuter<UUserWidget>() : nullptr;
		return (Menu && Menu->IsA(GMenuClass)) ? Menu : nullptr;
	}

	bool IsCustomiserTabShown(const UUserWidget* Menu);

	bool IsBlueprintTabShown(const UUserWidget* Menu)
	{
		return Menu && GModeProp->GetPropertyValue_InContainer(Menu) == GBlueprintMode;
	}

	void RunPendingBlueprintTab()
	{
		UUserWidget* BlueprintMenu = GPendingBlueprintMenu.Get();
		UObject* Category = GPendingBlueprintCategory.Get();
		GPendingBlueprintMenu.Reset();
		GPendingBlueprintCategory.Reset();
		if (!BlueprintMenu || !GGenerateFunc) return;
		uint8* Parms = (uint8*)FMemory::Malloc(FMath::Max<int32>(GGenerateFunc->ParmsSize, 1), GGenerateFunc->GetMinAlignment());
		FMemory::Memzero(Parms, FMath::Max<int32>(GGenerateFunc->ParmsSize, 1));
		GGenerateParm->SetObjectPropertyValue_InContainer(Parms, Category);
		{
			TGuardValue<bool> Guard(GRunningPending, true);
			BlueprintMenu->ProcessEvent(GGenerateFunc, Parms);
		}
		FMemory::Free(Parms);
		if (PTDev::IsDeveloper()) UE_LOG(LogPioneerToolkit, Display, TEXT("Developer: build menu Blueprints tab built now that it is shown"));
	}

	/** while a Blueprints tab waits: build it as soon as it is shown (however the game switches to it) */
	bool TickPending(float)
	{
		UUserWidget* BlueprintMenu = GPendingBlueprintMenu.Get();
		if (!BlueprintMenu || !Enabled())
		{
			if (BlueprintMenu) RunPendingBlueprintTab(); // switched off meanwhile: as in the game
			GPendingTicker.Reset();
			return false;
		}
		if (IsBlueprintTabShown(OwningMenu(BlueprintMenu)))
		{
			RunPendingBlueprintTab();
			GPendingTicker.Reset();
			return false;
		}
		return true;
	}

	bool BeforeGenerate(UObject* BlueprintMenu, uint8* Locals)
	{
		if (GRunningPending || !Enabled() || !OwningMenu(BlueprintMenu)) return true;
		// built at the end of the frame if the Blueprints tab is shown then, else when its tab is shown
		// (at the opening the menu's tab is not set yet: the last one would be taken)
		GPendingBlueprintMenu = Cast<UUserWidget>(BlueprintMenu);
		GPendingBlueprintCategory = GGenerateParm->GetObjectPropertyValue_InContainer(Locals);
		if (!GPendingTicker.IsValid()) GPendingTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&TickPending));
		return false;
	}

	void EndFramePending()
	{
		UUserWidget* BlueprintMenu = GPendingBlueprintMenu.Get();
		if (BlueprintMenu && IsBlueprintTabShown(OwningMenu(BlueprintMenu))) RunPendingBlueprintTab();
	}

	void RunPendingCustomiser();
	UUserWidget* PendingCustomiser();

	void AfterModeChange(UObject* Menu, uint8*)
	{
		UUserWidget* BlueprintMenu = GPendingBlueprintMenu.Get();
		if (BlueprintMenu && OwningMenu(BlueprintMenu) == Menu && IsBlueprintTabShown(Cast<UUserWidget>(Menu))) RunPendingBlueprintTab();
		UUserWidget* Customiser = PendingCustomiser();
		if (Customiser && OwningMenu(Customiser) == Menu && IsCustomiserTabShown(Cast<UUserWidget>(Menu))) RunPendingCustomiser();
	}

	// ---- the hidden Customizer tab ----

	int64 GCustomiserMode = -1;
	UFunction* GCustomiserFunc = nullptr;        // BPW_Customiser.SetupCategories
	TWeakObjectPtr<UUserWidget> GPendingCustomiser;
	uint8* GPendingCustomiserParms = nullptr;    // a copy of its parameters
	FTSTicker::FDelegateHandle GCustomiserTicker;
	bool GRunningCustomiser = false;

	UUserWidget* PendingCustomiser() { return GPendingCustomiser.Get(); }

	bool IsCustomiserTabShown(const UUserWidget* Menu)
	{
		return Menu && GCustomiserMode >= 0 && GModeProp->GetPropertyValue_InContainer(Menu) == GCustomiserMode;
	}

	void FreeCustomiserParms()
	{
		if (!GPendingCustomiserParms) return;
		for (TFieldIterator<FProperty> It(GCustomiserFunc); It && It->HasAnyPropertyFlags(CPF_Parm); ++It) It->DestroyValue_InContainer(GPendingCustomiserParms);
		FMemory::Free(GPendingCustomiserParms);
		GPendingCustomiserParms = nullptr;
	}

	void RunPendingCustomiser()
	{
		UUserWidget* Customiser = GPendingCustomiser.Get();
		GPendingCustomiser.Reset();
		uint8* Parms = GPendingCustomiserParms;
		if (Customiser && Parms)
		{
			TGuardValue<bool> Guard(GRunningCustomiser, true);
			Customiser->ProcessEvent(GCustomiserFunc, Parms);
			if (PTDev::IsDeveloper()) UE_LOG(LogPioneerToolkit, Display, TEXT("Developer: build menu Customizer tab set up now that it is shown"));
		}
		FreeCustomiserParms();
	}

	bool TickPendingCustomiser(float)
	{
		UUserWidget* Customiser = GPendingCustomiser.Get();
		if (!Customiser || !Enabled() || IsCustomiserTabShown(OwningMenu(Customiser)))
		{
			RunPendingCustomiser(); // shown, or switched off meanwhile: as in the game (nothing if it is gone)
			GCustomiserTicker.Reset();
			return false;
		}
		return true;
	}

	bool BeforeCustomiserSetup(UObject* Customiser, uint8* Locals)
	{
		if (GRunningCustomiser || !Enabled() || !OwningMenu(Customiser)) return true;
		// set up at the end of the frame if the Customizer tab is shown then, else when its tab is shown
		FreeCustomiserParms();
		GPendingCustomiser = Cast<UUserWidget>(Customiser);
		GPendingCustomiserParms = (uint8*)FMemory::Malloc(FMath::Max<int32>(GCustomiserFunc->ParmsSize, 1), GCustomiserFunc->GetMinAlignment());
		FMemory::Memzero(GPendingCustomiserParms, FMath::Max<int32>(GCustomiserFunc->ParmsSize, 1));
		for (TFieldIterator<FProperty> It(GCustomiserFunc); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
		{
			It->InitializeValue_InContainer(GPendingCustomiserParms);
			It->CopyCompleteValue_InContainer(GPendingCustomiserParms, Locals);
		}
		if (!GCustomiserTicker.IsValid()) GCustomiserTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&TickPendingCustomiser));
		return false;
	}

	void EndFramePendingCustomiser()
	{
		UUserWidget* Customiser = GPendingCustomiser.Get();
		if (Customiser && IsCustomiserTabShown(OwningMenu(Customiser))) RunPendingCustomiser();
	}

	// ---- the recipe list fetched three times ----

	/** FGBuildGun::GetAvailableRecipes(out recipes, out customization recipes) const */
	void Thunk_GetAvailableRecipes(UObject* Context, FFrame& Stack, RESULT_DECL)
	{
		P_GET_TARRAY_REF(TSubclassOf<UFGRecipe>, Z_Param_Out_out_recipes);
		P_GET_TARRAY_REF(TSubclassOf<UFGCustomizationRecipe>, Z_Param_Out_out_customizationRecipes);
		P_FINISH;
		AFGBuildGun* Gun = static_cast<AFGBuildGun*>(Context);
		if (Enabled() && GRecipesFrame == GFrameCounter && GRecipesGun.Get() == Gun)
		{
			Z_Param_Out_out_recipes = GRecipes;
			Z_Param_Out_out_customizationRecipes = GCustomizationRecipes;
			++GRecipeCacheHits;
			return;
		}
		Gun->GetAvailableRecipes(Z_Param_Out_out_recipes, Z_Param_Out_out_customizationRecipes);
		GRecipes = Z_Param_Out_out_recipes;
		GCustomizationRecipes = Z_Param_Out_out_customizationRecipes;
		GRecipesFrame = GFrameCounter;
		GRecipesGun = Gun;
	}

	// ---- the grid navigation set up once per subcategory ----

	void RunGridRequests()
	{
		if (GGridRequests.Num() == 0) return;
		TMap<TWeakObjectPtr<UObject>, FGridRequest> Requests = MoveTemp(GGridRequests);
		GGridRequests.Reset();
		TGuardValue<bool> Guard(GGridRunning, true);
		for (TPair<TWeakObjectPtr<UObject>, FGridRequest>& Pair : Requests)
		{
			UObject* Browser = Pair.Key.Get();
			if (!Browser) continue;
			uint8* Parms = (uint8*)FMemory::Malloc(FMath::Max<int32>(GGridFunc->ParmsSize, 1), GGridFunc->GetMinAlignment());
			FMemory::Memzero(Parms, FMath::Max<int32>(GGridFunc->ParmsSize, 1));
			GGridParm1->SetPropertyValue_InContainer(Parms, Pair.Value.b1);
			GGridParm2->SetPropertyValue_InContainer(Parms, Pair.Value.b2);
			GGridParm3->SetObjectPropertyValue_InContainer(Parms, Pair.Value.Ignore.Get());
			Browser->ProcessEvent(GGridFunc, Parms);
			FMemory::Free(Parms);
		}
	}

	bool BeforeGrid(UObject* Browser, uint8* Locals)
	{
		if (GGridRunning || !Enabled()) return true;
		// only the last request of this frame counts: it is done at the end of the frame
		FGridRequest& Request = GGridRequests.FindOrAdd(Browser);
		Request.b1 = GGridParm1->GetPropertyValue_InContainer(Locals);
		Request.b2 = GGridParm2->GetPropertyValue_InContainer(Locals);
		Request.Ignore = GGridParm3->GetObjectPropertyValue_InContainer(Locals);
		++GGridSkipped;
		return false;
	}
}

namespace PTBuildMenuOpen
{
	void Install(UClass* MenuClass)
	{
		using namespace PTBuildMenuOpenPrivate;
		static bool bDone = false;
		if (bDone || !MenuClass) return;
		bDone = true;
		GMenuClass = MenuClass;
		UClass* BrowserClass = StaticLoadClass(UUserWidget::StaticClass(), nullptr, BrowserPath);
		UClass* BlueprintMenuClass = StaticLoadClass(UUserWidget::StaticClass(), nullptr, BlueprintMenuPath);
		if (BrowserClass) BrowserClass->AddToRoot();
		if (BlueprintMenuClass) BlueprintMenuClass->AddToRoot();
		GSelectedCategoryProp = FindFProperty<FObjectPropertyBase>(MenuClass, TEXT("mSelectedBuildCategory"));
		GBrowserProp = FindFProperty<FObjectPropertyBase>(MenuClass, TEXT("mBrowser_Builder"));
		GSubContainerProp = BrowserClass ? FindFProperty<FObjectPropertyBase>(BrowserClass, TEXT("mSubCategoriesContainer")) : nullptr;

		// 1. the subcategory list set up twice
		const bool bSub = GSelectedCategoryProp && GBrowserProp && GSubContainerProp
			&& Wrap(MenuClass, TEXT("SetupSubCategoryButtons"), 0, &BeforeSubSetup, &AfterSubSetup);

		// 2. the hidden Blueprints tab
		bool bBlueprints = false;
		GModeProp = FindFProperty<FByteProperty>(MenuClass, TEXT("mBuildMenuMode"));
		if (GModeProp && GModeProp->Enum)
		{
			for (int32 i = 0; i < GModeProp->Enum->NumEnums() - 1; ++i)
			{
				if (GModeProp->Enum->GetDisplayNameTextByIndex(i).ToString().Contains(TEXT("Blueprint")) || GModeProp->Enum->GetNameStringByIndex(i).Contains(TEXT("Blueprint"))) { GBlueprintMode = GModeProp->Enum->GetValueByIndex(i); break; }
			}
		}
		UFunction* Generate = BlueprintMenuClass ? BlueprintMenuClass->FindFunctionByName(FName(TEXT("Generate Sub Catgeories")), EIncludeSuperFlag::ExcludeSuper) : nullptr;
		GGenerateParm = Generate ? CastField<FObjectPropertyBase>(Generate->PropertyLink) : nullptr;
		if (GBlueprintMode >= 0 && GGenerateParm && Wrap(MenuClass, TEXT("UpdateBuildMenuMode"), 4, nullptr, &AfterModeChange))
		{
			bBlueprints = Wrap(BlueprintMenuClass, TEXT("Generate Sub Catgeories"), 1, &BeforeGenerate, nullptr);
			if (bBlueprints)
			{
				GGenerateFunc = Generate;
				FCoreDelegates::OnEndFrame.AddStatic(&EndFramePending);
			}
		}

		// 6. the hidden Customizer tab (its categories, settings and swatches)
		bool bCustomiser = false;
		if (GModeProp && GModeProp->Enum)
		{
			for (int32 i = 0; i < GModeProp->Enum->NumEnums() - 1; ++i)
			{
				if (GModeProp->Enum->GetDisplayNameTextByIndex(i).ToString().Contains(TEXT("Custom")) || GModeProp->Enum->GetNameStringByIndex(i).Contains(TEXT("Custom"))) { GCustomiserMode = GModeProp->Enum->GetValueByIndex(i); break; }
			}
		}
		UClass* CustomiserClass = StaticLoadClass(UUserWidget::StaticClass(), nullptr, CustomiserPath);
		if (CustomiserClass) CustomiserClass->AddToRoot();
		UFunction* CustomiserSetup = CustomiserClass ? CustomiserClass->FindFunctionByName(TEXT("SetupCategories"), EIncludeSuperFlag::ExcludeSuper) : nullptr;
		if (GCustomiserMode >= 0 && CustomiserSetup && GWraps.Contains(MenuClass->FindFunctionByName(TEXT("UpdateBuildMenuMode"), EIncludeSuperFlag::ExcludeSuper)))
		{
			int32 Count = 0;
			for (TFieldIterator<FProperty> It(CustomiserSetup); It && It->HasAnyPropertyFlags(CPF_Parm); ++It) ++Count;
			GCustomiserFunc = CustomiserSetup;
			bCustomiser = Wrap(CustomiserClass, TEXT("SetupCategories"), Count, &BeforeCustomiserSetup, nullptr);
			if (bCustomiser) FCoreDelegates::OnEndFrame.AddStatic(&EndFramePendingCustomiser);
			else GCustomiserFunc = nullptr;
		}
		if (PTDev::IsDeveloper())
		{
			UE_LOG(LogPioneerToolkit, Display, TEXT("Developer: build menu Customizer: class %d, mode %lld, SetupCategories %d"), CustomiserClass ? 1 : 0, GCustomiserMode, CustomiserSetup ? 1 : 0);
		}

		// 4. the grid navigation set up once per subcategory
		bool bGrid = false;
		UFunction* Grid = BrowserClass ? BrowserClass->FindFunctionByName(TEXT("SetupGridNavigation"), EIncludeSuperFlag::ExcludeSuper) : nullptr;
		if (Grid)
		{
			TArray<FProperty*> P;
			for (TFieldIterator<FProperty> It(Grid); It && It->HasAnyPropertyFlags(CPF_Parm); ++It) P.Add(*It);
			GGridParm1 = P.Num() == 3 ? CastField<FBoolProperty>(P[0]) : nullptr;
			GGridParm2 = P.Num() == 3 ? CastField<FBoolProperty>(P[1]) : nullptr;
			GGridParm3 = P.Num() == 3 ? CastField<FObjectPropertyBase>(P[2]) : nullptr;
			if (GGridParm1 && GGridParm2 && GGridParm3 && Wrap(BrowserClass, TEXT("SetupGridNavigation"), 3, &BeforeGrid, nullptr))
			{
				GGridFunc = Grid;
				FCoreDelegates::OnEndFrame.AddStatic(&RunGridRequests);
				bGrid = true;
			}
		}

		// 5. search results left in the list when the menu closes (the search is empty at the next opening)
		const bool bClose = Wrap(BrowserClass, TEXT("Remove and Release All Childs from Category Container"), 0,
			[](UObject* Browser, uint8*) { PTBuildMenuSearch::OnBrowserClosing(Browser); return true; }, nullptr);

		// 3. the recipe list fetched three times
		bool bRecipes = false;
		UFunction* GetRecipes = AFGBuildGun::StaticClass()->FindFunctionByName(TEXT("GetAvailableRecipes"), EIncludeSuperFlag::ExcludeSuper);
		if (GetRecipes && GetRecipes->HasAnyFunctionFlags(FUNC_Native) && GetRecipes->GetNativeFunc())
		{
			int32 Arrays = 0, Parms = 0;
			for (TFieldIterator<FProperty> It(GetRecipes); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
			{
				++Parms;
				if (CastField<FArrayProperty>(*It) && It->HasAnyPropertyFlags(CPF_OutParm)) ++Arrays;
			}
			if (Parms == 2 && Arrays == 2)
			{
				GOrigGetRecipes = GetRecipes->GetNativeFunc();
				GetRecipes->SetNativeFunc(&Thunk_GetAvailableRecipes);
				bRecipes = true;
			}
		}

		UE_LOG(LogPioneerToolkit, Display, TEXT("Build menu opening: double subcategory setup skipped %d, Blueprints tab built when shown %d, recipe list reused %d, grid navigation once per frame %d, results emptied at closing %d, Customizer tab set up when shown %d"),
			bSub ? 1 : 0, bBlueprints ? 1 : 0, bRecipes ? 1 : 0, bGrid ? 1 : 0, bClose ? 1 : 0, bCustomiser ? 1 : 0);
	}

	FString TakeDevCounters()
	{
		using namespace PTBuildMenuOpenPrivate;
		const FString Out = FString::Printf(TEXT("double subcategory setups skipped %d, recipe list reused %d, grid setups merged %d, Blueprints tab waiting %d, Customizer tab waiting %d"),
			GSkippedSubSetups, GRecipeCacheHits, GGridSkipped, GPendingBlueprintMenu.IsValid() ? 1 : 0, GPendingCustomiser.IsValid() ? 1 : 0);
		GSkippedSubSetups = 0;
		GGridSkipped = 0;
		GRecipeCacheHits = 0;
		return Out;
	}
}
