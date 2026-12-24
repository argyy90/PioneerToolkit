#include "UI/SPTAltRecipes.h"
#include "UI/PTTheme.h"

#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SCanvas.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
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

#define LOCTEXT_NAMESPACE "PioneerToolkit"

using namespace PTStyle;

namespace
{
	constexpr float AltCardWidth = 300.f;
	constexpr float AltCategoryWidth = 210.f;

	/** display name of a machine class (mDisplayName of the buildable's defaults) */
	FText AltMachineName(UClass* Class)
	{
		if (!Class || !Class->IsChildOf(AFGBuildable::StaticClass())) return FText::GetEmpty();
		const FTextProperty* Prop = FindFProperty<FTextProperty>(Class, TEXT("mDisplayName"));
		return Prop ? Prop->GetPropertyValue_InContainer(Class->GetDefaultObject()) : FText::GetEmpty();
	}

	FText AltRateText(float PerMinute)
	{
		FNumberFormattingOptions Options;
		Options.MinimumFractionalDigits = 0;
		Options.MaximumFractionalDigits = 2;
		return FText::AsNumber(PerMinute, &Options);
	}
}

SPTAltRecipes::~SPTAltRecipes()
{
	if (PreTickHandle.IsValid() && FSlateApplication::IsInitialized()) FSlateApplication::Get().OnPreTick().Remove(PreTickHandle);
}

