// Finds the game's MAM node info and HUB windows. The buttons themselves are drawn by SPTGameButtons
// on top of the game UI, next to those windows, so the game's own layout is never changed.

#include "PTSubsystem.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "PTPerf.h"
#include "PTLog.h"

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/NativeWidgetHost.h"
#include "Components/PanelWidget.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "UI/PTStyle.h"
#include "UObject/UObjectHash.h"

namespace
{
	const TCHAR* MamNodeInfoPath = TEXT("/Game/FactoryGame/Interface/UI/InGame/MAMTree/Widget_MAMTree_NodeInfo.Widget_MAMTree_NodeInfo_C");
	const TCHAR* HubWidgetPath = TEXT("/Game/FactoryGame/Buildable/Factory/TradingPost/UI/BPW_Hub.BPW_Hub_C");

	void DumpWidget(UWidget* Widget, int32 Depth, int32& Lines)
	{
		if (!Widget || Depth > 30 || Lines > 600) return;
		++Lines;
		const TSharedPtr<SWidget> Slate = Widget->GetCachedWidget();
		const FVector2D Size = Slate.IsValid() ? FVector2D(Slate->GetCachedGeometry().GetLocalSize()) : FVector2D::ZeroVector;
		UE_LOG(LogPioneerToolkit, Display, TEXT("[UI] %s%s '%s' vis=%d var=%d size=%.0fx%.0f slot=%s"),
			*FString::ChrN(Depth * 2, TEXT(' ')), *Widget->GetClass()->GetName(), *Widget->GetName(),
			(int32)Widget->GetVisibility(), Widget->bIsVariable ? 1 : 0, Size.X, Size.Y,
			Widget->Slot ? *Widget->Slot->GetClass()->GetName() : TEXT("-"));

		if (UUserWidget* User = Cast<UUserWidget>(Widget))
		{
			if (Depth > 0 && User->WidgetTree) DumpWidget(User->WidgetTree->RootWidget, Depth + 1, Lines);
			return;
		}
		if (UPanelWidget* Panel = Cast<UPanelWidget>(Widget))
		{
			for (int32 i = 0; i < Panel->GetChildrenCount(); ++i) DumpWidget(Panel->GetChildAt(i), Depth + 1, Lines);
		}
	}
}

namespace
{
	UWidget* FindNamedWidget(UUserWidget* Root, FName Name)
	{
		if (!Root || !Root->WidgetTree) return nullptr;
		if (UWidget* Found = Root->WidgetTree->FindWidget(Name)) return Found;
		if (const FObjectPropertyBase* Prop = FindFProperty<FObjectPropertyBase>(Root->GetClass(), Name))
		{
			return Cast<UWidget>(Prop->GetObjectPropertyValue_InContainer(Root));
		}
		return nullptr;
	}
}

bool APTSubsystem::HasMamButtonInjected(UUserWidget* NodeInfo) const
{
	const TWeakObjectPtr<UWidget>* Host = MamInjected.Find(NodeInfo);
	return Host && Host->IsValid() && (*Host)->GetParent() != nullptr;
}

