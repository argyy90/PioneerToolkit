#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateTypes.h"
#include "Fonts/SlateFontInfo.h"

class UTexture2D;

/** Shared look of the toolkit (skeet-like dark theme). */
namespace PTStyle
{
	// colors (sRGB values converted to linear)
	FLinearColor Hex(uint8 R, uint8 G, uint8 B, uint8 A = 255);
	extern const FLinearColor WindowOutline;
	extern const FLinearColor WindowBg;
	extern const FLinearColor SidebarBg;
	extern const FLinearColor SidebarSelected;
	extern const FLinearColor ContentBg;
	extern const FLinearColor GroupOutline;
	extern const FLinearColor GroupBg;
	extern const FLinearColor ControlBg;
	extern const FLinearColor ControlOutline;
	extern const FLinearColor TextNormal;
	extern const FLinearColor TextDim;
	extern const FLinearColor TextTitle;
	/** between TextDim and TextNormal: window titles, close buttons, small labels */
	extern const FLinearColor TextMuted;
	/** labels on the HUD bars over the game world (a bit brighter than TextMuted, outlined font) */
	extern const FLinearColor HudLabel;

	// meaning colors, the same in every window
	extern const FLinearColor Danger;      // risk, delete, trash, invalid input
	extern const FLinearColor DangerDark;  // outline of rows that undo something (unresearch list)
	extern const FLinearColor Good;        // done, fill, better
	extern const FLinearColor Warning;     // "Sure?" buttons, key already used
	extern const FLinearColor FavoriteGold; // favorite stars
	extern const FLinearColor FicsitOrange;
	extern const FLinearColor HostOnly;     // multiplayer: options that only work for the host (purple)
	extern const FLinearColor DefaultAccent; // menu color before the player picks one

	/** spacing steps in px, used for the gaps between the parts of the menu */
	namespace Spacing
	{
		constexpr float Row = 2.f;      // rows of a side panel (check rows, color bars)
		constexpr float ListRow = 4.f;  // rows of the longer lists (teleports, favorites, fill / trash)
		constexpr float Block = 6.f;    // a note or button under a list, small blocks
		constexpr float Section = 8.f;  // title line to content, between control groups
		constexpr float Card = 12.f;    // between cards
	}

	/** font sizes of the menu. Small and Tiny are kept on purpose: long translations (de, ru, pl) must fit their slots. */
	namespace FontSize
	{
		constexpr int32 Tiny = 8;    // descriptions under a row name
		constexpr int32 Small = 9;   // notes, small buttons, values
		constexpr int32 Body = 10;   // normal text and card titles (bold)
		constexpr int32 Large = 11;  // close X of the panels, welcome line
		constexpr int32 Title = 12;  // window titles and the window close X
		constexpr int32 Display = 14; // big numbers (stopwatch, node purity)
	}

	/** Thin multicolor line on top of the toolkit windows (smooth gradient, blue -> purple -> pink -> orange -> green) */
	TSharedRef<class SWidget> MakeTopLine(float Height = 2.f);

	/** Plain white brush; tint it with SBorder::BorderBackgroundColor or SImage::ColorAndOpacity. */
	const FSlateBrush* White();
	/** Flat button style (no background) */
	const FButtonStyle& FlatButton();
	/** Dark button with outline */
	const FButtonStyle& DarkButton();
	/** Invisible slider (we draw the bar ourselves) */
	const FSliderStyle& InvisibleSlider();
	/** DarkButton without padding, for the small buttons in title lines */
	const FButtonStyle& TightButton();

	/** Round look of the menu layout "Ring": what is built while a scope with true is alive gets round buttons, switches
	    and cards from the functions here (DarkButton, TightButton, ControlFrame, SwitchBox, CardBox) */
	struct FRoundScope
	{
		explicit FRoundScope(bool bRound);
		~FRoundScope();
	private:
		bool bBefore;
	};
	/** outline / fill of a button or choice button; tint it like White() */
	const FSlateBrush* ControlFrame();
	/** outline / fill of an on/off switch; tint it like White() */
	const FSlateBrush* SwitchBox();
	/** outline / fill of a card; tint it like White() */
	const FSlateBrush* CardBox();

	FSlateFontInfo Font(int32 Size, bool bBold = false);
	FSlateFontInfo FontOutlined(int32 Size, bool bBold = true);

	/** "X" close button: muted, lights up on hover (side panels, windows) */
	TSharedRef<class SWidget> MakeCloseButton(TFunction<void()> OnClick, const FText& Tooltip, int32 Size = FontSize::Large);

	/** Icon from Resources/Icons/<Name>.png of the plugin */
	const FSlateBrush* Icon(const FString& Name);
	/** the same image as a texture (item icons) */
	UTexture2D* IconTexture(const FString& Name);
}
