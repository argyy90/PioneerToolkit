#include "UI/SPTHddShop.h"

#include "Framework/Application/SlateApplication.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SCanvas.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "Blueprint/UserWidget.h"
#include "UObject/UnrealType.h"

#include "FGSchematic.h"
#include "FGRecipe.h"
#include "FGCategory.h"
#include "Unlocks/FGUnlockRecipe.h"
#include "Unlocks/FGUnlockInventorySlot.h"
#include "Unlocks/FGUnlockArmEquipmentSlot.h"
#include "Resources/FGItemDescriptor.h"
#include "Buildables/FGBuildable.h"

#include "PTLog.h"
#include "PTSubsystem.h"
#include "UI/PTStyle.h"
#include "UI/PTWidgetUtil.h"

#define LOCTEXT_NAMESPACE "PioneerToolkit"

using namespace PTStyle;

namespace
{
	constexpr float HddCardWidth = 300.f;
	constexpr float HddCategoryWidth = 210.f;

	UObject* HddReadProp(const UObject* Obj, const TCHAR* Name)
	{
		if (!Obj) return nullptr;
		const FObjectPropertyBase* Prop = FindFProperty<FObjectPropertyBase>(Obj->GetClass(), Name);
		return Prop ? Prop->GetObjectPropertyValue_InContainer(Obj) : nullptr;
	}

	/** display name of a machine class (mDisplayName of the buildable's defaults) */
	FText HddMachineName(UClass* Class)
	{
		if (!Class || !Class->IsChildOf(AFGBuildable::StaticClass())) return FText::GetEmpty();
		const FTextProperty* Prop = FindFProperty<FTextProperty>(Class, TEXT("mDisplayName"));
		return Prop ? Prop->GetPropertyValue_InContainer(Class->GetDefaultObject()) : FText::GetEmpty();
	}

	FText HddRateText(float PerMinute)
	{
		FNumberFormattingOptions Options;
		Options.MinimumFractionalDigits = 0;
		Options.MaximumFractionalDigits = 2;
		return FText::AsNumber(PerMinute, &Options);
	}
}

SPTHddShop::~SPTHddShop()
{
	if (PreTickHandle.IsValid() && FSlateApplication::IsInitialized()) FSlateApplication::Get().OnPreTick().Remove(PreTickHandle);
}