void APTSubsystem::InjectMamButton(UUserWidget* NodeInfo)
{
	if (!NodeInfo || !NodeInfo->WidgetTree || HasMamButtonInjected(NodeInfo) || MamInjectFailed.Contains(NodeInfo)) return;
	UVerticalBox* Content = Cast<UVerticalBox>(FindNamedWidget(NodeInfo, TEXT("mContent")));
	UWidget* ButtonInfo = FindNamedWidget(NodeInfo, TEXT("mButtonInfo"));
	if (!Content)
	{
		MamInjectFailed.Add(NodeInfo);
		UE_LOG(LogPioneerToolkit, Display, TEXT("MAM: mContent not found, using the button next to the box"));
		return;
	}
	int32 Index = ButtonInfo ? Content->GetChildIndex(ButtonInfo) : INDEX_NONE;
	if (Index == INDEX_NONE) Index = FMath::Min(1, Content->GetChildrenCount());

	// the button: unlock / unresearch the schematic the box shows
	TWeakObjectPtr<UUserWidget> WeakInfo = NodeInfo;
	TWeakObjectPtr<APTSubsystem> WeakSelf = this;
	TSharedRef<FText> Result = MakeShared<FText>();
	TSharedRef<double> ResultTime = MakeShared<double>(-100.0);
	auto GetSchematic = [WeakInfo]() -> UClass*
	{
		const UUserWidget* Info = WeakInfo.Get();
		const FObjectPropertyBase* Prop = Info ? FindFProperty<FObjectPropertyBase>(Info->GetClass(), TEXT("mSchematic")) : nullptr;
		return Prop ? Cast<UClass>(Prop->GetObjectPropertyValue_InContainer(Info)) : nullptr;
	};
	auto IsUnlocked = [WeakSelf, GetSchematic]()
	{
		const APTSubsystem* S = WeakSelf.Get();
		UClass* Schematic = GetSchematic();
		return S && Schematic && S->IsSchematicUnlocked(Schematic);
	};

	TSharedRef<SWidget> Button = SNew(SBox).WidthOverride(260.f).HeightOverride(36.f)
		[
			SNew(SBorder).BorderImage(PTStyle::White()).Padding(1.f).BorderBackgroundColor(FSlateColor(PTStyle::WindowOutline))
			[
				SNew(SButton)
				.ButtonStyle(&PTStyle::DarkButton())
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				.OnClicked_Lambda([WeakSelf, GetSchematic, IsUnlocked, Result, ResultTime]()
				{
					APTSubsystem* S = WeakSelf.Get();
					UClass* Schematic = GetSchematic();
					if (S && Schematic)
					{
						*Result = IsUnlocked() ? S->UnresearchSchematic(Schematic) : S->UnlockSchematic(Schematic);
						*ResultTime = FPlatformTime::Seconds();
					}
					return FReply::Handled();
				})
				[
					SNew(STextBlock)
					.Font(PTStyle::Font(12, true))
					.ColorAndOpacity_Lambda([WeakSelf, IsUnlocked]()
					{
						if (IsUnlocked()) return FSlateColor(FLinearColor(1.f, 0.35f, 0.3f));
						APTSubsystem* S = WeakSelf.Get();
						return FSlateColor(S ? S->GetSettings().Accent : FLinearColor::White);
					})
					.Text_Lambda([IsUnlocked, Result, ResultTime]()
					{
						if (FPlatformTime::Seconds() - *ResultTime < 2.5) return *Result;
						return FText::FromString(IsUnlocked() ? TEXT("Unresearch") : TEXT("Unlock research"));
					})
				]
			]
		];

	UNativeWidgetHost* Host = NodeInfo->WidgetTree->ConstructWidget<UNativeWidgetHost>(UNativeWidgetHost::StaticClass());
	Host->SetContent(Button);
	if (UVerticalBoxSlot* VSlot = Cast<UVerticalBoxSlot>(Content->InsertChildAt(Index, Host)))
	{
		VSlot->SetHorizontalAlignment(HAlign_Center);
		VSlot->SetPadding(FMargin(0.f, 10.f, 0.f, 6.f));
	}
	// Slate only appends new slots: build the box again in the new order
	const TSharedPtr<SWidget> Cached = Content->GetCachedWidget();
	if (Cached.IsValid() && Cached->GetType() == FName(TEXT("SVerticalBox")))
	{
		TSharedRef<SVerticalBox> Box = StaticCastSharedRef<SVerticalBox>(Cached.ToSharedRef());
		Box->ClearChildren();
		for (UPanelSlot* PanelSlot : Content->GetSlots())
		{
			if (UVerticalBoxSlot* VSlot = Cast<UVerticalBoxSlot>(PanelSlot)) VSlot->BuildSlot(Box);
		}
	}
	MamInjected.Add(NodeInfo, Host);
	UE_LOG(LogPioneerToolkit, Display, TEXT("MAM: button placed inside the node info box (slot %d)"), Index);
}

void APTSubsystem::DumpGameUIOnce(UUserWidget* Widget)
{
	// development help: the widget tree of a game window in the log, only with -PioneerToolkitDumpUI on the command line
	static const bool bDump = FParse::Param(FCommandLine::Get(), TEXT("PioneerToolkitDumpUI"));
	if (!bDump || !Widget || DumpedGameUIClasses.Contains(Widget->GetClass()->GetFName())) return;
	DumpedGameUIClasses.Add(Widget->GetClass()->GetFName());
	UE_LOG(LogPioneerToolkit, Display, TEXT("[UI] ---- widget tree of %s ----"), *Widget->GetClass()->GetName());
	int32 Lines = 0;
	if (Widget->WidgetTree) DumpWidget(Widget->WidgetTree->RootWidget, 1, Lines);
}

