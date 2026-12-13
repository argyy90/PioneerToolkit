#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class APTSubsystem;

/** Always-on overlay: fly indicator (left, middle) and FPS counter (top right). */
class SPTHud : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPTHud) {}
		SLATE_ARGUMENT(APTSubsystem*, Subsystem)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

private:
	TSharedRef<SWidget> MakeTimeItem(const FText& Label, TFunction<FText()> Value);
public:

private:
	TWeakObjectPtr<APTSubsystem> Subsystem;
};