void SPTHddShop::Construct(const FArguments& InArgs)
{
	Subsystem = InArgs._Subsystem;
	SetVisibility(EVisibility::Collapsed);
	if (FSlateApplication::IsInitialized()) PreTickHandle = FSlateApplication::Get().OnPreTick().AddSP(this, &SPTHddShop::OnPreTick);

	auto Accent = [this]() { const APTSubsystem* S = Subsystem.Get(); return FSlateColor(S ? S->GetSettings().Accent : DefaultAccent); };

	// search box (same look as the menu's)
	SAssignNew(SearchBox, SEditableTextBox)
		.HintText(LOCTEXT("SearchHdd", "Search recipe, product or ingredient"))
		.Font(Font(11))
		.BackgroundColor(FSlateColor(ControlBg))
		.ForegroundColor(FSlateColor(TextTitle))
		.OnTextChanged_Lambda([this](const FText& T)
		{
			Filter = T.ToString().TrimStartAndEnd().ToLower();
			Armed = INDEX_NONE;
			bCardsDirty = true;
			bScrollTop = true;
			if (const TSharedPtr<SBox> Clear = SearchClear.Pin()) Clear->SetVisibility(T.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible);
		});

	// X to clear the search, shown only while there is something to clear (set on change, no per-frame binding)
	TSharedRef<SBox> ClearSlot = SNew(SBox).Visibility(EVisibility::Collapsed);
	ClearSlot->SetContent(MakeCloseButton([this]() { if (SearchBox.IsValid()) SearchBox->SetText(FText::GetEmpty()); }, LOCTEXT("ClearSearch", "Clear search"), FontSize::Large));
	SearchClear = ClearSlot;

	SAssignNew(CategoryBox, SVerticalBox);
	SAssignNew(CardBox, SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(Spacing::Card, Spacing::Card));

	TSharedRef<SWidget> Window =
		SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(WindowOutline)).Padding(1.f)
		// clicks on the window stay here (not on the MAM below)
		.OnMouseButtonDown_Lambda([](const FGeometry&, const FPointerEvent&) { return FReply::Handled(); })
		[
			SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(ContentBg)).Padding(0.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[MakeTopLine()]
				// title line: name, hard drives, status, switch, search, close
				+ SVerticalBox::Slot().AutoHeight().Padding(16.f, 10.f, 12.f, 10.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 14.f, 0.f)
					[
						SNew(STextBlock).Font(Font(14, true)).ColorAndOpacity(FSlateColor(TextTitle)).Text(LOCTEXT("HddShopTitle", "Hard drive shop"))
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 14.f, 0.f)
					[
						SNew(STextBlock).Font(Font(12, true)).ColorAndOpacity_Lambda(Accent)
						.Text_Lambda([this]() { const APTSubsystem* S = Subsystem.Get(); return FText::Format(LOCTEXT("HddCount", "Hard drives: {0}"), FText::AsNumber(S ? S->GetHardDriveCount() : 0)); })
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
					[
						SNew(STextBlock).Font(Font(11)).ColorAndOpacity(FSlateColor(TextNormal)).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
						.Text_Lambda([this]() { return FPlatformTime::Seconds() - StatusTime < 6.0 ? Status : FText::GetEmpty(); })
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
					[
						SNew(SBox).WidthOverride(300.f)
						[
							SNew(SOverlay)
							+ SOverlay::Slot()[SearchBox.ToSharedRef()]
							+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)[ClearSlot]
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						MakeCloseButton([this]() { Close(); }, LOCTEXT("HddClose", "Close the shop"), FontSize::Title)
					]
				]
				// categories | cards
				+ SVerticalBox::Slot().FillHeight(1.f).Padding(12.f, 0.f, 12.f, 12.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 12.f, 0.f)
					[
						SNew(SBox).WidthOverride(HddCategoryWidth)
						[
							SNew(SScrollBox).ScrollBarThickness(FVector2D(4.f, 4.f))
							+ SScrollBox::Slot()[CategoryBox.ToSharedRef()]
						]
					]
					+ SHorizontalBox::Slot().FillWidth(1.f)
					[
						SAssignNew(CardScroll, SScrollBox).ScrollBarThickness(FVector2D(5.f, 5.f))
						+ SScrollBox::Slot().Padding(0.f, 0.f, 8.f, 0.f)[CardBox.ToSharedRef()]
					]
				]
			]
		];

	ChildSlot
	[
		SNew(SCanvas)
		.Visibility(EVisibility::SelfHitTestInvisible)
		+ SCanvas::Slot()
		.Position(TAttribute<FVector2D>::CreateLambda([this]() { return AreaPos; }))
		.Size(TAttribute<FVector2D>::CreateLambda([this]() { return AreaSize; }))
		[
			Window
		]
	];
}

void SPTHddShop::Open()
{
	bOpen = true;
	Armed = INDEX_NONE;
	bOffersDirty = true;
	TreeAtOpen = HddReadProp(Subsystem.IsValid() ? Subsystem->GetHddShopMam() : nullptr, TEXT("mCurrentTree"));
	TabAtOpen = Subsystem.IsValid() ? Subsystem->GetMamActiveTab() : INDEX_NONE;
	bScrollTop = true;
	SetVisibility(EVisibility::SelfHitTestInvisible); // only the window takes clicks, the MAM's list stays usable
	UE_LOG(LogPioneerToolkit, Display, TEXT("Hard drive shop: opened"));
}

void SPTHddShop::Close()
{
	if (!bOpen) return;
	bOpen = false;
	Armed = INDEX_NONE;
	SetVisibility(EVisibility::Collapsed);
	bClearPending = true; // cards and their icon brushes go in OnPreTick (Close can come from Tick)
}

