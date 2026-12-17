// Hard drive shop (Research page, side panel): spend a hard drive on any alternate recipe instead of the random choice.
// A drive analyzed in the MAM is claimed through the game itself: its offered recipes are swapped for the chosen one
// right before the claim, so notifications, save and unlock work exactly like the game's own choice screen.
#include "PTSubsystem.h"
#include "PTLog.h"
#include "PTGameAccess.h"
#include "FGResearchManager.h"
#include "FGHardDrive.h"
#include "FGSchematicManager.h"
#include "FGSchematic.h"
#include "FGCharacterPlayer.h"
#include "FGPlayerController.h"
#include "FGInventoryComponent.h"
#include "FGCentralStorageSubsystem.h"
#include "Resources/FGItemDescriptor.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/NativeWidgetHost.h"
#include "Components/PanelWidget.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "UObject/UObjectHash.h"
#include "UI/PTStyle.h"
#include "UI/PTWidgetUtil.h"
#include "UI/SPTHddShop.h"

static TSubclassOf<UFGItemDescriptor> PT_HardDriveItem()
{
	static TWeakObjectPtr<UClass> Cached;
	if (!Cached.IsValid())
	{
		UClass* Class = FSoftClassPath(TEXT("/Game/FactoryGame/Resource/Environment/CrashSites/Desc_HardDrive.Desc_HardDrive_C")).TryLoadClass<UFGItemDescriptor>();
		Cached = Class;
	}
	return Cached.Get();
}

int32 APTSubsystem::GetHardDriveCount() const
{
	int32 Count = FPTGameAccess::NumUnclaimedHardDrives(AFGResearchManager::Get(GetWorld()));
	const TSubclassOf<UFGItemDescriptor> Item = PT_HardDriveItem();
	if (!Item) return Count;
	if (const AFGCharacterPlayer* Player = GetPlayer())
	{
		if (const UFGInventoryComponent* Inventory = Player->GetInventory()) Count += Inventory->GetNumItems(Item);
	}
	if (const AFGCentralStorageSubsystem* Depot = AFGCentralStorageSubsystem::Get(GetWorld()))
	{
		Count += Depot->GetNumItemsFromCentralStorage(Item);
	}
	return Count;
}

FText APTSubsystem::BuyWithHardDrive(TSubclassOf<UFGSchematic> Schematic)
{
	if (IsJoinedClient()) return HostOnlyText();
	UWorld* World = GetWorld();
	AFGSchematicManager* Manager = AFGSchematicManager::Get(World);
	AFGResearchManager* Research = AFGResearchManager::Get(World);
	AFGCharacterPlayer* Player = GetPlayer();
	AFGPlayerController* PC = Player ? Cast<AFGPlayerController>(Player->GetController()) : nullptr;
	if (!Manager || !Research || !Player || !PC || !Schematic) return NSLOCTEXT("PioneerToolkit", "T_Not_available", "Not available");
	const FText Name = UFGSchematic::GetSchematicDisplayName(Schematic);
	if (Manager->IsSchematicPurchased(Schematic)) return FText::Format(NSLOCTEXT("PioneerToolkit", "T_Already_unlocked_N", "Already unlocked: {0}"), Name);

	// 1. a hard drive analyzed in the MAM: the game claims it, offering only the chosen recipe
	int32 DriveID = INDEX_NONE;
	TArray<TSubclassOf<UFGSchematic>> OldRewards;
	if (FPTGameAccess::SwapFirstHardDriveRewards(Research, { Schematic }, DriveID, OldRewards))
	{
		TArray<UFGHardDrive*> Drives;
		Research->GetUnclaimedHardDrives(Drives);
		UFGHardDrive* Drive = nullptr;
		for (UFGHardDrive* D : Drives)
		{
			if (FPTGameAccess::GetHardDriveID(D) == DriveID) { Drive = D; break; }
		}
		if (Drive) Research->ClaimHardDrive(PC, Drive, Schematic);
		if (Manager->IsSchematicPurchased(Schematic))
		{
			UE_LOG(LogPioneerToolkit, Display, TEXT("Hard drive shop: MAM hard drive %d spent on %s"), DriveID, *Name.ToString());
			RefreshPurchasedCache();
			return FText::Format(NSLOCTEXT("PioneerToolkit", "T_Hdd_bought_N", "Hard drive spent: {0}"), Name);
		}
		// the game did not take it: the drive keeps its own offer
		FPTGameAccess::SetHardDriveRewards(Research, DriveID, OldRewards);
		UE_LOG(LogPioneerToolkit, Warning, TEXT("Hard drive shop: claiming MAM hard drive %d for %s failed"), DriveID, *Name.ToString());
	}

	// 2. a hard drive item from the inventory, then the depot
	{
		const TSubclassOf<UFGItemDescriptor> Item = PT_HardDriveItem();
		bool bPaid = false;
		if (Item)
		{
			UFGInventoryComponent* Inventory = Player->GetInventory();
			if (Inventory && Inventory->GetNumItems(Item) > 0)
			{
				Inventory->Remove(Item, 1);
				bPaid = true;
			}
			else if (AFGCentralStorageSubsystem* Depot = AFGCentralStorageSubsystem::Get(World))
			{
				bPaid = Depot->TryRemoveItemsFromCentralStorage(Item, 1) == 1;
			}
		}
		if (bPaid)
		{
			Manager->GiveAccessToSchematic(Schematic, Player);
			UE_LOG(LogPioneerToolkit, Display, TEXT("Hard drive shop: hard drive item spent on %s"), *Name.ToString());
			RefreshPurchasedCache();
			return FText::Format(NSLOCTEXT("PioneerToolkit", "T_Hdd_bought_N", "Hard drive spent: {0}"), Name);
		}
	}
	return NSLOCTEXT("PioneerToolkit", "T_Hdd_none", "No hard drive to spend.");
}

