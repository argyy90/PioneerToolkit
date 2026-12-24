#pragma once

// The parts the menu is put together from. The pages and side panels only hand in their parts (SPTMenu::AddCard, AddSidePanel);
// where a part stands on screen is decided in one place (SPTMenu::ArrangePage, MakeSidePanelLayer).
#include "CoreMinimal.h"
#include "Widgets/SWidget.h"

/** the whole menu in another shape (setting menuLayout, saved as a number: do not change the order) */
enum class EPTMenuLayout : uint8
{
	Window, // the window in the middle of the screen
	Ring,   // pages on a ring, their cards left and right of it (SPTMenu_Ring.cpp)
	Edge    // a bar along the left or right edge of the screen (SPTMenu_Edge.cpp)
};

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

/** one page button (sidebar, ring, edge bar) */
struct FPTMenuTab
{
	int32 Page = 0;
	FString Icon;
};