void SPTHddShop::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	if (!bOpen) return;
	APTSubsystem* S = Subsystem.Get();
	UUserWidget* Mam = S ? S->GetHddShopMam() : nullptr;
	if (!Mam || !PTWidgetUtil::IsShown(Mam)) { Close(); return; }
	// another tree picked in the MAM's list: the player wants to see it
	if (UObject* Tree = HddReadProp(Mam, TEXT("mCurrentTree")); Tree && Tree != TreeAtOpen.Get()) { Close(); return; }
	// the other tab on top of the MAM (Hard Drive Library)
	if (const int32 Tab = S->GetMamActiveTab(); Tab != INDEX_NONE && TabAtOpen != INDEX_NONE && Tab != TabAtOpen) { Close(); return; }
	if (S->GetPurchasedRevision() != SeenRevision) bOffersDirty = true; // something unlocked (here, in the MAM or by the toolkit)

	// the MAM's tree area: right of its list, as high as the list
	FVector2D Pos = AreaPos, Size = AreaSize;
	FString Source;
	UWidget* TreeBox = Cast<UWidget>(HddReadProp(Mam, TEXT("mTreeScrollBox")));
	UWidget* List = Cast<UWidget>(HddReadProp(Mam, TEXT("mResearchListContainer")));
	FVector2D ListPos = FVector2D::ZeroVector, ListSize = FVector2D::ZeroVector;
	const bool bList = PTWidgetUtil::IsShown(List) && PTWidgetUtil::GetLocalRect(List, AllottedGeometry, ListPos, ListSize);
	if (PTWidgetUtil::IsShown(TreeBox) && PTWidgetUtil::GetLocalRect(TreeBox, AllottedGeometry, Pos, Size) && Size.X > 400.f && Size.Y > 300.f)
	{
		// remember where the tree area is next to the list: before a tree is picked it is not shown
		if (bList) { TreeOffset = Pos - ListPos; TreeSizeSeen = Size; bHaveTreeOffset = true; }
		Source = TEXT("tree area");
	}
	else if (bList && bHaveTreeOffset)
	{
		Pos = ListPos + TreeOffset;
		Size = TreeSizeSeen;
		Source = TEXT("tree area (remembered)");
	}
	else if (bList)
	{
		// first time, no tree picked yet: the tall column the list sits in gives top and bottom
		const FVector2D Screen = AllottedGeometry.GetLocalSize();
		FVector2D ColPos = ListPos, ColSize = ListSize;
		int32 Guard = 0;
		for (TSharedPtr<SWidget> It = List->GetCachedWidget(); It.IsValid() && Guard++ < 30; It = It->GetParentWidget())
		{
			if (It->Advanced_IsWindow()) break;
			FVector2D P = FVector2D::ZeroVector, Sz = FVector2D::ZeroVector;
			if (PTWidgetUtil::GetLocalRect(It, AllottedGeometry, P, Sz) && Sz.Y >= Screen.Y * 0.55f && Sz.X < Screen.X * 0.5f) { ColPos = P; ColSize = Sz; break; }
		}
		Pos = FVector2D(ColPos.X + ColSize.X + 14.f, ColPos.Y);
		Size = FVector2D((Screen.X - Pos.X) * 0.7f, ColSize.Y);
		Source = TEXT("beside the list");
	}
	else if (PTWidgetUtil::GetLocalRect(Mam, AllottedGeometry, Pos, Size))
	{
		Pos += Size * 0.1f;
		Size *= 0.8f;
		Source = TEXT("MAM window");
	}
	AreaSize = FVector2D(FMath::Max(Size.X, 720.f), FMath::Max(Size.Y, 420.f));
	AreaPos = Pos;
	const FString State = FString::Printf(TEXT("%s %.0f x %.0f at %.0f/%.0f"), *Source, AreaSize.X, AreaSize.Y, AreaPos.X, AreaPos.Y);
	if (State != LastAreaState)
	{
		LastAreaState = State;
		UE_LOG(LogPioneerToolkit, Display, TEXT("Hard drive shop: window %s"), *State);
	}
}

void SPTHddShop::OnPreTick(float DeltaTime)
{
	if (bClearPending && !bOpen)
	{
		bClearPending = false;
		if (CardBox.IsValid()) CardBox->ClearChildren();
		if (CategoryBox.IsValid()) CategoryBox->ClearChildren();
		Offers.Reset();
	}
	if (!bOpen) return;
	bClearPending = false;
	if (bOffersDirty)
	{
		bOffersDirty = false;
		BuildOffers();
		BuildCategoryList();
		bCardsDirty = true;
	}
	if (bCardsDirty)
	{
		bCardsDirty = false;
		SlotCards();
		// new category or search: from the top (a purchase keeps the place)
		if (bScrollTop && CardScroll.IsValid()) CardScroll->ScrollToStart();
		bScrollTop = false;
	}
}

