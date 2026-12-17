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
 * Hard drive shop: own window over the MAM's tree area, opened by our entry in the MAM's list (PTHardDriveShop.cpp).
 * Categories (item category of the recipe's main product) on the left, recipe cards on the right.
 * Cards are built once per opening (and after a purchase); category / search only put the kept cards back in the box,
 * always in FSlateApplication::OnPreTick, never in Tick or in the middle of a click.
 */
class SPTHddShop : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPTHddShop) {}
		SLATE_ARGUMENT(APTSubsystem*, Subsystem)
	SLATE_END_ARGS()

	virtual ~SPTHddShop() override;
	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

	void Open();
	void Close();
	bool IsOpen() const { return bOpen; }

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
		FString Search;
		int32 Category = 0;
		TArray<FAmount> In;
		TArray<FAmount> Out;
		FText Machine;
		/** upgrades without a recipe (inventory / hand slots): their icon and what they give */
		TSharedPtr<FSlateBrush> Icon;
		FText Info;
		bool bMissing = false;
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
	TSharedRef<SWidget> MakeAmounts(const TArray<FAmount>& Amounts);
	FReply OnBuy(int32 Index);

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
	int32 Armed = INDEX_NONE;
	int32 SeenRevision = -1;
	FText Status;
	double StatusTime = -100.0;

	TSharedPtr<SWrapBox> CardBox;
	TSharedPtr<class SScrollBox> CardScroll;
	TSharedPtr<class SEditableTextBox> SearchBox;
	TWeakPtr<class SBox> SearchClear;
	bool bScrollTop = false;
	int32 TabAtOpen = INDEX_NONE;
	/** the tree area relative to the MAM's list, remembered once seen (before a tree is picked it is not shown) */
	FVector2D TreeOffset = FVector2D::ZeroVector;
	FVector2D TreeSizeSeen = FVector2D::ZeroVector;
	bool bHaveTreeOffset = false;
	TSharedPtr<SVerticalBox> CategoryBox;

	/** where the window is drawn: the MAM's tree area */
	FVector2D AreaPos = FVector2D(200.f, 150.f);
	FVector2D AreaSize = FVector2D(1100.f, 700.f);
	FString LastAreaState;
	/** the tree the MAM showed when the shop opened: another tree picked in the list closes the shop */
	TWeakObjectPtr<UObject> TreeAtOpen;
};
