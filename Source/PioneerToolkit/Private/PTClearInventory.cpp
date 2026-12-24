// Clear inventory (2.0.1, alex 20.12.2026): a button next to the trash can of the game's inventory window empties the
// player's main inventory after the game's own "OK / Cancel" popup. Equipment, hand slots and the hotbar stay.
// Multiplayer: the inventory belongs to the server, a joined client sends EPTAction::ClearInventory (admin right
// EPTPerm::ClearInventory). The button sits in the game's own row (mSortAndTrash, an Overlay) left of the trash can.

#include "PTSubsystem.h"
#include "PTPermissions.h"
#include "PTRemoteCallObject.h"
#include "PTLog.h"
#include "UI/PTStyle.h"

#include "FGCharacterPlayer.h"
#include "FGInventoryComponent.h"
#include "FGBlueprintFunctionLibrary.h"
#include "UI/FGPopupWidget.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/NativeWidgetHost.h"
#include "Components/PanelWidget.h"
#include "Components/HorizontalBox.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "UObject/UObjectHash.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "PioneerToolkit"

namespace
{
	const TCHAR* InventoryAddonPath = TEXT("/Game/FactoryGame/Character/Player/Widget_PlayerInventoryAddon.Widget_PlayerInventoryAddon_C");

	/** last result, shown on the button for a moment */
	FText GClearResult;
	double GClearResultTime = -100.0;

	UWidget* FindAddonWidget(UUserWidget* Root, FName Name)
	{
		if (!Root || !Root->WidgetTree) return nullptr;
		if (UWidget* Found = Root->WidgetTree->FindWidget(Name)) return Found;
		if (const FObjectPropertyBase* Prop = FindFProperty<FObjectPropertyBase>(Root->GetClass(), Name))
		{
			return Cast<UWidget>(Prop->GetObjectPropertyValue_InContainer(Root));
		}
		return nullptr;
	}

	/** the inventory the game widget shows (null: unknown) */
	UObject* ShownInventory(const UUserWidget* Addon, bool& bKnown)
	{
		const FObjectPropertyBase* Prop = Addon ? FindFProperty<FObjectPropertyBase>(Addon->GetClass(), TEXT("mInventoryComponent")) : nullptr;
		bKnown = Prop != nullptr;
		return Prop ? Prop->GetObjectPropertyValue_InContainer(Addon) : nullptr;
	}
}

int32 APTSubsystem::CountInventoryStacks() const
{
	const AFGCharacterPlayer* Player = GetPlayer();
	const UFGInventoryComponent* Inventory = Player ? Player->GetInventory() : nullptr;
	if (!Inventory) return 0;
	int32 Stacks = 0;
	for (int32 Index = 0; Index < Inventory->GetSizeLinear(); ++Index)
	{
		if (Inventory->IsSomethingOnIndex(Index)) ++Stacks;
	}
	return Stacks;
}

FText APTSubsystem::ClearInventory()
{
	if (IsJoinedClient())
	{
		return SendAction(EPTAction::ClearInventory, nullptr, 0, LOCTEXT("ClearInvDone", "Inventory cleared"));
	}
	AFGCharacterPlayer* Player = GetActingPlayer();
	UFGInventoryComponent* Inventory = Player ? Player->GetInventory() : nullptr;
	if (!Inventory) return LOCTEXT("T_Not_available", "Not available");

	// slot by slot (not Empty()): only what is in the slots goes, size and slot filters stay
	int32 Removed = 0;
	for (int32 Index = 0; Index < Inventory->GetSizeLinear(); ++Index)
	{
		if (!Inventory->IsSomethingOnIndex(Index)) continue;
		Inventory->RemoveAllFromIndex(Index);
		++Removed;
	}
	ActionDone = Removed;
	UE_LOG(LogPioneerToolkit, Display, TEXT("Clear inventory: %d stacks removed (%s)"), Removed, *GetNameSafe(Player));
	return LOCTEXT("ClearInvDone", "Inventory cleared");
}