void SPTAltRecipes::Construct(const FArguments& InArgs)
{
	Subsystem = InArgs._Subsystem;
	SetVisibility(EVisibility::Collapsed);
	if (FSlateApplication::IsInitialized()) PreTickHandle = FSlateApplication::Get().OnPreTick().AddSP(this, &SPTAltRecipes::OnPreTick);

	auto Accent = [this]() { const APTSubsystem* S = Subsystem.Get(); return FSlateColor(PTTheme::Readable(S ? S->GetSettings().Accent : DefaultAccent)); };

	// search box (same look as the menu's: room for the X on the left)
	FMargin SearchPadding = FCoreStyle::Get().GetWidgetStyle<FEditableTextBoxStyle>("NormalEditableTextBox").Padding;
	SearchPadding.Left += 18.f;
	SAssignNew(SearchBox, SEditableTextBox).Style(&TextBoxStyle())
		.HintText(LOCTEXT("SearchAlt", "Search recipe, product or ingredient"))
		.Font(Font(11))
		.Padding(SearchPadding)
		.BackgroundColor(FSlateColor(ControlBg))
		.ForegroundColor(FSlateColor(TextTitle))
		.OnTextChanged_Lambda([this](const FText& T)
		{
			Filter = T.ToString().TrimStartAndEnd().ToLower();
			bCardsDirty = true;
			bScrollTop = true;
			if (const TSharedPtr<SBox> Clear = SearchClear.Pin()) Clear->SetVisibility(T.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible);
		});

	// X to clear the search, shown only while there is something to clear (set on change, no per-frame binding)
	TSharedRef<SBox> ClearSlot = SNew(SBox).Visibility(EVisibility::Collapsed);
	ClearSlot->SetContent(MakeCloseButton([this]() { if (SearchBox.IsValid()) SearchBox->SetText(FText::GetEmpty()); }, LOCTEXT("ClearSearch", "Clear search"), FontSize::Body));
	SearchClear = ClearSlot;

	SAssignNew(CategoryBox, SVerticalBox);
	SAssignNew(CardBox, SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(Spacing::Card, Spacing::Card));

	TSharedRef<SWidget> Window =
		SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(WindowOutline)).Padding(1.f)
		// clicks on the window stay here (not on the menu below)
		.OnMouseButtonDown_Lambda([](const FGeometry&, const FPointerEvent&) { return FReply::Handled(); })
		[
			SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(ContentBg)).Padding(0.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[MakeTopLine()]
				// title line: name, how many unlocked, status, unlock all / lock all, search, close
				+ SVerticalBox::Slot().AutoHeight().Padding(16.f, 10.f, 12.f, 10.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 14.f, 0.f)
					[
						SNew(STextBlock).Font(Font(14, true)).ColorAndOpacity(FSlateColor(TextTitle)).Text(NSLOCTEXT("PioneerToolkit", "T_Alternate_recipes", "Alternate recipes"))
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 14.f, 0.f)
					[
						SNew(STextBlock).Font(Font(12, true)).ColorAndOpacity_Lambda(Accent)
						.Text_Lambda([this]() { return FText::Format(LOCTEXT("AltUnlockedCount", "{0} of {1} unlocked"), FText::AsNumber(NumOwned), FText::AsNumber(NumTotal)); })
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
					[
						SNew(STextBlock).Font(Font(11)).ColorAndOpacity(FSlateColor(TextNormal)).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
						.Text_Lambda([this]() { return FPlatformTime::Seconds() - StatusTime < 6.0 ? Status : FText::GetEmpty(); })
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
					[
						SNew(SBox).HeightOverride(28.f).MinDesiredWidth(140.f)
						[
							SNew(SButton)
							.ButtonStyle(&DarkButton())
							.IsFocusable(false)
							.HAlign(HAlign_Center)
							.VAlign(VAlign_Center)
							.ContentPadding(FMargin(10.f, 0.f))
							.OnClicked_Lambda([this]()
							{
								if (!bUnlockAllArmed) { bUnlockAllArmed = true; return FReply::Handled(); }
								bUnlockAllArmed = false;
								if (APTSubsystem* S = Subsystem.Get())
								{
									if (!bLearnedTab) Status = S->UnlockAllAlternates();
									else
									{
										// "Lock all": every learned alternate recipe back (the cards of this tab)
										int32 Done = 0;
										for (const FOffer& Offer : Offers) { if (Offer.Class) { S->UnresearchSchematic(Offer.Class); ++Done; } }
										Status = FText::Format(LOCTEXT("AltLockedAll", "Locked again: {0}"), FText::AsNumber(Done));
									}
									StatusTime = FPlatformTime::Seconds();
								}
								return FReply::Handled();
							})
							[
								SNew(STextBlock).Font(Font(11, true))
								.Text_Lambda([this]() { return bUnlockAllArmed ? NSLOCTEXT("PioneerToolkit", "T_Sure_Click_again", "Sure? Click again") : bLearnedTab ? LOCTEXT("AltLockAll", "Lock all") : LOCTEXT("AltUnlockAll", "Unlock all"); })
								.ColorAndOpacity_Lambda([this]() { return FSlateColor(bUnlockAllArmed ? Warning : TextNormal); })
							]
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
					[
						SNew(SBox).WidthOverride(300.f)
						[
							SNew(SOverlay)
							+ SOverlay::Slot()[SearchBox.ToSharedRef()]
							+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(2.f, 0.f, 0.f, 0.f)[ClearSlot]
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						MakeCloseButton([this]() { if (APTSubsystem* S = Subsystem.Get()) S->CloseAltRecipes(); else Close(); }, LOCTEXT("AltClose", "Close"), FontSize::Title)
					]
				]
				// categories | cards
				+ SVerticalBox::Slot().FillHeight(1.f).Padding(12.f, 0.f, 12.f, 12.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 12.f, 0.f)
					[
						SNew(SBox).WidthOverride(AltCategoryWidth)
						[
							SNew(SVerticalBox)
							// locked | learned
							+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 3.f, 0.f)[MakeTabButton(false)]
								+ SHorizontalBox::Slot().FillWidth(1.f).Padding(3.f, 0.f, 0.f, 0.f)[MakeTabButton(true)]
							]
							+ SVerticalBox::Slot().FillHeight(1.f)
							[
								SNew(SScrollBox).ScrollBarThickness(FVector2D(4.f, 4.f))
								+ SScrollBox::Slot()[CategoryBox.ToSharedRef()]
							]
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

void SPTAltRecipes::Open()
{
	bOpen = true;
	bOffersDirty = true;
	bUnlockAllArmed = false;
	bScrollTop = true;
	SetVisibility(EVisibility::SelfHitTestInvisible); // only the window takes clicks
	UE_LOG(LogPioneerToolkit, Display, TEXT("Alternate recipes: opened"));
}

bool SPTAltRecipes::OwnsInput() const
{
	if (!bOpen || !FSlateApplication::IsInitialized()) return false;
	if (HasAnyUserFocusOrFocusedDescendants()) return true;
	const TSharedPtr<FSlateUser> User = FSlateApplication::Get().GetCursorUser();
	int32 Guard = 0;
	for (TSharedPtr<SWidget> W = User.IsValid() ? User->GetCursorCaptor() : nullptr; W.IsValid() && Guard++ < 64; W = W->GetParentWidget())
	{
		if (W.Get() == this) return true;
	}
	return false;
}

void SPTAltRecipes::Close()
{
	if (!bOpen) return;
	bOpen = false;
	SetVisibility(EVisibility::Collapsed);
	bClearPending = true; // cards and their icon brushes go in OnPreTick (Close can come from Tick)
}

void SPTAltRecipes::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	if (!bOpen) return;
	APTSubsystem* S = Subsystem.Get();
	if (!S || !S->IsMenuOpen()) { Close(); return; } // closes with the toolkit menu
	if (S->GetPurchasedRevision() != SeenRevision) bOffersDirty = true; // something unlocked (here, in the menu or in the game)

	// centered over the screen, a bit bigger than the menu
	const FVector2D Screen = AllottedGeometry.GetLocalSize();
	AreaSize = FVector2D(FMath::Min(1240.f, Screen.X * 0.9f), FMath::Min(800.f, Screen.Y * 0.88f));
	AreaPos = FVector2D(FMath::RoundToFloat((Screen.X - AreaSize.X) * 0.5f), FMath::RoundToFloat((Screen.Y - AreaSize.Y) * 0.5f));
}

void SPTAltRecipes::OnPreTick(float DeltaTime)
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
		// new tab, category or search: from the top (an unlock keeps the place)
		if (bScrollTop && CardScroll.IsValid()) CardScroll->ScrollToStart();
		bScrollTop = false;
	}
}

void SPTAltRecipes::BuildOffers()
{
	APTSubsystem* S = Subsystem.Get();
	const FText SelectedName = Categories.IsValidIndex(SelectedCategory) ? Categories[SelectedCategory].Name : FText::GetEmpty();
	Offers.Reset();
	Categories.Reset();
	Categories.Add({ LOCTEXT("AltAll", "All"), 0 });
	NumOwned = NumTotal = 0;
	if (!S) return;
	SeenRevision = S->GetPurchasedRevision();

	TMap<UClass*, int32> CategoryIndex;
	int32 OtherIndex = INDEX_NONE;
	int32 UpgradeIndex = INDEX_NONE;
	for (const FPTSchematicEntry& Entry : S->GetSchematicList())
	{
		if (Entry.Type != (uint8)ESchematicType::EST_Alternate || !Entry.Class) continue;
		++NumTotal;
		const bool bOwned = S->IsSchematicUnlocked(Entry.Class);
		if (bOwned) ++NumOwned;
		if (bOwned != bLearnedTab) continue;
		FOffer& Offer = Offers.AddDefaulted_GetRef();
		Offer.Class = Entry.Class;
		// "Alternate: Silicon High-Speed Connector" -> "Alt: Silicon High-Speed Connector" (one line on the card)
		{
			const FString Full = Entry.Name.ToString();
			int32 Colon = INDEX_NONE;
			Offer.Name = Full.FindChar(TEXT(':'), Colon) && Colon > 0 && Colon <= 24
				? FText::FromString(TEXT("Alt:") + Full.Mid(Colon + 1))
				: Entry.Name;
			Offer.FullName = Entry.Name;
		}
		Offer.Search = Entry.SearchText;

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
					A.Brush->ImageSize = FVector2D(22.f, 22.f);
					A.Rate = AltRateText(Amount.Amount * (bFluid ? 0.001f : 1.f) * 60.f / Duration);
					A.ItemName = UFGItemDescriptor::GetItemName(Amount.ItemClass);
					Offer.Search += TEXT(" ") + A.ItemName.ToString().ToLower();
				}
			};
			Add(UFGRecipe::GetIngredients(S, Recipe), Offer.In);
			const TArray<FItemAmount> Products = UFGRecipe::GetProducts(Recipe);
			Add(Products, Offer.Out);
			if (Products.Num() > 0 && Products[0].ItemClass)
			{
				Category = UFGItemDescriptor::GetCategory(Products[0].ItemClass).Get();
				Offer.Hero = MakeShared<FSlateBrush>();
				Offer.Hero->SetResourceObject(UFGItemDescriptor::GetBigIcon(Products[0].ItemClass));
				Offer.Hero->ImageSize = FVector2D(96.f, 96.f);
				if (Offer.Out.Num() > 0) { Offer.HeroName = Offer.Out[0].ItemName; Offer.HeroRate = Offer.Out[0].Rate; }
			}
			for (const TSubclassOf<UObject>& Producer : UFGRecipe::GetProducedIn(Recipe))
			{
				const FText Machine = AltMachineName(Producer.Get());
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
					Offer.Info = FText::Format(LOCTEXT("AltInvSlots", "+{0} inventory slots"), FText::AsNumber(Slots->GetNumInventorySlotsToUnlock()));
				}
				else if (const UFGUnlockArmEquipmentSlot* Arm = Cast<UFGUnlockArmEquipmentSlot>(Unlock))
				{
					Offer.Info = FText::Format(LOCTEXT("AltArmSlots", "+{0} hand slots"), FText::AsNumber(Arm->GetNumArmEquipmentSlotsToUnlock()));
				}
			}
			Offer.Hero = MakeShared<FSlateBrush>();
			Offer.Hero->SetResourceObject(Entry.Icon);
			Offer.Hero->ImageSize = FVector2D(96.f, 96.f);
			Offer.HeroName = Offer.Info;
		}

		// category: the game's item category of the main product (in the game's language); upgrades; else "Other"
		const FText CategoryName = Category ? UFGCategory::GetCategoryName(Category) : FText::GetEmpty();
		if (!Recipe && !Offer.Info.IsEmpty())
		{
			if (UpgradeIndex == INDEX_NONE) UpgradeIndex = Categories.Add({ LOCTEXT("AltUpgrades", "Upgrades"), 0 });
			Offer.Category = UpgradeIndex;
		}
		else if (Category && !CategoryName.IsEmpty())
		{
			if (const int32* Found = CategoryIndex.Find(Category)) Offer.Category = *Found;
			else Offer.Category = CategoryIndex.Add(Category, Categories.Add({ CategoryName, 0 }));
		}
		else
		{
			if (OtherIndex == INDEX_NONE) OtherIndex = Categories.Add({ LOCTEXT("AltOther", "Other"), 0 });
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

void SPTAltRecipes::BuildCategoryList()
{
	if (!CategoryBox.IsValid()) return;
	CategoryBox->ClearChildren();
	auto Accent = [this]() { const APTSubsystem* S = Subsystem.Get(); return PTTheme::Readable(S ? S->GetSettings().Accent : DefaultAccent); };
	for (int32 i = 0; i < Categories.Num(); ++i)
	{
		CategoryBox->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, Spacing::Row)
		[
			SNew(SButton)
			.ButtonStyle(&FlatButton())
			.IsFocusable(false)
			.ContentPadding(0.f)
			.OnClicked_Lambda([this, i]() { SelectedCategory = i; bCardsDirty = true; bScrollTop = true; return FReply::Handled(); })
			[
				SNew(SBorder)
				.BorderImage(RowBox())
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

void SPTAltRecipes::SlotCards()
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
			.Text(Offers.Num() > 0 ? LOCTEXT("AltNoMatch", "No recipe matches the search.") : bLearnedTab ? LOCTEXT("AltNoneLearned", "No alternate recipe learned yet.") : LOCTEXT("AltAllOwned", "You have every alternate recipe."))
		];
	}
}

TSharedRef<SWidget> SPTAltRecipes::MakeAmounts(const TArray<FAmount>& Amounts, float IconSize, int32 FontSize, float Gap)
{
	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	for (const FAmount& A : Amounts)
	{
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, Gap, 0.f)
		[
			SNew(SHorizontalBox)
			.ToolTipText(A.ItemName)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 2.f, 0.f)
			[
				SNew(SImage).Image(A.Brush.Get()).DesiredSizeOverride(FVector2D(IconSize, IconSize))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(STextBlock).Font(Font(FontSize)).ColorAndOpacity(FSlateColor(TextNormal)).Text(A.Rate)
			]
		];
	}
	return Row;
}

