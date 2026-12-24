#pragma once

// The parts the menu is put together from. The pages and side panels only hand in their parts (SPTMenu::AddCard, AddSidePanel);
// where a part stands on screen is decided in one place (SPTMenu::ArrangePage, MakeSidePanelLayer).
#include "CoreMinimal.h"
#include "Widgets/SWidget.h"

/** where a card stands within its band of a page */
enum class EPTCardPlace : uint8 { Left, Right, Wide };

/** one card of a menu page */
struct FPTMenuCard
{
	int32 Page = -1;
	FName Id;
	EPTCardPlace Place = EPTCardPlace::Left;
	/** a page is one or more bands from top to bottom; the two columns of a band start at the same height */
	int32 Band = 0;
	TSharedPtr<SWidget> Widget;
};

/** one side panel; only one is open at a time (SPTMenu::CloseSidePanels) */
struct FPTMenuPanel
{
	FName Id;
	TFunction<bool()> IsOpen;
	TSharedPtr<SWidget> Widget;
	/** as tall as the window, otherwise only as tall as its content */
	bool bFullHeight = true;
};
