// Developer tool (PTDev::IsDeveloper only): writes what the game's build menu blueprints contain to
// Saved/Logs/PioneerToolkit_BuildMenuDump.txt, once per game session: variables, functions with their parameters
// and, per function, the functions it calls and the variables it touches, in order. Used to build the faster
// build menu search (PTBuildMenuSearch.cpp) on the right blueprint names. Reads only, changes nothing.
//
// The blueprint script of a function is a byte stream. This does not decode it fully: it looks for the call and
// variable instructions and checks the pointer or name behind them against the functions and variables that exist,
// so a hit is always a real function or variable (in rare cases one that is not really called there).

#include "Dev/PTDev.h"
#include "PTLog.h"
#include "PTBuildMenuOpen.h"
#include "Blueprint/UserWidget.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/Script.h"
#include "UObject/Stack.h"
#include "UObject/UObjectIterator.h"
#include "UObject/UnrealType.h"
#include "Containers/Ticker.h"
#include "Framework/Application/SlateApplication.h"

namespace PTBuildMenuDumpPrivate
{
	struct FKnown
	{
		TSet<const UFunction*> Functions;
		TSet<const FProperty*> Properties;
		/** name entry id -> name, for calls by name (virtual calls, delegates) */
		TMap<uint32, FName> FunctionNames;
	};

	void CollectKnown(FKnown& Known)
	{
		for (TObjectIterator<UStruct> It; It; ++It)
		{
			UStruct* Struct = *It;
			if (UFunction* Func = Cast<UFunction>(Struct))
			{
				Known.Functions.Add(Func);
				uint32 Raw[3];
				const FScriptName ScriptName = NameToScriptName(Func->GetFName());
				FMemory::Memcpy(Raw, &ScriptName, sizeof(Raw));
				Known.FunctionNames.Add(Raw[0], Func->GetFName());
			}
			for (TFieldIterator<FProperty> PropIt(Struct, EFieldIteratorFlags::ExcludeSuper); PropIt; ++PropIt) Known.Properties.Add(*PropIt);
		}
	}

	FString Describe(const FProperty* Prop)
	{
		FString Text = Prop->GetCPPType();
		if (const FObjectPropertyBase* ObjProp = CastField<FObjectPropertyBase>(Prop))
		{
			if (ObjProp->PropertyClass) Text += TEXT(" (") + ObjProp->PropertyClass->GetPathName() + TEXT(")");
		}
		else if (const FArrayProperty* ArrayProp = CastField<FArrayProperty>(Prop))
		{
			if (const FObjectPropertyBase* Inner = CastField<FObjectPropertyBase>(ArrayProp->Inner); Inner && Inner->PropertyClass)
			{
				Text += TEXT(" of ") + Inner->PropertyClass->GetPathName();
			}
		}
		return Text;
	}

	FString OwnerName(const FProperty* Prop)
	{
		if (const UStruct* Owner = Prop->GetOwnerStruct()) return Owner->GetName();
		return TEXT("?");
	}