TSharedRef<SWidget> SPTAltRecipes::MakeCard(int32 Index)
{
	const FOffer& Offer = Offers[Index];
	TSharedRef<SVerticalBox> Body = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
		[
			SNew(STextBlock).Font(Font(12, true)).ColorAndOpacity(FSlateColor(TextTitle)).Text(Offer.Name).ToolTipText(Offer.FullName).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
		];

	// the main product big, like the game's own recipe view: picture, name, how much per minute
	if (Offer.Hero.IsValid())
	{
		TSharedRef<SVerticalBox> Hero = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[
				SNew(SImage).Image(Offer.Hero.Get()).DesiredSizeOverride(FVector2D(96.f, 96.f))
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 6.f, 0.f, 0.f)
			[
				SNew(STextBlock).Font(Font(11, true)).ColorAndOpacity(FSlateColor(TextNormal)).Text(Offer.HeroName).Justification(ETextJustify::Center).AutoWrapText(true)
			];
		if (!Offer.HeroRate.IsEmpty())
		{
			Hero->AddSlot().AutoHeight().HAlign(HAlign_Center)
			[
				SNew(STextBlock).Font(Font(10, true))
				.ColorAndOpacity_Lambda([this]() { const APTSubsystem* S = Subsystem.Get(); return FSlateColor(PTTheme::Readable(S ? S->GetSettings().Accent : DefaultAccent)); })
				.Text(FText::Format(LOCTEXT("AltPerMin", "{0} per minute"), Offer.HeroRate))
			];
		}
		if (Offer.Out.Num() > 1)
		{
			// byproducts, small
			TArray<FAmount> Byproducts(Offer.Out.GetData() + 1, Offer.Out.Num() - 1);
			Hero->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 4.f, 0.f, 0.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
				[
					SNew(STextBlock).Font(Font(9)).ColorAndOpacity(FSlateColor(TextDim)).Text(LOCTEXT("AltByproduct", "Byproduct"))
				]
				+ SHorizontalBox::Slot().AutoWidth()[MakeAmounts(Byproducts, 20.f, 9, 6.f)]
			];
		}
		Body->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
		[
			SNew(SBorder).BorderImage(RowBox()).BorderBackgroundColor(FSlateColor(ControlBg)).Padding(FMargin(8.f, 10.f))
			[
				SNew(SBox).HeightOverride(170.f).VAlign(VAlign_Center)[Hero]
			]
		];
	}

	// ingredients per minute, small in one line (the products are in the big area above)
	if (Offer.In.Num() > 0)
	{
		Body->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)
		[
			MakeAmounts(Offer.In, 22.f, 9, 7.f)
		];
	}
	if (!Offer.Machine.IsEmpty())
	{
		Body->AddSlot().AutoHeight()
		[
			SNew(STextBlock).Font(Font(10)).ColorAndOpacity(FSlateColor(TextDim))
			.Text(FText::Format(LOCTEXT("AltMachinePerMin", "{0} · per minute"), Offer.Machine))
		];
	}
	Body->AddSlot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)
	[
		SNew(SBox).HeightOverride(32.f)
		[
			SNew(SButton)
			.ButtonStyle(&DarkButton())
			.IsFocusable(false)
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			.OnClicked_Lambda([this, Index]() { return bLearnedTab ? OnUnresearch(Index) : OnUnlock(Index); })
			[
				SNew(STextBlock).Font(Font(11, true))
				.Text_Lambda([this]()
				{
					if (!bLearnedTab) return LOCTEXT("AltUnlock", "Unlock");
					return LOCTEXT("AltUnresearch", "Unresearch");
				})
				.ColorAndOpacity_Lambda([this]()
				{
					if (bLearnedTab) return FSlateColor(Danger);
					const APTSubsystem* S = Subsystem.Get();
					return FSlateColor(PTTheme::Readable(S ? S->GetSettings().Accent : DefaultAccent));
				})
			]
		]
	];

	return SNew(SBox).WidthOverride(AltCardWidth)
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