// ---- the MAM window: our entry in its list on the left, and the shop window over its tree area ----

namespace
{
	UObject* PT_HddReadObject(const UObject* Obj, const TCHAR* Name)
	{
		const FObjectPropertyBase* Prop = Obj ? FindFProperty<FObjectPropertyBase>(Obj->GetClass(), Name) : nullptr;
		return Prop ? Prop->GetObjectPropertyValue_InContainer(Obj) : nullptr;
	}

	/** the tabs on top of the MAM window (Widget_SlidingTabs): 0 = research, 1 = Hard Drive Library */
	UUserWidget* PT_MamTabs(const UUserWidget* Mam) { return Cast<UUserWidget>(PT_HddReadObject(Mam, TEXT("mTabs"))); }

	UWidget* PT_MamTabButton(const UUserWidget* Tabs, int32 Index)
	{
		const FArrayProperty* Prop = Tabs ? FindFProperty<FArrayProperty>(Tabs->GetClass(), TEXT("mButtons")) : nullptr;
		const FObjectPropertyBase* Inner = Prop ? CastField<FObjectPropertyBase>(Prop->Inner) : nullptr;
		if (!Inner) return nullptr;
		FScriptArrayHelper Array(Prop, Prop->ContainerPtrToValuePtr<void>(Tabs));
		return Array.IsValidIndex(Index) ? Cast<UWidget>(Inner->GetObjectPropertyValue(Array.GetRawPtr(Index))) : nullptr;
	}
}

int32 APTSubsystem::GetMamActiveTab() const
{
	const UUserWidget* Tabs = PT_MamTabs(HddMam.Get());
	const FIntProperty* Prop = Tabs ? FindFProperty<FIntProperty>(Tabs->GetClass(), TEXT("mActiveIndex")) : nullptr;
	return Prop ? Prop->GetPropertyValue_InContainer(Tabs) : INDEX_NONE;
}

void APTSubsystem::SetHardDriveShop(bool bEnable)
{
	if (Settings.bHardDriveShop == bEnable) return;
	Settings.bHardDriveShop = bEnable;
	Settings.Save();
	if (!bEnable) CloseHddShop();
	for (const auto& Pair : HddInjected) { if (UUserWidget* Mam = Pair.Key.Get()) ApplyHddShopVisibility(Mam); }
}