void APTSubsystem::RequestClearInventory()
{
	if (IsJoinedClient() && !GetServerRco())
	{
		GClearResult = NoServerModText();
		GClearResultTime = FPlatformTime::Seconds();
		return;
	}
	if (BlockedByHost(EPTPerm::ClearInventory)) return;
	const int32 Stacks = CountInventoryStacks();
	APlayerController* PC = GetLocalPC();
	if (Stacks <= 0 || !PC) return;

	FPopupClosed Closed;
	Closed.BindUFunction(this, GET_FUNCTION_NAME_CHECKED(APTSubsystem, OnClearInventoryPopupClosed));
	UFGBlueprintFunctionLibrary::AddPopupWithCloseDelegate(PC,
		LOCTEXT("ClearInvTitle", "Clear inventory"),
		FText::Format(LOCTEXT("ClearInvBody", "Remove all items from your inventory ({0} stacks)?\nEquipment stays. This cannot be undone."), FText::AsNumber(Stacks)),
		Closed, PID_OK_CANCEL, nullptr, this, true);
}

void APTSubsystem::OnClearInventoryPopupClosed(bool bConfirmed)
{
	if (!bConfirmed) return;
	GClearResult = ClearInventory();
	GClearResultTime = FPlatformTime::Seconds();
}

void APTSubsystem::TickClearInventoryButtons()
{
	if (IsRunningDedicatedServer()) return;
	if (!bInventoryAddonClassLoaded)
	{
		bInventoryAddonClassLoaded = true;
		InventoryAddonClass = StaticLoadClass(UUserWidget::StaticClass(), nullptr, InventoryAddonPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		UE_LOG(LogPioneerToolkit, Display, TEXT("Clear inventory: inventory window widget %s"), InventoryAddonClass ? TEXT("found") : TEXT("NOT found"));
	}
	if (!InventoryAddonClass) return;

	TArray<UObject*> Found;
	GetObjectsOfClass(InventoryAddonClass, Found, true);
	for (UObject* Obj : Found)
	{
		UUserWidget* Addon = Cast<UUserWidget>(Obj);
		if (!Addon || Addon->HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject) || Addon->GetWorld() != GetWorld()) continue;
		if (!Addon->GetCachedWidget().IsValid()) continue;
		InjectClearInventoryButton(Addon);
	}
}

