#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class APTSubsystem;
class UUserWidget;
class UWidget;

/**
 * Floating "unlock / unresearch" buttons drawn on top of the game UI, next to the MAM node info and the HUB window.
 * Positions follow the game widgets every frame.
 */
class SPTGameButtons : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPTGameButtons) {}
		SLATE_ARGUMENT(APTSubsystem*, Subsystem)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

private:
	struct FTarget
	{
		TWeakObjectPtr<UUserWidget> GameWidget;
		FVector2D Position = FVector2D::ZeroVector;
		FVector2D Size = FVector2D(320.f, 40.f);
		bool bVisible = false;
	};

	TSharedRef<SWidget> MakeButton(int32 Kind);
	/** build menu, Blueprints tab: "Load new blueprints" right of the last tab (works with any number of tabs) */
	TSharedRef<SWidget> MakeBlueprintButton();
	void TickBlueprintButton(const FGeometry& AllottedGeometry);
	UClass* GetSchematic(int32 Kind) const;
	bool IsUnlocked(int32 Kind) const;
	FReply OnClicked(int32 Kind);

	TWeakObjectPtr<APTSubsystem> Subsystem;
	FTarget Targets[2];
	FTarget BlueprintTarget;
	FText BlueprintResult;
	double BlueprintResultTime = -100.0;
	FString LastBlueprintState;
	/** MAM: "Unlock research tree" in the top left corner of the tree area while the shown tree is locked */
	TSharedRef<SWidget> MakeTreeButton();
	void TickTreeButton(const FGeometry& AllottedGeometry);
	FTarget TreeTarget;
	TWeakObjectPtr<UClass> TreeShown;
	FText TreeResult;
	double TreeResultTime = -100.0;
	FString LastTreeState;
	FText LastResult;
	/** Position of the HUB button relative to the HUB window, taken from the "Select Milestone" tab */
	FVector2D HubOffset = FVector2D::ZeroVector;
	FVector2D HubSize = FVector2D(330.f, 46.f);
	bool bHaveHubOffset = false;
	double LastResultTime = -100.0;
};