void SPTHddShop::BuildOffers()
{
	APTSubsystem* S = Subsystem.Get();
	const FText SelectedName = Categories.IsValidIndex(SelectedCategory) ? Categories[SelectedCategory].Name : FText::GetEmpty();
	Offers.Reset();
	Categories.Reset();
	Categories.Add({ LOCTEXT("HddAll", "All"), 0 });
	if (!S) return;
	SeenRevision = S->GetPurchasedRevision();

	TMap<UClass*, int32> CategoryIndex;
	int32 OtherIndex = INDEX_NONE;
	int32 UpgradeIndex = INDEX_NONE;
	for (const FPTSchematicEntry& Entry : S->GetSchematicList())
	{
		if (Entry.Type != (uint8)ESchematicType::EST_Alternate || !Entry.Class || S->IsSchematicUnlocked(Entry.Class)) continue;
		FOffer& Offer = Offers.AddDefaulted_GetRef();
		Offer.Class = Entry.Class;
		Offer.Name = Entry.Name;
		Offer.Search = Entry.SearchText;
		Offer.bMissing = !UFGSchematic::AreSchematicDependenciesMet(Entry.Class, S);

		// the first recipe it unlocks: ingredients, products and machine
		TSubclassOf<UFGRecipe> Recipe;
		for (UFGUnlock* Unlock : UFGSchematic::GetUnlocks(Entry.Class))
		{
			const UFGUnlockRecipe* RecipeUnlock = Cast<UFGUnlockRecipe>(Unlock);
			if (!RecipeUnlock) continue;
			for (const TSubclassOf<UFGRecipe>& R : RecipeUnlock->GetRecipesToUnlock()) { if (R) { Recipe = R; break; } }
			if (Recipe) break;
		}
		UClass* Category = nullptr;
		if (Recipe)
		{
			const float Duration = FMath::Max(UFGRecipe::GetManufacturingDuration(Recipe), 0.01f);
			auto Add = [&Offer, Duration](const TArray<FItemAmount>& Amounts, TArray<FAmount>& Out)
			{
				for (const FItemAmount& Amount : Amounts)
				{
					if (!Amount.ItemClass) continue;
					const EResourceForm Form = UFGItemDescriptor::GetForm(Amount.ItemClass);
					const bool bFluid = Form == EResourceForm::RF_LIQUID || Form == EResourceForm::RF_GAS;
					FAmount& A = Out.AddDefaulted_GetRef();
					A.Brush = MakeShared<FSlateBrush>();
					A.Brush->SetResourceObject(UFGItemDescriptor::GetSmallIcon(Amount.ItemClass));
					A.Brush->ImageSize = FVector2D(30.f, 30.f);
					A.Rate = HddRateText(Amount.Amount * (bFluid ? 0.001f : 1.f) * 60.f / Duration);
					A.ItemName = UFGItemDescriptor::GetItemName(Amount.ItemClass);
					Offer.Search += TEXT(" ") + A.ItemName.ToString().ToLower();
				}
			};
			Add(UFGRecipe::GetIngredients(S, Recipe), Offer.In);
			const TArray<FItemAmount> Products = UFGRecipe::GetProducts(Recipe);
			Add(Products, Offer.Out);
			if (Products.Num() > 0 && Products[0].ItemClass) Category = UFGItemDescriptor::GetCategory(Products[0].ItemClass).Get();
			for (const TSubclassOf<UObject>& Producer : UFGRecipe::GetProducedIn(Recipe))
			{
				const FText Machine = HddMachineName(Producer.Get());
				if (!Machine.IsEmpty()) { Offer.Machine = Machine; break; }
			}
		}

		else
		{
			// no recipe: upgrades such as Inflated Pocket Dimension (inventory / hand slots)
			for (UFGUnlock* Unlock : UFGSchematic::GetUnlocks(Entry.Class))
			{
				if (const UFGUnlockInventorySlot* Slots = Cast<UFGUnlockInventorySlot>(Unlock))
				{
					Offer.Info = FText::Format(LOCTEXT("HddInvSlots", "+{0} inventory slots"), FText::AsNumber(Slots->GetNumInventorySlotsToUnlock()));
				}
				else if (const UFGUnlockArmEquipmentSlot* Arm = Cast<UFGUnlockArmEquipmentSlot>(Unlock))
				{
					Offer.Info = FText::Format(LOCTEXT("HddArmSlots", "+{0} hand slots"), FText::AsNumber(Arm->GetNumArmEquipmentSlotsToUnlock()));
				}
			}
			Offer.Icon = MakeShared<FSlateBrush>();
			Offer.Icon->SetResourceObject(Entry.Icon);
			Offer.Icon->ImageSize = FVector2D(40.f, 40.f);
		}

		// category: the game's item category of the main product (in the game's language); upgrades; else "Other"
		const FText CategoryName = Category ? UFGCategory::GetCategoryName(Category) : FText::GetEmpty();
		if (!Recipe && !Offer.Info.IsEmpty())
		{
			if (UpgradeIndex == INDEX_NONE) UpgradeIndex = Categories.Add({ LOCTEXT("HddUpgrades", "Upgrades"), 0 });
			Offer.Category = UpgradeIndex;
		}
		else if (Category && !CategoryName.IsEmpty())
		{
			if (const int32* Found = CategoryIndex.Find(Category)) Offer.Category = *Found;
			else Offer.Category = CategoryIndex.Add(Category, Categories.Add({ CategoryName, 0 }));
		}
		else
		{
			if (OtherIndex == INDEX_NONE) OtherIndex = Categories.Add({ LOCTEXT("HddOther", "Other"), 0 });
			Offer.Category = OtherIndex;
		}
		++Categories[Offer.Category].Count;
		++Categories[0].Count;
	}

	// categories A-Z after "All", "Other" last; the offers follow the new indices
	TArray<int32> Order;
	for (int32 i = 1; i < Categories.Num(); ++i) Order.Add(i);
	Order.Sort([this, OtherIndex](int32 A, int32 B)
	{
		if ((A == OtherIndex) != (B == OtherIndex)) return B == OtherIndex;
		return Categories[A].Name.CompareTo(Categories[B].Name) < 0;
	});
	TArray<FCategory> Sorted = { Categories[0] };
	TArray<int32> NewIndex;
	NewIndex.SetNumZeroed(Categories.Num());
	for (int32 Old : Order) { NewIndex[Old] = Sorted.Num(); Sorted.Add(Categories[Old]); }
	for (FOffer& Offer : Offers) Offer.Category = NewIndex[Offer.Category];
	Categories = MoveTemp(Sorted);
	// keep the picked category if it still exists
	SelectedCategory = 0;
	for (int32 i = 1; i < Categories.Num(); ++i) { if (Categories[i].Name.EqualTo(SelectedName)) SelectedCategory = i; }
	Offers.Sort([](const FOffer& A, const FOffer& B) { return A.Name.CompareTo(B.Name) < 0; });

	for (int32 i = 0; i < Offers.Num(); ++i) Offers[i].Card = MakeCard(i);
}