void APTSubsystem::InjectClearInventoryButton(UUserWidget* Addon)
{
	if (!Addon || !Addon->WidgetTree || ClearInvInjectFailed.Contains(Addon)) return;
	if (const TWeakObjectPtr<UWidget>* Old = ClearInvInjected.Find(Addon); Old && Old->IsValid() && (*Old)->GetParent()) return;

	// The game's row is an Overlay (sort button left, trash can right, log 20.12.2026): our button is laid on top,
	// left of the trash can, placed by the trash can's geometry every frame. Horizontal / vertical box: inserted before it.
	UPanelWidget* Row = Cast<UPanelWidget>(FindAddonWidget(Addon, TEXT("mSortAndTrash")));
	UOverlay* Overlay = Cast<UOverlay>(Row);
	UHorizontalBox* HBox = Cast<UHorizontalBox>(Row);
	UVerticalBox* VBox = Cast<UVerticalBox>(Row);
	UWidget* Trash = FindAddonWidget(Addon, TEXT("mTrash"));
	if ((!Overlay && !HBox && !VBox) || (Overlay && !Trash))
	{
		ClearInvInjectFailed.Add(Addon);
		UE_LOG(LogPioneerToolkit, Display, TEXT("Clear inventory: row mSortAndTrash %s (%s), trash can %s, no button"),
			Row ? TEXT("found") : TEXT("not found"), Row ? *Row->GetClass()->GetName() : TEXT("-"), Trash ? TEXT("found") : TEXT("not found"));
		return;
	}
	// box: the child of the row that holds mTrash (our button goes before it), else at the end
	UWidget* TrashChild = Trash;
	while (TrashChild && TrashChild->GetParent() != Row) TrashChild = TrashChild->GetParent();
	const int32 TrashIndex = TrashChild ? Row->GetChildIndex(TrashChild) : INDEX_NONE;
	const int32 Index = TrashIndex != INDEX_NONE ? TrashIndex : Row->GetChildrenCount();

	constexpr float ButtonWidth = 96.f;
	constexpr float Gap = 8.f;
	const bool bOverlay = Overlay != nullptr;
	TWeakObjectPtr<APTSubsystem> WeakSelf = this;
	TWeakObjectPtr<UUserWidget> WeakAddon = Addon;
	TWeakObjectPtr<UWidget> WeakTrash = Trash;
	TWeakObjectPtr<UWidget> WeakRow = Row;
	auto HasResult = []() { return FPlatformTime::Seconds() - GClearResultTime < 2.5; };
	// overlay: top left of the trash can in the row's space and its height (Z = 0: not laid out yet)
	auto TrashBox = [WeakTrash, WeakRow]() -> FVector3f
	{
		const UWidget* T = WeakTrash.Get();
		const UWidget* R = WeakRow.Get();
		const TSharedPtr<SWidget> TS = T ? T->GetCachedWidget() : nullptr;
		const TSharedPtr<SWidget> RS = R ? R->GetCachedWidget() : nullptr;
		if (!TS.IsValid() || !RS.IsValid()) return FVector3f::ZeroVector;
		const FGeometry& RG = RS->GetTickSpaceGeometry();
		const FGeometry& TG = TS->GetTickSpaceGeometry();
		const FVector2D TopLeft = RG.AbsoluteToLocal(TG.GetAbsolutePosition());
		const FVector2D BottomRight = RG.AbsoluteToLocal(TG.GetAbsolutePosition() + TG.GetAbsoluteSize());
		return FVector3f((float)TopLeft.X, (float)TopLeft.Y, (float)(BottomRight.Y - TopLeft.Y));
	};

	TSharedRef<SWidget> Button = SNew(SBox)
		.Visibility_Lambda([WeakSelf, WeakAddon, bOverlay, TrashBox]()
		{
			const APTSubsystem* S = WeakSelf.Get();
			if (!S || !S->GetClearInventoryButton() || S->IsPermDenied(EPTPerm::ClearInventory)) return EVisibility::Collapsed;
			// the same window part can show another inventory: only for our own
			bool bKnown = false;
			const UObject* Shown = ShownInventory(WeakAddon.Get(), bKnown);
			const AFGCharacterPlayer* Player = S->GetPlayer();
			if (bKnown && (!Player || Shown != Player->GetInventory())) return EVisibility::Collapsed;
			if (bOverlay && TrashBox().Z <= 1.f) return EVisibility::Hidden; // trash can not laid out yet
			// the empty space around the button lets clicks and drag & drop through to the game (trash can)
			return EVisibility::SelfHitTestInvisible;
		})
		.Padding_Lambda([bOverlay, TrashBox, ButtonWidth, Gap]()
		{
			if (!bOverlay) return FMargin(0.f);
			const FVector3f Box = TrashBox();
			return FMargin(FMath::Max(0.f, Box.X - ButtonWidth - Gap), FMath::Max(0.f, Box.Y), 0.f, 0.f);
		})
		[
			SNew(SBox)
			.WidthOverride(ButtonWidth)
			.HeightOverride_Lambda([bOverlay, TrashBox]() -> FOptionalSize
			{
				if (!bOverlay) return FOptionalSize();
				const float H = TrashBox().Z;
				return H > 1.f ? FOptionalSize(H) : FOptionalSize(36.f);
			})
			.MinDesiredHeight(36.f)
			.ToolTipText(LOCTEXT("ClearInvTip", "Removes all items from your inventory (asks first). Equipment stays."))
			[
				SNew(SBorder).BorderImage(PTStyle::White()).Padding(1.f).BorderBackgroundColor(FSlateColor(PTStyle::Fixed::DangerDark))
				[
					SNew(SButton)
					.ButtonStyle(&PTStyle::Fixed::DarkButton())
					.HAlign(HAlign_Center)
					.VAlign(VAlign_Center)
					.IsEnabled_Lambda([WeakSelf]() { const APTSubsystem* S = WeakSelf.Get(); return S && S->CountInventoryStacks() > 0; })
					.OnClicked_Lambda([WeakSelf]()
					{
						if (APTSubsystem* S = WeakSelf.Get()) S->RequestClearInventory();
						return FReply::Handled();
					})
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 5.f, 0.f)
						[
							SNew(SBox).WidthOverride(16.f).HeightOverride(16.f)
							.Visibility_Lambda([HasResult]() { return HasResult() ? EVisibility::Collapsed : EVisibility::Visible; })
							[
								SNew(SImage).Image(PTStyle::Icon(TEXT("trash"))).ColorAndOpacity(FSlateColor(PTStyle::Fixed::Danger))
							]
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							SNew(STextBlock)
							.Font(PTStyle::Font(11, true))
							.ColorAndOpacity(FSlateColor(PTStyle::Fixed::Danger))
							.Text_Lambda([HasResult]() { return HasResult() ? GClearResult : LOCTEXT("ClearInvButton", "Clear"); })
						]
					]
				]
			]
		];

	UNativeWidgetHost* Host = Addon->WidgetTree->ConstructWidget<UNativeWidgetHost>(UNativeWidgetHost::StaticClass());
	Host->SetContent(Button);
	// the host itself must not catch clicks either: in the overlay it covers the sort button (only the button does)
	Host->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

	if (Overlay)
	{
		// on top of the row (added last = drawn last), placed by the padding above
		if (UOverlaySlot* OSlot = Cast<UOverlaySlot>(Overlay->AddChild(Host)))
		{
			OSlot->SetHorizontalAlignment(HAlign_Left);
			OSlot->SetVerticalAlignment(VAlign_Top);
		}
	}
	else
	{
		UPanelSlot* NewSlot = Row->InsertChildAt(Index, Host);
		// Slate only appends new slots: build the box again in the new order
		const TSharedPtr<SWidget> Cached = Row->GetCachedWidget();
		if (HBox)
		{
			if (UHorizontalBoxSlot* HSlot = Cast<UHorizontalBoxSlot>(NewSlot))
			{
				HSlot->SetVerticalAlignment(VAlign_Fill);
				HSlot->SetPadding(FMargin(0.f, 0.f, Gap, 0.f));
			}
			if (Cached.IsValid() && Cached->GetType() == FName(TEXT("SHorizontalBox")))
			{
				TSharedRef<SHorizontalBox> Box = StaticCastSharedRef<SHorizontalBox>(Cached.ToSharedRef());
				Box->ClearChildren();
				for (UPanelSlot* PanelSlot : HBox->GetSlots())
				{
					if (UHorizontalBoxSlot* S = Cast<UHorizontalBoxSlot>(PanelSlot)) S->BuildSlot(Box);
				}
			}
		}
		else
		{
			if (UVerticalBoxSlot* VSlot = Cast<UVerticalBoxSlot>(NewSlot))
			{
				VSlot->SetHorizontalAlignment(HAlign_Fill);
				VSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 6.f));
			}
			if (Cached.IsValid() && Cached->GetType() == FName(TEXT("SVerticalBox")))
			{
				TSharedRef<SVerticalBox> Box = StaticCastSharedRef<SVerticalBox>(Cached.ToSharedRef());
				Box->ClearChildren();
				for (UPanelSlot* PanelSlot : VBox->GetSlots())
				{
					if (UVerticalBoxSlot* S = Cast<UVerticalBoxSlot>(PanelSlot)) S->BuildSlot(Box);
				}
			}
		}
	}
	ClearInvInjected.Add(Addon, Host);
	UE_LOG(LogPioneerToolkit, Display, TEXT("Clear inventory: button placed in %s (%s, trash can %s)"),
		*Row->GetClass()->GetName(), bOverlay ? TEXT("on top, left of the trash can") : *FString::Printf(TEXT("slot %d"), Index),
		TrashIndex != INDEX_NONE ? TEXT("found") : TEXT("not found"));
}

#undef LOCTEXT_NAMESPACE
