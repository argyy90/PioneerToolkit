#pragma once

// Look of the menu (setting menuTheme): colors, corners and buttons of PTStyle, plus the artwork a theme adds to the
// cards, the ring and the side bar. "Default" is the look without any artwork. The menu color stays the player's own.
// Only the menu and the toolkit windows change; the bars on the HUD and the parts inside the game's windows keep the
// default look (PTStyle::Fixed).
#include "CoreMinimal.h"
#include "Styling/SlateBrush.h"
#include "Styling/SlateTypes.h"

namespace PTTheme
{
	/** saved as a number (menuTheme): do not change the order */
	enum class EId : uint8
	{
		Default,
		Workshop,
		Blueprint,
		Uranium,
		DayShift,
		BlueRose,
		Num
	};

	/** sets the colors of PTStyle; the menu has to be built again afterwards */
	void Apply(int32 Id);
	EId Current();
	inline bool Active() { return Current() != EId::Default; }

	/** menu color a theme starts with */
	FLinearColor StartAccent(int32 Id);
	/** a color (the menu color, a purity), made lighter (day shift: darker) until it can be read on every surface of the
	    theme. Default: unchanged */
	FLinearColor Readable(const FLinearColor& Raw);
	/** the menu color on the dark HUD boxes: the dark orange of the bright theme gets lighter there, all others stay */
	FLinearColor OnDark(const FLinearColor& Raw);
	/** text on a surface in the menu color: white or nearly black, whatever reads better */
	FLinearColor Ink(const FLinearColor& Accent);
	/** the same for the places that are always white in the default look */
	FLinearColor OnAccent(const FLinearColor& Accent);

	/** text and icons of the page buttons (sidebar, rail of the side bar); bOnAccent: the rail is painted in the menu color */
	FLinearColor RailText(const FLinearColor& Accent, bool bLit, bool bOnAccent);
	FLinearColor RailSelected(const FLinearColor& Accent);

	const FButtonStyle& Button(bool bTight);
	const FSlateBrush* ControlFrame();
	const FSlateBrush* CardBox();
	const FSlateBrush* RowBox();
	/** text box: like a row, with an outline */
	const FSlateBrush* FieldBox();

	/** a picture of the theme in up to three layers: fixed colors, menu color, ink on the menu color */
	struct FArt
	{
		TSharedPtr<FSlateBrush> Fixed;
		TSharedPtr<FSlateBrush> Accent;
		TSharedPtr<FSlateBrush> Ink;
		/** place in the drawing it was cut from */
		FVector2f Offset = FVector2f::ZeroVector;
		FVector2f Size = FVector2f::ZeroVector;
	};
	/** nullptr when the current theme has no such picture */
	const FArt* Art(const TCHAR* Name);
	/** small pattern behind the page and the cards, nullptr = none */
	const FSlateBrush* Pattern();
}
