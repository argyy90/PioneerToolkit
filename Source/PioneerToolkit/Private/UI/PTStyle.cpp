#include "PTStyle.h"

#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateNoResource.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/Texture2D.h"
#include "ImageUtils.h"
#include "UI/PTIconData.h"
#include "Misc/Paths.h"
#include "Styling/CoreStyle.h"

namespace PTStyle
{
	FLinearColor Hex(uint8 R, uint8 G, uint8 B, uint8 A)
	{
		return FLinearColor::FromSRGBColor(FColor(R, G, B, A));
	}

	const FLinearColor WindowOutline   = Hex(0, 0, 0);
	const FLinearColor WindowBg        = Hex(12, 12, 12);
	const FLinearColor SidebarBg       = Hex(10, 10, 10);
	const FLinearColor SidebarSelected = Hex(22, 22, 22);
	const FLinearColor ContentBg       = Hex(20, 20, 20);
	const FLinearColor GroupOutline    = Hex(40, 40, 40);
	const FLinearColor GroupBg         = Hex(23, 23, 23);
	const FLinearColor ControlBg       = Hex(32, 32, 32);
	const FLinearColor ControlOutline  = Hex(52, 52, 52);
	const FLinearColor TextNormal      = Hex(205, 205, 205);
	const FLinearColor TextDim         = Hex(120, 120, 120);
	const FLinearColor TextTitle       = Hex(235, 235, 235);

	const FSlateBrush* White()
	{
		static FSlateColorBrush Brush(FLinearColor::White);
		return &Brush;
	}

	const FButtonStyle& FlatButton()
	{
		static FButtonStyle Style = FButtonStyle()
			.SetNormal(FSlateNoResource())
			.SetHovered(FSlateNoResource())
			.SetPressed(FSlateNoResource())
			.SetDisabled(FSlateNoResource())
			.SetNormalPadding(FMargin(0))
			.SetPressedPadding(FMargin(0));
		return Style;
	}

	const FButtonStyle& DarkButton()
	{
		static FButtonStyle Style = FButtonStyle()
			.SetNormal(FSlateRoundedBoxBrush(Hex(30, 30, 30), 1.f, Hex(48, 48, 48), 1.f))
			.SetHovered(FSlateRoundedBoxBrush(Hex(40, 40, 40), 1.f, Hex(64, 64, 64), 1.f))
			.SetPressed(FSlateRoundedBoxBrush(Hex(22, 22, 22), 1.f, Hex(48, 48, 48), 1.f))
			.SetDisabled(FSlateRoundedBoxBrush(Hex(24, 24, 24), 1.f, Hex(36, 36, 36), 1.f))
			.SetNormalPadding(FMargin(10, 5))
			.SetPressedPadding(FMargin(10, 6, 10, 4));
		return Style;
	}

	const FSliderStyle& InvisibleSlider()
	{
		static FSliderStyle Style = FSliderStyle()
			.SetNormalBarImage(FSlateNoResource())
			.SetHoveredBarImage(FSlateNoResource())
			.SetDisabledBarImage(FSlateNoResource())
			.SetNormalThumbImage(FSlateNoResource())
			.SetHoveredThumbImage(FSlateNoResource())
			.SetDisabledThumbImage(FSlateNoResource())
			.SetBarThickness(0.f);
		return Style;
	}

	FSlateFontInfo Font(int32 Size, bool bBold)
	{
		return FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size);
	}

	FSlateFontInfo FontOutlined(int32 Size, bool bBold)
	{
		FSlateFontInfo F = Font(Size, bBold);
		F.OutlineSettings.OutlineSize = 1;
		F.OutlineSettings.OutlineColor = FLinearColor::Black;
		return F;
	}

	UTexture2D* IconTexture(const FString& Name)
	{
		static TMap<FString, TWeakObjectPtr<UTexture2D>> Textures;
		if (const TWeakObjectPtr<UTexture2D>* Found = Textures.Find(Name))
		{
			if (Found->IsValid()) return Found->Get();
		}
		UTexture2D* Texture = nullptr;
		const TArrayView<const uint8> Png = PTIconData::Find(Name);
		if (Png.Num() > 0)
		{
			TArray<uint8> Buffer(Png.GetData(), Png.Num());
			Texture = FImageUtils::ImportBufferAsTexture2D(Buffer);
			if (Texture) Texture->AddToRoot(); // keep it alive for the whole session
		}
		Textures.Add(Name, Texture);
		return Texture;
	}

	const FSlateBrush* Icon(const FString& Name)
	{
		static TMap<FString, TSharedPtr<FSlateBrush>> Cache;
		if (const TSharedPtr<FSlateBrush>* Found = Cache.Find(Name))
		{
			return Found->Get();
		}

		TSharedPtr<FSlateBrush> Brush = MakeShared<FSlateBrush>();
		Brush->ImageSize = FVector2D(40.f, 40.f);
		Brush->DrawAs = ESlateBrushDrawType::Image;

		if (UTexture2D* Texture = IconTexture(Name)) Brush->SetResourceObject(Texture);
		Cache.Add(Name, Brush);
		return Brush.Get();
	}
}