void APTSubsystem::TickGameUIButtons()
{
	PTPerf::FScope PerfScope(PTPerf::GameUIButtons);
	if (!bGameUIClassesLoaded)
	{
		bGameUIClassesLoaded = true;
		MamNodeInfoClass = StaticLoadClass(UUserWidget::StaticClass(), nullptr, MamNodeInfoPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		HubWidgetClass = StaticLoadClass(UUserWidget::StaticClass(), nullptr, HubWidgetPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		UE_LOG(LogPioneerToolkit, Display, TEXT("MAM node info widget %s, HUB widget %s"),
			MamNodeInfoClass ? TEXT("found") : TEXT("NOT found"), HubWidgetClass ? TEXT("found") : TEXT("NOT found"));
	}

	for (int32 Kind = 0; Kind < 2; ++Kind)
	{
		UClass* Class = Kind == 1 ? HubWidgetClass.Get() : MamNodeInfoClass.Get();
		const int32 Before = GameUIWidgets[Kind].Num();
		GameUIWidgets[Kind].Reset();
		if (!Class) continue;

		TArray<UObject*> Found;
		GetObjectsOfClass(Class, Found, true);
		for (UObject* Obj : Found)
		{
			UUserWidget* Widget = Cast<UUserWidget>(Obj);
			if (!Widget || Widget->HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject) || Widget->GetWorld() != GetWorld()) continue;
			if (!Widget->GetCachedWidget().IsValid()) continue;
			GameUIWidgets[Kind].Add(Widget);
			DumpGameUIOnce(Widget);
			if (Kind == 0) InjectMamButton(Widget);
		}
		if (GameUIWidgets[Kind].Num() != Before)
		{
			UE_LOG(LogPioneerToolkit, Display, TEXT("%s windows alive: %d"), Kind == 1 ? TEXT("HUB") : TEXT("MAM node info"), GameUIWidgets[Kind].Num());
		}
	}
}

void APTSubsystem::RefreshOpenMamTree()
{
	PTPerf::FScope PerfScope(PTPerf::MamRefresh);
	static const TCHAR* GridPath = TEXT("/Game/FactoryGame/Interface/UI/InGame/MAMTree/Widget_MAMTree_Grid.Widget_MAMTree_Grid_C");
	UClass* GridClass = FindObject<UClass>(nullptr, GridPath);
	if (!GridClass) GridClass = StaticLoadClass(UUserWidget::StaticClass(), nullptr, GridPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!GridClass)
	{
		UE_LOG(LogPioneerToolkit, Display, TEXT("MAM refresh: grid widget class not found"));
		return;
	}

	TArray<UObject*> Found;
	GetObjectsOfClass(GridClass, Found, true);
	for (UObject* Obj : Found)
	{
		UUserWidget* Grid = Cast<UUserWidget>(Obj);
		if (!Grid || Grid->HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject) || Grid->GetWorld() != GetWorld() || !Grid->GetCachedWidget().IsValid()) continue;

		// 1) LoadSelectedTree() without parameters
		UFunction* Load = Grid->FindFunction(TEXT("LoadSelectedTree"));
		if (Load && Load->NumParms == 0)
		{
			Grid->ProcessEvent(Load, nullptr);
			UE_LOG(LogPioneerToolkit, Display, TEXT("MAM refresh: LoadSelectedTree()"));
			continue;
		}

		// 2) SelectResearchTree(<the tree that is shown now>)
		UFunction* Select = Grid->FindFunction(TEXT("SelectResearchTree"));
		const FProperty* Current = FindFProperty<FProperty>(Grid->GetClass(), TEXT("SelectedResearchTree"));
		if (Select && Current && Select->NumParms >= 1)
		{
			uint8* Params = (uint8*)FMemory_Alloca(FMath::Max<int32>(Select->ParmsSize, 1));
			FMemory::Memzero(Params, Select->ParmsSize);
			Select->InitializeStruct(Params);
			bool bOk = false;
			for (TFieldIterator<FProperty> It(Select); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
			{
				if (It->SameType(Current))
				{
					It->CopyCompleteValue(It->ContainerPtrToValuePtr<void>(Params), Current->ContainerPtrToValuePtr<void>(Grid));
					bOk = true;
				}
				break; // first parameter only
			}
			if (bOk)
			{
				Grid->ProcessEvent(Select, Params);
				UE_LOG(LogPioneerToolkit, Display, TEXT("MAM refresh: SelectResearchTree(current)"));
			}
			Select->DestroyStruct(Params);
			if (bOk) continue;
		}

		// nothing worked: log the signatures so we can pick the right one next time
		for (const TCHAR* Name : { TEXT("LoadSelectedTree"), TEXT("SelectResearchTree"), TEXT("GenerateTree") })
		{
			if (UFunction* F = Grid->FindFunction(Name))
			{
				FString Sig;
				for (TFieldIterator<FProperty> It(F); It && It->HasAnyPropertyFlags(CPF_Parm); ++It) Sig += It->GetCPPType() + TEXT(" ") + It->GetName() + TEXT(", ");
				UE_LOG(LogPioneerToolkit, Display, TEXT("MAM refresh: %s(%s)"), Name, *Sig);
			}
		}
		UE_LOG(LogPioneerToolkit, Display, TEXT("MAM refresh: SelectedResearchTree property %s"), Current ? *Current->GetCPPType() : TEXT("missing"));
	}
}