void SPTHddShop::BuildCategoryList()
{
	if (!CategoryBox.IsValid()) return;
	CategoryBox->ClearChildren();
	auto Accent = [this]() { const APTSubsystem* S = Subsystem.Get(); return S ? S->GetSettings().Accent : DefaultAccent; };
	for (int32 i = 0; i < Categories.Num(); ++i)
	{
		CategoryBox->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Row)
		[
			SNew(SButton)
			.ButtonStyle(&FlatButton())
			.ContentPadding(0.f)
			.OnClicked_Lambda([this, i]() { SelectedCategory = i; Armed = INDEX_NONE; bCardsDirty = true; bScrollTop = true; return FReply::Handled(); })
			[
				SNew(SBorder)
				.BorderImage(White())
				.BorderBackgroundColor_Lambda([this, i]() { return FSlateColor(SelectedCategory == i ? SidebarSelected : ControlBg); })
				.Padding(FMargin(10.f, 7.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(STextBlock).Font(Font(11, true)).Text(Categories[i].Name).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
						.ColorAndOpacity_Lambda([this, i, Accent]() { return FSlateColor(SelectedCategory == i ? Accent() : TextNormal); })
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
					[
						SNew(STextBlock).Font(Font(10)).ColorAndOpacity(FSlateColor(TextDim)).Text(FText::AsNumber(Categories[i].Count))
					]
				]
			]
		];
	}
}

void SPTHddShop::SlotCards()
{
	if (!CardBox.IsValid()) return;
	CardBox->ClearChildren();
	int32 Shown = 0;
	for (const FOffer& Offer : Offers)
	{
		if (SelectedCategory != 0 && Offer.Category != SelectedCategory) continue;
		if (!Filter.IsEmpty() && !Offer.Search.Contains(Filter)) continue;
		if (!Offer.Card.IsValid()) continue;
		CardBox->AddSlot()[Offer.Card.ToSharedRef()];
		++Shown;
	}
	if (Shown == 0)
	{
		CardBox->AddSlot()
		[
			SNew(STextBlock).Font(Font(11)).ColorAndOpacity(FSlateColor(TextDim))
			.Text(Offers.Num() == 0 ? LOCTEXT("HddAllOwned", "You have every alternate recipe.") : LOCTEXT("HddNoMatch", "No recipe matches the search."))
		];
	}
}

