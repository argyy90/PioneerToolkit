#include "PTStyle.h"

#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateNoResource.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/Texture2D.h"
#include "ImageUtils.h"
#include "UI/PTIconData.h"
#include "Misc/Paths.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBox.h"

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

	TSharedRef<SWidget> MakeTopLine(float Height)
	{
		// a 256 x 1 texture with the colors blended into each other, stretched over the width (bilinear)
		static TSharedPtr<FSlateBrush> Brush;
		if (!Brush.IsValid())
		{
			Brush = MakeShared<FSlateBrush>();
			Brush->DrawAs = ESlateBrushDrawType::Image;
			const FColor Stops[] = { FColor(55, 177, 218), FColor(140, 110, 210), FColor(204, 90, 167), FColor(215, 160, 90), FColor(204, 227, 53) };
			constexpr int32 Width = 256;
			if (UTexture2D* Texture = UTexture2D::CreateTransient(Width, 1, PF_B8G8R8A8))
			{
				Texture->SRGB = true;
				Texture->Filter = TF_Bilinear;
				Texture->AddressX = TA_Clamp;
				Texture->AddressY = TA_Clamp;
				FColor* Pixels = static_cast<FColor*>(Texture->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE));
				const int32 Last = UE_ARRAY_COUNT(Stops) - 1;
				for (int32 X = 0; X < Width; ++X)
				{
					const float T = float(X) / float(Width - 1) * Last;
					const int32 I = FMath::Min(FMath::FloorToInt(T), Last - 1);
					const float A = T - I;
					const FColor& C0 = Stops[I];
					const FColor& C1 = Stops[I + 1];
					Pixels[X] = FColor(
						uint8(FMath::RoundToInt(FMath::Lerp(float(C0.R), float(C1.R), A))),
						uint8(FMath::RoundToInt(FMath::Lerp(float(C0.G), float(C1.G), A))),
						uint8(FMath::RoundToInt(FMath::Lerp(float(C0.B), float(C1.B), A))), 255);
				}
				Texture->GetPlatformData()->Mips[0].BulkData.Unlock();
				Texture->UpdateResource();
				Texture->AddToRoot(); // keep it alive for the whole session
				Brush->SetResourceObject(Texture);
				Brush->ImageSize = FVector2D(Width, 1.f);
			}
		}
		return SNew(SBox).HeightOverride(Height)[SNew(SImage).Image(Brush.Get())];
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