FReply SPTAltRecipes::OnUnresearch(int32 Index)
{
	if (!Offers.IsValidIndex(Index)) return FReply::Handled();
	if (APTSubsystem* S = Subsystem.Get())
	{
		Status = S->UnresearchSchematic(Offers[Index].Class);
		StatusTime = FPlatformTime::Seconds();
	}
	return FReply::Handled();
}

TSharedRef<SWidget> SPTAltRecipes::MakeTabButton(bool bLearned)
{
	return SNew(SBox).HeightOverride(30.f)
		[
			SNew(SButton)
			.ButtonStyle(&FlatButton())
			.IsFocusable(false)
			.ContentPadding(0.f)
			.OnClicked_Lambda([this, bLearned]()
			{
				if (bLearnedTab != bLearned)
				{
					bLearnedTab = bLearned;
					bUnlockAllArmed = false;
					bOffersDirty = true; // other recipes, other categories (built in OnPreTick)
					bScrollTop = true;
				}
				return FReply::Handled();
			})
			[
				SNew(SBorder)
				.BorderImage(RowBox())
				.BorderBackgroundColor_Lambda([this, bLearned]() { return FSlateColor(bLearnedTab == bLearned ? SidebarSelected : ControlBg); })
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock).Font(Font(11, true))
					.Text_Lambda([this, bLearned]()
					{
						return bLearned
							? FText::Format(LOCTEXT("AltTabLearned", "Learned ({0})"), FText::AsNumber(NumOwned))
							: FText::Format(LOCTEXT("AltTabLocked", "Locked ({0})"), FText::AsNumber(NumTotal - NumOwned));
					})
					.ColorAndOpacity_Lambda([this, bLearned]()
					{
						if (bLearnedTab != bLearned) return FSlateColor(TextNormal);
						const APTSubsystem* S = Subsystem.Get();
						return FSlateColor(PTTheme::Readable(S ? S->GetSettings().Accent : DefaultAccent));
					})
				]
			]
		];
}

FReply SPTAltRecipes::OnUnlock(int32 Index)
{
	if (!Offers.IsValidIndex(Index)) return FReply::Handled();
	if (APTSubsystem* S = Subsystem.Get())
	{
		Status = S->UnlockSchematic(Offers[Index].Class);
		StatusTime = FPlatformTime::Seconds();
		// unlocked: the purchased revision changes, the cards are built again before the next frame (OnPreTick)
	}
	return FReply::Handled();
}

#undef LOCTEXT_NAMESPACE