TSharedRef<SWidget> SPTHddShop::MakeAmounts(const TArray<FAmount>& Amounts)
{
	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	for (const FAmount& A : Amounts)
	{
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
		[
			SNew(SHorizontalBox)
			.ToolTipText(A.ItemName)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 3.f, 0.f)
			[
				SNew(SImage).Image(A.Brush.Get()).DesiredSizeOverride(FVector2D(30.f, 30.f))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(STextBlock).Font(Font(10)).ColorAndOpacity(FSlateColor(TextNormal)).Text(A.Rate)
			]
		];
	}
	return Row;
}

TSharedRef<SWidget> SPTHddShop::MakeCard(int32 Index)
{
	const FOffer& Offer = Offers[Index];
	TSharedRef<SVerticalBox> Body = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
		[
			SNew(STextBlock).Font(Font(12, true)).ColorAndOpacity(FSlateColor(TextTitle)).Text(Offer.Name).AutoWrapText(true)
		]
		;
	if (Offer.Icon.IsValid())
	{
		// upgrade: its icon and what it gives
		Body->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
			[
				SNew(SImage).Image(Offer.Icon.Get()).DesiredSizeOverride(FVector2D(40.f, 40.f))
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Font(Font(11)).ColorAndOpacity(FSlateColor(TextNormal)).Text(Offer.Info).AutoWrapText(true)
			]
		];
	}
	else
	{
		// ingredients -> products, per minute
		Body->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)
		[
			SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(0.f, 4.f))
			+ SWrapBox::Slot()[MakeAmounts(Offer.In)]
			+ SWrapBox::Slot().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
			[
				SNew(STextBlock).Font(Font(12, true)).ColorAndOpacity(FSlateColor(TextDim)).Text(FText::FromString(TEXT("→")))
			]
			+ SWrapBox::Slot()[MakeAmounts(Offer.Out)]
		];
	}
	if (!Offer.Machine.IsEmpty())
	{
		Body->AddSlot().AutoHeight()
		[
			SNew(STextBlock).Font(Font(10)).ColorAndOpacity(FSlateColor(TextDim))
			.Text(FText::Format(LOCTEXT("HddPerMin", "{0} · per minute"), Offer.Machine))
		];
	}
	if (Offer.bMissing)
	{
		Body->AddSlot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)
		[
			SNew(STextBlock).Font(Font(10)).ColorAndOpacity(FSlateColor(Warning)).Text(LOCTEXT("HddMissing", "Requirements not met yet"))
		];
	}
	Body->AddSlot().AutoHeight().HAlign(HAlign_Right).Padding(0.f, 8.f, 0.f, 0.f)
	[
		SNew(SBox).HeightOverride(30.f).MinDesiredWidth(150.f)
		[
			SNew(SButton)
			.ButtonStyle(&DarkButton())
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			.ContentPadding(FMargin(10.f, 0.f))
			.OnClicked(this, &SPTHddShop::OnBuy, Index)
			[
				SNew(STextBlock).Font(Font(11, true))
				.Text_Lambda([this, Index]() { return Armed == Index ? NSLOCTEXT("PioneerToolkit", "T_Sure_Click_again", "Sure? Click again") : LOCTEXT("HddBuy", "Buy · 1 hard drive"); })
				.ColorAndOpacity_Lambda([this, Index]()
				{
					if (Armed == Index) return FSlateColor(Warning);
					const APTSubsystem* S = Subsystem.Get();
					return FSlateColor(S ? S->GetSettings().Accent : DefaultAccent);
				})
			]
		]
	];

	return SNew(SBox).WidthOverride(HddCardWidth)
		[
			SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(GroupOutline)).Padding(1.f)
			[
				SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(GroupBg)).Padding(FMargin(12.f, 10.f))
				[
					Body
				]
			]
		];
}

FReply SPTHddShop::OnBuy(int32 Index)
{
	if (!Offers.IsValidIndex(Index)) return FReply::Handled();
	if (Armed != Index) { Armed = Index; return FReply::Handled(); }
	Armed = INDEX_NONE;
	if (APTSubsystem* S = Subsystem.Get())
	{
		Status = S->BuyWithHardDrive(Offers[Index].Class);
		StatusTime = FPlatformTime::Seconds();
		// bought: the purchased revision changes, the cards are built again before the next frame (OnPreTick)
	}
	return FReply::Handled();
}

#undef LOCTEXT_NAMESPACE