void APTSubsystem::ApplyHddShopVisibility(UUserWidget* Mam)
{
	// our entry lies on top of the game's hard drive entry (same overlay): off = the game's entry is seen again
	if (const TWeakObjectPtr<UWidget>* Host = HddInjected.Find(Mam); Host && Host->IsValid())
	{
		const ESlateVisibility Want = Settings.bHardDriveShop ? ESlateVisibility::Visible : ESlateVisibility::Collapsed;
		if ((*Host)->GetVisibility() != Want) (*Host)->SetVisibility(Want);
	}
	// the Hard Drive Library tab: the shop spends those hard drives, the tab is hidden while the shop is on
	UWidget* LibraryTab = PT_MamTabButton(PT_MamTabs(Mam), 1);
	if (!LibraryTab) return;
	if (Settings.bHardDriveShop)
	{
		if (LibraryTab->GetVisibility() != ESlateVisibility::Collapsed)
		{
			HddHiddenTabs.Add(LibraryTab, LibraryTab->GetVisibility());
			LibraryTab->SetVisibility(ESlateVisibility::Collapsed);
			UE_LOG(LogPioneerToolkit, Display, TEXT("Hard drive shop: Hard Drive Library tab hidden"));
		}
	}
	else if (const ESlateVisibility* Before = HddHiddenTabs.Find(LibraryTab))
	{
		LibraryTab->SetVisibility(*Before);
		HddHiddenTabs.Remove(LibraryTab);
	}
}

void APTSubsystem::OpenHddShop()
{
	if (HddShop.IsValid() && HddMam.IsValid() && Settings.bHardDriveShop) HddShop->Open();
}

void APTSubsystem::CloseHddShop()
{
	if (HddShop.IsValid()) HddShop->Close();
}

bool APTSubsystem::IsHddShopOpen() const
{
	return HddShop.IsValid() && HddShop->IsOpen();
}

