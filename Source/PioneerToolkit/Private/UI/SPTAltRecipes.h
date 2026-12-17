#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Templates/SubclassOf.h"

class APTSubsystem;
class UFGSchematic;
class SWrapBox;
class SVerticalBox;
struct FSlateBrush;

/**
 * "Alternate recipes": own window above the toolkit menu, opened from the Research browser (which leaves the alternates out).
 * Categories (item category of the recipe's main product) on the left, recipe cards on the right, a click unlocks.
 * Cards are built once per opening (and after an unlock); category / search only put the kept cards back in the box,
 * always in FSlateApplication::OnPreTick, never in Tick or in the middle of a click.
 */
class SPTAltRecipes : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPTAltRecipes) {}
		SLATE_ARGUMENT(APTSubsystem*, Subsystem)
	SLATE_END_ARGS()

	virtual ~SPTAltRecipes() override;
	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

	void Open();
	void Close();
	bool IsOpen() const { return bOpen; }
	/** keyboard focus or mouse capture (scroll bar drag) is in this window: the menu must not take its input back */
	bool OwnsInput() const;

private:
	struct FAmount
	{
		TSharedPtr<FSlateBrush> Brush;
		FText Rate;
		FText ItemName;
	};
	struct FOffer
	{
		TSubclassOf<UFGSchematic> Class;
		FText Name;
		FText FullName;
		FString Search;
		int32 Category = 0;
		TArray<FAmount> In;
		TArray<FAmount> Out;
		FText Machine;
		/** upgrades without a recipe (inventory / hand slots): their icon and what they give */
		TSharedPtr<FSlateBrush> Icon;
		/** big picture of the main product (or the upgrade's icon), the card's eye-catcher like in the game's recipe view */
		TSharedPtr<FSlateBrush> Hero;
		FText HeroName;
		FText HeroRate;
		FText Info;
		TSharedPtr<SWidget> Card;
	};
	struct FCategory
	{
		FText Name;
		int32 Count = 0;
	};

	void OnPreTick(float DeltaTime);
	void BuildOffers();
	void BuildCategoryList();
	void SlotCards();
	TSharedRef<SWidget> MakeCard(int32 Index);
	TSharedRef<SWidget> MakeAmounts(const TArray<FAmount>& Amounts, float IconSize, int32 FontSize, float Gap);
	FReply OnUnlock(int32 Index);
	FReply OnUnresearch(int32 Index);

	TWeakObjectPtr<APTSubsystem> Subsystem;
	bool bOpen = false;
	bool bOffersDirty = false;
	bool bCardsDirty = false;
	bool bClearPending = false;
	FDelegateHandle PreTickHandle;

	TArray<FOffer> Offers;
	TArray<FCategory> Categories;
	int32 SelectedCategory = 0;
	FString Filter;
	int32 NumOwned = 0;
	int32 NumTotal = 0;
	/** "Unlock all": first click arms, second unlocks */
	bool bUnlockAllArmed = false;
	/** false = locked recipes (unlock), true = learned ones (unresearch) */
	bool bLearnedTab = false;
	/** card whose "Unresearch" was clicked once */
	int32 ArmedUnresearch = INDEX_NONE;
	TSharedRef<SWidget> MakeTabButton(bool bLearned);
	int32 SeenRevision = -1;
	FText Status;
	double StatusTime = -100.0;

	TSharedPtr<SWrapBox> CardBox;
	TSharedPtr<class SScrollBox> CardScroll;
	TSharedPtr<class SEditableTextBox> SearchBox;
	TWeakPtr<class SBox> SearchClear;
	bool bScrollTop = false;
	TSharedPtr<SVerticalBox> CategoryBox;

	/** where the window is drawn: centered over the screen */
	FVector2D AreaPos = FVector2D(200.f, 150.f);
	FVector2D AreaSize = FVector2D(1100.f, 700.f);
};