	void TraceScript(const UFunction* Func, const FKnown& Known, FString& Out)
	{
		const TArray<uint8>& Script = Func->Script;
		const int32 Num = Script.Num();
		FString Last;
		auto Emit = [&Out, &Last](int32 Offset, const FString& Line)
		{
			if (Line == Last) return; // the same variable read several times in a row
			Last = Line;
			Out += FString::Printf(TEXT("        %5d  %s\n"), Offset, *Line);
		};
		for (int32 i = 0; i < Num; ++i)
		{
			const uint8 Op = Script[i];
			if (Op == EX_FinalFunction || Op == EX_LocalFinalFunction || Op == EX_CallMath)
			{
				if (i + 1 + (int32)sizeof(void*) > Num) continue;
				const UFunction* Target = nullptr;
				FMemory::Memcpy(&Target, &Script[i + 1], sizeof(void*));
				if (Known.Functions.Contains(Target))
				{
					const UObject* Outer = Target->GetOuter();
					Emit(i, FString::Printf(TEXT("call %s.%s"), Outer ? *Outer->GetName() : TEXT("?"), *Target->GetName()));
					i += sizeof(void*);
				}
			}
			else if (Op == EX_VirtualFunction || Op == EX_LocalVirtualFunction || Op == EX_InstanceDelegate || Op == EX_BindDelegate)
			{
				if (i + 13 > Num) continue;
				uint32 Raw[3];
				FMemory::Memcpy(Raw, &Script[i + 1], sizeof(Raw));
				if (Raw[2] != 0) continue; // names of functions have no number
				if (const FName* Name = Known.FunctionNames.Find(Raw[0]))
				{
					const TCHAR* Kind = (Op == EX_InstanceDelegate || Op == EX_BindDelegate) ? TEXT("delegate") : TEXT("vcall");
					Emit(i, FString::Printf(TEXT("%s %s"), Kind, *Name->ToString()));
					i += 12;
				}
			}
			else if (Op == EX_LocalVariable || Op == EX_InstanceVariable || Op == EX_DefaultVariable || Op == EX_LocalOutVariable || Op == EX_StructMemberContext)
			{
				if (i + 1 + (int32)sizeof(void*) > Num) continue;
				const FProperty* Prop = nullptr;
				FMemory::Memcpy(&Prop, &Script[i + 1], sizeof(void*));
				if (Known.Properties.Contains(Prop))
				{
					Emit(i, FString::Printf(TEXT("var %s.%s"), *OwnerName(Prop), *Prop->GetName()));
					i += sizeof(void*);
				}
			}
		}
	}

	void DumpClass(const UClass* Class, const FKnown& Known, FString& Out)
	{
		Out += TEXT("==================================================================\n");
		Out += Class->GetPathName() + TEXT("\n  parents:");
		for (const UClass* Super = Class->GetSuperClass(); Super; Super = Super->GetSuperClass()) Out += TEXT(" ") + Super->GetName();
		Out += TEXT("\n\n  VARIABLES\n");
		for (TFieldIterator<FProperty> It(Class, EFieldIteratorFlags::ExcludeSuper); It; ++It)
		{
			Out += FString::Printf(TEXT("    %s : %s\n"), *It->GetName(), *Describe(*It));
		}
		Out += TEXT("\n  FUNCTIONS\n");
		for (TFieldIterator<UFunction> It(Class, EFieldIteratorFlags::ExcludeSuper); It; ++It)
		{
			const UFunction* Func = *It;
			FString Params;
			for (TFieldIterator<FProperty> P(Func); P && P->HasAnyPropertyFlags(CPF_Parm); ++P)
			{
				if (!Params.IsEmpty()) Params += TEXT(", ");
				Params += (P->HasAnyPropertyFlags(CPF_ReturnParm) ? TEXT("return ") : P->HasAnyPropertyFlags(CPF_OutParm) ? TEXT("out ") : TEXT(""))
					+ Describe(*P) + TEXT(" ") + P->GetName();
			}
			Out += FString::Printf(TEXT("    %s(%s)  flags 0x%08x, script %d bytes\n"), *Func->GetName(), *Params, (uint32)Func->FunctionFlags, Func->Script.Num());
			TraceScript(Func, Known, Out);
		}
		Out += TEXT("\n");
	}

	bool IsInteresting(const UClass* Class)
	{
		if (!Class || !Cast<UBlueprintGeneratedClass>(Class)) return false;
		const FString Path = Class->GetPathName();
		return Path.Contains(TEXT("/BuildMenu/")) || Path.Contains(TEXT("Search")) || Path.Contains(TEXT("/Equipment/BuildGun/"));
	}
}

// developer only: times of the build menu's blueprint functions (to find what opening the menu costs)
namespace PTBuildMenuProfilePrivate
{
	struct FStat { double Ms = 0.0; int32 Calls = 0; };
	TMap<FString, FStat> GStats;
	TMap<UFunction*, FString> GKeys;
	FNativeFuncPtr GProcessInternal = nullptr;

	void Record(UFunction* Func, const void* Locals, double Ms)
	{
		FString Key = GKeys.FindRef(Func);
		if (Func->HasAnyFunctionFlags(FUNC_UbergraphFunction) && Locals)
		{
			if (const FIntProperty* Entry = CastField<FIntProperty>(Func->PropertyLink))
			{
				Key += FString::Printf(TEXT(" @%d"), *Entry->ContainerPtrToValuePtr<int32>(Locals));
			}
		}
		FStat& Stat = GStats.FindOrAdd(Key);
		Stat.Ms += Ms;
		++Stat.Calls;
	}