void APTSubsystem::TickHddShopMam()
{
	if (!bMamWindowClassLoaded)
	{
		bMamWindowClassLoaded = true;
		MamWindowClass = StaticLoadClass(UUserWidget::StaticClass(), nullptr,
			TEXT("/Game/FactoryGame/Buildable/-Shared/WorkBench/BPW_MAM.BPW_MAM_C"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		UE_LOG(LogPioneerToolkit, Display, TEXT("Hard drive shop: MAM window widget %s"), MamWindowClass ? TEXT("found") : TEXT("NOT found"));
	}
	UUserWidget* Shown = nullptr;
	if (MamWindowClass)
	{
		TArray<UObject*> Found;
		GetObjectsOfClass(MamWindowClass, Found, true);
		for (UObject* Obj : Found)
		{
			UUserWidget* Widget = Cast<UUserWidget>(Obj);
			if (!Widget || Widget->HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject) || Widget->GetWorld() != GetWorld()) continue;
			if (!Widget->GetCachedWidget().IsValid()) continue;
			InjectHddShopEntry(Widget);
			ApplyHddShopVisibility(Widget);
			if (PTWidgetUtil::IsShown(Widget)) Shown = Widget;
		}
	}
	HddMam = Shown;
	if ((!Shown || !Settings.bHardDriveShop) && IsHddShopOpen()) CloseHddShop();
}

void APTSubsystem::InjectHddShopEntry(UUserWidget* Mam)
{
	if (!Mam || !Mam->WidgetTree || HddInjectFailed.Contains(Mam)) return;
	if (const TWeakObjectPtr<UWidget>* Host = HddInjected.Find(Mam); Host && Host->IsValid() && (*Host)->GetParent()) return;

	// right under the game's own hard drive entry, in the same list; else at the end of the list
	auto FindWidget = [Mam](const TCHAR* Name) -> UWidget*
	{
		if (UWidget* W = Mam->WidgetTree->FindWidget(FName(Name))) return W;
		const FObjectPropertyBase* Prop = FindFProperty<FObjectPropertyBase>(Mam->GetClass(), Name);
		return Prop ? Cast<UWidget>(Prop->GetObjectPropertyValue_InContainer(Mam)) : nullptr;
	};
	UWidget* GameEntry = FindWidget(TEXT("mHardDriveListButton"));
	UPanelWidget* List = GameEntry ? GameEntry->GetParent() : nullptr;
	if (!List) List = Cast<UPanelWidget>(FindWidget(TEXT("mResearchListContainer")));
	if (!List)
	{
		HddInjectFailed.Add(Mam);
		UE_LOG(LogPioneerToolkit, Warning, TEXT("Hard drive shop: MAM list not found, no shop entry"));
		return;
	}
	int32 Index = GameEntry ? List->GetChildIndex(GameEntry) + 1 : List->GetChildrenCount();
	if (Index <= 0 || Index > List->GetChildrenCount()) Index = List->GetChildrenCount();

	TWeakObjectPtr<APTSubsystem> WeakSelf = this;
	TSharedPtr<FSlateBrush> Icon = MakeShared<FSlateBrush>();
	{ const TSubclassOf<UFGItemDescriptor> Item = PT_HardDriveItem(); Icon->SetResourceObject(Item ? UFGItemDescriptor::GetSmallIcon(Item) : nullptr); }
	Icon->ImageSize = FVector2D(28.f, 28.f);
	TSharedRef<SWidget> Entry = SNew(SBox).HeightOverride(48.f)
		[
			SNew(SBorder).BorderImage(PTStyle::White()).Padding(1.f).BorderBackgroundColor(FSlateColor(PTStyle::WindowOutline))
			[
				SNew(SButton)
				.ButtonStyle(&PTStyle::DarkButton())
				.VAlign(VAlign_Center)
				.ContentPadding(FMargin(10.f, 0.f))
				.OnClicked_Lambda([WeakSelf]()
				{
					if (APTSubsystem* S = WeakSelf.Get()) { if (S->IsHddShopOpen()) S->CloseHddShop(); else S->OpenHddShop(); }
					return FReply::Handled();
				})
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
					[
						SNew(SImage).Image_Lambda([Icon]() { return Icon.Get(); }).DesiredSizeOverride(FVector2D(28.f, 28.f))
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(STextBlock).Font(PTStyle::Font(12, true))
						.Text(NSLOCTEXT("PioneerToolkit", "HddShopTitle", "Hard drive shop"))
						.ColorAndOpacity_Lambda([WeakSelf]() { const APTSubsystem* S = WeakSelf.Get(); return FSlateColor(S ? S->GetSettings().Accent : PTStyle::DefaultAccent); })
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
					[
						SNew(STextBlock).Font(PTStyle::Font(12, true)).ColorAndOpacity(FSlateColor(PTStyle::TextNormal))
						.Text_Lambda([WeakSelf]() { const APTSubsystem* S = WeakSelf.Get(); return FText::AsNumber(S ? S->GetHardDriveCount() : 0); })
					]
				]
			]
		];

	UNativeWidgetHost* Host = Mam->WidgetTree->ConstructWidget<UNativeWidgetHost>(UNativeWidgetHost::StaticClass());
	Host->SetContent(Entry);
	UPanelSlot* NewSlot = List->InsertChildAt(Index, Host);
	// Slate only appends new slots: build the list again in the new order
	const TSharedPtr<SWidget> Cached = List->GetCachedWidget();
	if (UVerticalBoxSlot* VSlot = Cast<UVerticalBoxSlot>(NewSlot))
	{
		VSlot->SetHorizontalAlignment(HAlign_Fill);
		VSlot->SetPadding(FMargin(0.f, 4.f, 0.f, 4.f));
		if (Cached.IsValid() && Cached->GetType() == FName(TEXT("SVerticalBox")))
		{
			TSharedRef<SVerticalBox> Box = StaticCastSharedRef<SVerticalBox>(Cached.ToSharedRef());
			Box->ClearChildren();
			for (UPanelSlot* PanelSlot : List->GetSlots()) { if (UVerticalBoxSlot* S = Cast<UVerticalBoxSlot>(PanelSlot)) S->BuildSlot(Box); }
		}
	}
	else if (UScrollBoxSlot* ScrollSlot = Cast<UScrollBoxSlot>(NewSlot))
	{
		ScrollSlot->SetHorizontalAlignment(HAlign_Fill);
		ScrollSlot->SetPadding(FMargin(0.f, 4.f, 0.f, 4.f));
		if (Cached.IsValid() && Cached->GetType() == FName(TEXT("SScrollBox")))
		{
			TSharedRef<SScrollBox> Box = StaticCastSharedRef<SScrollBox>(Cached.ToSharedRef());
			Box->ClearChildren();
			for (UPanelSlot* PanelSlot : List->GetSlots()) { if (UScrollBoxSlot* S = Cast<UScrollBoxSlot>(PanelSlot)) S->BuildSlot(Box); }
		}
	}
	HddInjected.Add(Mam, Host);
	UE_LOG(LogPioneerToolkit, Display, TEXT("Hard drive shop: entry placed in the MAM list (%s, slot %d of %d, game entry %s)"),
		*List->GetClass()->GetName(), Index, List->GetChildrenCount(), GameEntry ? TEXT("found") : TEXT("not found"));
}
