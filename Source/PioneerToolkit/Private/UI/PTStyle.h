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

	FSlateFontInfo Font(int32 Size, bool bBold = false);
	FSlateFontInfo FontOutlined(int32 Size, bool bBold = true);

	/** Icon from Resources/Icons/<Name>.png of the plugin */
	const FSlateBrush* Icon(const FString& Name);
	/** the same image as a texture (item icons) */
	UTexture2D* IconTexture(const FString& Name);
}