	/** a wrapped blueprint function: with its own frame (ProcessEvent) it runs its script timed; from blueprint code
	 *  (parameters in the caller's script) the parameters are read and it goes through ProcessEvent */
	void Thunk_Profile(UObject* Context, FFrame& Stack, RESULT_DECL)
	{
		UFunction* Func = Stack.CurrentNativeFunction;
		if (!Func || !GKeys.Contains(Func)) return; // cannot happen: only wrapped functions point here
		if (Stack.Node == Func && Stack.Code == Func->Script.GetData())
		{
			const double Start = FPlatformTime::Seconds();
			GProcessInternal(Context, Stack, RESULT_PARAM);
			Record(Func, Stack.Locals, (FPlatformTime::Seconds() - Start) * 1000.0);
			return;
		}
		uint8* Parms = (uint8*)FMemory::Malloc(FMath::Max<int32>(Func->ParmsSize, 1), Func->GetMinAlignment());
		FMemory::Memzero(Parms, FMath::Max<int32>(Func->ParmsSize, 1));
		FProperty* ReturnProp = nullptr;
		for (TFieldIterator<FProperty> It(Func); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
		{
			It->InitializeValue_InContainer(Parms);
			if (It->HasAnyPropertyFlags(CPF_ReturnParm)) { ReturnProp = *It; continue; }
			Stack.Step(Stack.Object, It->ContainerPtrToValuePtr<uint8>(Parms));
		}
		P_FINISH;
		Context->ProcessEvent(Func, Parms);
		if (ReturnProp && RESULT_PARAM) ReturnProp->CopyCompleteValue(RESULT_PARAM, ReturnProp->ContainerPtrToValuePtr<uint8>(Parms));
		for (TFieldIterator<FProperty> It(Func); It && It->HasAnyPropertyFlags(CPF_Parm); ++It) It->DestroyValue_InContainer(Parms);
		FMemory::Free(Parms);
	}

	/** wraps the plain blueprint functions of a class (no out parameters, not already changed by someone) */
	int32 WrapClass(UClass* Class)
	{
		int32 Count = 0;
		if (!Class) return 0;
		for (TFieldIterator<UFunction> It(Class, EFieldIteratorFlags::ExcludeSuper); It; ++It)
		{
			UFunction* Func = *It;
			if (Func->HasAnyFunctionFlags(FUNC_Native | FUNC_Delegate | FUNC_MulticastDelegate) || Func->GetNativeFunc() != GProcessInternal || Func->Script.Num() == 0) continue;
			bool bOutParm = false;
			for (TFieldIterator<FProperty> P(Func); P && P->HasAnyPropertyFlags(CPF_Parm); ++P)
			{
				if (P->HasAnyPropertyFlags(CPF_OutParm | CPF_ReferenceParm) && !P->HasAnyPropertyFlags(CPF_ReturnParm)) bOutParm = true;
			}
			if (bOutParm) continue;
			GKeys.Add(Func, Class->GetName().LeftChop(2) + TEXT(".") + Func->GetName());
			Func->SetNativeFunc(&Thunk_Profile);
			Func->FunctionFlags |= FUNC_Native;
			++Count;
		}
		Class->AddToRoot();
		return Count;
	}

	FString TakeReport()
	{
		GStats.ValueSort([](const FStat& A, const FStat& B) { return A.Ms > B.Ms; });
		FString Out;
		int32 Shown = 0;
		for (const TPair<FString, FStat>& Pair : GStats)
		{
			if (Shown++ >= 15 || Pair.Value.Ms < 0.5) break;
			Out += FString::Printf(TEXT("\n    %7.1f ms %4dx  %s"), Pair.Value.Ms, Pair.Value.Calls, *Pair.Key);
		}
		GStats.Reset();
		return Out;
	}
}

namespace PTDev
{
	void DumpBuildMenu(UClass* BuildMenuClass)
	{
		using namespace PTBuildMenuDumpPrivate;
		static bool bDone = false;
		if (bDone || !BuildMenuClass || !IsDeveloper()) return;
		bDone = true;
		const double Start = FPlatformTime::Seconds();

		// the build menu, the blueprint classes it holds (tiles, browser, search bar, ...) and the recipe tile
		TArray<UClass*> Classes = { BuildMenuClass };
		for (const TCHAR* Path : {
			TEXT("/Game/FactoryGame/Interface/UI/InGame/BuildMenu/Prototype/Widget_BuildMenuRecipeButton.Widget_BuildMenuRecipeButton_C"),
			TEXT("/Game/FactoryGame/Interface/UI/InGame/BuildMenu/Prototype/Widget_BuildMenu_SubCategoryButton.Widget_BuildMenu_SubCategoryButton_C"),
			TEXT("/Game/FactoryGame/Equipment/BuildGun/BP_BuildGunStateMenu.BP_BuildGunStateMenu_C") })
		{
			if (UClass* Class = StaticLoadClass(UObject::StaticClass(), nullptr, Path)) Classes.AddUnique(Class);
		}
		for (int32 i = 0; i < Classes.Num() && Classes.Num() < 16; ++i)
		{
			for (TFieldIterator<FObjectPropertyBase> It(Classes[i], EFieldIteratorFlags::ExcludeSuper); It; ++It)
			{
				if (IsInteresting(It->PropertyClass)) Classes.AddUnique(It->PropertyClass);
			}
		}

		FKnown Known;
		CollectKnown(Known);
		FString Out = FString::Printf(TEXT("Pioneer Toolkit: build menu blueprints (%d classes, %d functions known)\n\n"), Classes.Num(), Known.Functions.Num());
		for (const UClass* Class : Classes) DumpClass(Class, Known, Out);

		const FString File = FPaths::Combine(FPaths::ProjectLogDir(), TEXT("PioneerToolkit_BuildMenuDump.txt"));
		FFileHelper::SaveStringToFile(Out, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		UE_LOG(LogPioneerToolkit, Display, TEXT("Developer: build menu blueprints written to %s (%.0f ms)"), *File, (FPlatformTime::Seconds() - Start) * 1000.0);
	}
	/** developer only: logs when the build menu opens/closes and how long the following frames took */
	void WatchBuildMenu(UClass* BuildMenuClass)
	{
		static bool bStarted = false;
		if (bStarted || !BuildMenuClass || !IsDeveloper()) return;
		bStarted = true;
		struct FState
		{
			TWeakObjectPtr<UUserWidget> Menu;
			int32 Calls = 0;
			int32 LastSignals = -1;
			FString Pending;     // transition waiting for its frame times
			TArray<float> Frames;
		};
		TSharedRef<FState> State = MakeShared<FState>();
		TWeakObjectPtr<UClass> WeakClass = BuildMenuClass;
		FTSTicker::GetCoreTicker().AddTicker(TEXT("PioneerToolkitDevBuildMenuWatch"), 0.0f, [State, WeakClass](float DeltaTime)
		{
			UClass* MenuClass = WeakClass.Get();
			if (!MenuClass) return false;
			if (!State->Menu.IsValid() && (State->Calls++ % 60) == 0)
			{
				for (TObjectIterator<UUserWidget> It; It; ++It)
				{
					if (It->IsA(MenuClass) && !It->HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject) && It->GetWorld()) { State->Menu = *It; break; }
				}
			}
			if (State->Pending.Len() > 0)
			{
				State->Frames.Add(DeltaTime * 1000.0f);
				if (State->Frames.Num() >= 6)
				{
					FString Times;
					for (float Ms : State->Frames) Times += FString::Printf(TEXT(" %.0f"), Ms);
					UE_LOG(LogPioneerToolkit, Display, TEXT("Developer: build menu %s, next frames (ms):%s, %s, blueprint time since the last report (inclusive):%s"), *State->Pending, *Times, *PTBuildMenuOpen::TakeDevCounters(), *PTBuildMenuProfilePrivate::TakeReport());
					State->Pending.Reset();
					State->Frames.Reset();
				}
			}
			UUserWidget* Menu = State->Menu.Get();
			if (!Menu) return true;
			const TSharedPtr<SWidget> Slate = Menu->GetCachedWidget();
			const bool bCached = Slate.IsValid();
			const bool bVisible = Menu->IsVisible();
			const bool bViewport = Menu->IsInViewport();
			const bool bParent = Menu->GetParent() != nullptr;
			const int32 Signals = (bCached ? 1 : 0) | (bVisible ? 2 : 0) | (bViewport ? 4 : 0) | (bParent ? 8 : 0);
			if (Signals != State->LastSignals)
			{
				if (State->LastSignals >= 0 && State->Pending.Len() == 0)
				{
					State->Pending = FString::Printf(TEXT("changed (slate %d, visible %d, viewport %d, parent %d), this frame %.0f ms"),
						bCached ? 1 : 0, bVisible ? 1 : 0, bViewport ? 1 : 0, bParent ? 1 : 0, DeltaTime * 1000.0f);
				}
				State->LastSignals = Signals;
			}
			return true;
		});
	}
	/** developer only: wraps the build menu's blueprint functions with a timer (reported by WatchBuildMenu) */
	void ProfileBuildMenu()
	{
		using namespace PTBuildMenuProfilePrivate;
		static bool bDone = false;
		if (bDone || !IsDeveloper()) return;
		bDone = true;
		// the engine's script runner (UObject::ProcessInternal, not exported): the native function most script functions have
		TArray<TPair<FNativeFuncPtr, int32>> Votes; // (function pointers have no hash)
		if (UClass* MenuClass = StaticLoadClass(UObject::StaticClass(), nullptr, TEXT("/Game/FactoryGame/Interface/UI/InGame/BuildMenu/Prototype/Widget_BuildMenu.Widget_BuildMenu_C")))
		{
			for (TFieldIterator<UFunction> It(MenuClass, EFieldIteratorFlags::ExcludeSuper); It; ++It)
			{
				if (!It->HasAnyFunctionFlags(FUNC_Native) && It->Script.Num() > 0 && It->GetNativeFunc()) 
				{
					const FNativeFuncPtr Ptr = It->GetNativeFunc();
					TPair<FNativeFuncPtr, int32>* Found = Votes.FindByPredicate([Ptr](const TPair<FNativeFuncPtr, int32>& V) { return V.Key == Ptr; });
					if (Found) ++Found->Value; else Votes.Emplace(Ptr, 1);
				}
			}
		}
		int32 Best = 0;
		for (const TPair<FNativeFuncPtr, int32>& Vote : Votes)
		{
			if (Vote.Value > Best) { Best = Vote.Value; GProcessInternal = Vote.Key; }
		}
		if (!GProcessInternal || Best < 5)
		{
			UE_LOG(LogPioneerToolkit, Warning, TEXT("Developer: build menu profiler off, script runner not found"));
			return;
		}
		int32 Count = 0;
		for (const TCHAR* Path : {
			TEXT("/Game/FactoryGame/Interface/UI/InGame/BuildMenu/Prototype/Widget_BuildMenu.Widget_BuildMenu_C"),
			TEXT("/Game/FactoryGame/Interface/UI/InGame/BuildMenu/Prototype/BPW_BuildMenu_Browser.BPW_BuildMenu_Browser_C"),
			TEXT("/Game/FactoryGame/Interface/UI/InGame/BuildMenu/Prototype/Widget_BuildMenuRecipeButton.Widget_BuildMenuRecipeButton_C"),
			TEXT("/Game/FactoryGame/Interface/UI/InGame/BuildMenu/Prototype/Widget_BuildMenu_SubCategoryButton.Widget_BuildMenu_SubCategoryButton_C"),
			TEXT("/Game/FactoryGame/Interface/UI/InGame/Customiser/BPW_Customiser.BPW_Customiser_C"),
			TEXT("/Game/FactoryGame/Interface/UI/InGame/BuildMenu/Blueprints/BPW_BlueprintMenu.BPW_BlueprintMenu_C"),
			TEXT("/Game/FactoryGame/Equipment/BuildGun/BP_BuildGunStateMenu.BP_BuildGunStateMenu_C") })
		{
			Count += WrapClass(StaticLoadClass(UObject::StaticClass(), nullptr, Path));
		}
		UE_LOG(LogPioneerToolkit, Display, TEXT("Developer: build menu profiler on, %d blueprint functions timed"), Count);
	}
}
