#include "PTStyle.h"

#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateNoResource.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/Texture2D.h"
#include "ImageUtils.h"
#include "TextureResource.h"
#include "UI/PTIconData.h"
#include "UI/PTTheme.h"
#include "Misc/Paths.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Layout/SBox.h"

namespace PTStyle
{
	FLinearColor Hex(uint8 R, uint8 G, uint8 B, uint8 A)
	{
		return FLinearColor::FromSRGBColor(FColor(R, G, B, A));
	}

	namespace Fixed
	{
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
		const FLinearColor TextMuted       = Hex(150, 150, 150);
		const FLinearColor HostOnly        = Hex(176, 132, 255);
		const FLinearColor Danger          = Hex(237, 91, 76);
		const FLinearColor DangerDark      = FLinearColor(0.75f, 0.12f, 0.1f);
		const FLinearColor Good            = Hex(116, 214, 118);
		const FLinearColor Warning         = Hex(255, 170, 60);
		const FLinearColor FavoriteGold    = FLinearColor(1.f, 0.78f, 0.15f);
		const FLinearColor FicsitOrange    = Hex(250, 149, 73);
	}

	FLinearColor WindowOutline   = Fixed::WindowOutline;
	FLinearColor WindowBg        = Fixed::WindowBg;
	FLinearColor SidebarBg       = Fixed::SidebarBg;
	FLinearColor SidebarSelected = Fixed::SidebarSelected;
	FLinearColor ContentBg       = Fixed::ContentBg;
	FLinearColor GroupOutline    = Fixed::GroupOutline;
	FLinearColor GroupBg         = Fixed::GroupBg;
	FLinearColor ControlBg       = Fixed::ControlBg;
	FLinearColor ControlOutline  = Fixed::ControlOutline;
	FLinearColor TextNormal      = Fixed::TextNormal;
	FLinearColor TextDim         = Fixed::TextDim;
	FLinearColor TextTitle       = Fixed::TextTitle;
	FLinearColor TextMuted       = Fixed::TextMuted;
	FLinearColor Danger          = Fixed::Danger;
	FLinearColor DangerDark      = Fixed::DangerDark;
	FLinearColor Good            = Fixed::Good;
	FLinearColor Warning         = Fixed::Warning;
	FLinearColor FavoriteGold    = Fixed::FavoriteGold;
	FLinearColor FicsitOrange    = Fixed::FicsitOrange;
	FLinearColor HostOnly        = Fixed::HostOnly;
	FLinearColor IconBright      = FLinearColor::White;
	FLinearColor IconSoft        = FLinearColor(0.85f, 0.85f, 0.85f);

	const FLinearColor HudLabel        = Hex(170, 170, 170);
	const FLinearColor DefaultAccent   = Hex(0, 210, 225);

	namespace
	{
		void SetMeaningColors(bool bLight)
		{
			HostOnly = bLight ? Hex(110, 60, 200) : Fixed::HostOnly;
			Danger = bLight ? Hex(192, 48, 34) : Fixed::Danger;
			DangerDark = bLight ? Hex(192, 48, 34) : Fixed::DangerDark;
			Good = bLight ? Hex(30, 125, 50) : Fixed::Good;
			Warning = bLight ? Hex(168, 92, 0) : Fixed::Warning;
			FavoriteGold = bLight ? Hex(190, 130, 0) : Fixed::FavoriteGold;
			FicsitOrange = bLight ? Hex(190, 90, 20) : Fixed::FicsitOrange;
			IconBright = bLight ? Hex(52, 59, 65) : FLinearColor::White;
			IconSoft = bLight ? Hex(76, 86, 94) : FLinearColor(0.85f, 0.85f, 0.85f);
		}
	}

	void SetPalette(const FPalette& Palette, bool bLight)
	{
		WindowOutline = Palette.WindowOutline;
		WindowBg = Palette.WindowBg;
		SidebarBg = Palette.SidebarBg;
		SidebarSelected = Palette.SidebarSelected;
		ContentBg = Palette.ContentBg;
		GroupOutline = Palette.GroupOutline;
		GroupBg = Palette.GroupBg;
		ControlBg = Palette.ControlBg;
		ControlOutline = Palette.ControlOutline;
		TextNormal = Palette.TextNormal;
		TextDim = Palette.TextDim;
		TextTitle = Palette.TextTitle;
		TextMuted = Palette.TextMuted;
		SetMeaningColors(bLight);
	}

	void SetDefaultPalette()
	{
		SetPalette({ Fixed::WindowOutline, Fixed::WindowBg, Fixed::SidebarBg, Fixed::SidebarSelected, Fixed::ContentBg, Fixed::GroupOutline, Fixed::GroupBg, Fixed::ControlBg, Fixed::ControlOutline, Fixed::TextNormal, Fixed::TextDim, Fixed::TextTitle, Fixed::TextMuted }, false);
	}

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

	namespace
	{
		bool bRoundLook = false; // see FRoundScope
		constexpr float RoundControl = 9.f;
		constexpr float RoundCard = 9.f;

		FButtonStyle MakeDarkButton(float Radius)
		{
			return FButtonStyle()
				.SetNormal(FSlateRoundedBoxBrush(Hex(30, 30, 30), Radius, Hex(48, 48, 48), 1.f))
				.SetHovered(FSlateRoundedBoxBrush(Hex(40, 40, 40), Radius, Hex(64, 64, 64), 1.f))
				.SetPressed(FSlateRoundedBoxBrush(Hex(22, 22, 22), Radius, Hex(48, 48, 48), 1.f))
				.SetDisabled(FSlateRoundedBoxBrush(Hex(24, 24, 24), Radius, Hex(36, 36, 36), 1.f))
				.SetNormalPadding(FMargin(10, 5))
				.SetPressedPadding(FMargin(10, 6, 10, 4));
		}

		FButtonStyle MakeTight(const FButtonStyle& Style)
		{
			return FButtonStyle(Style).SetNormalPadding(FMargin(0.f)).SetPressedPadding(FMargin(0.f, 1.f, 0.f, 0.f));
		}
	}

	FRoundScope::FRoundScope(bool bRound) : bBefore(bRoundLook) { bRoundLook = bRound; }
	FRoundScope::~FRoundScope() { bRoundLook = bBefore; }

	const FButtonStyle& Fixed::DarkButton()
	{
		static const FButtonStyle Square = MakeDarkButton(1.f);
		return Square;
	}

	const FButtonStyle& Fixed::TightButton()
	{
		static const FButtonStyle Square = MakeTight(MakeDarkButton(1.f));
		return Square;
	}

	const FButtonStyle& DarkButton()
	{
		if (PTTheme::Active()) return PTTheme::Button(false);
		static const FButtonStyle Square = MakeDarkButton(1.f);
		static const FButtonStyle Round = MakeDarkButton(RoundControl);
		return bRoundLook ? Round : Square;
	}

	const FButtonStyle& TightButton()
	{
		if (PTTheme::Active()) return PTTheme::Button(true);
		static const FButtonStyle Square = MakeTight(MakeDarkButton(1.f));
		static const FButtonStyle Round = MakeTight(MakeDarkButton(RoundControl));
		return bRoundLook ? Round : Square;
	}

	const FSlateBrush* ControlFrame()
	{
		if (PTTheme::Active()) return PTTheme::ControlFrame();
		static const FSlateRoundedBoxBrush Round(FLinearColor::White, RoundControl);
		return bRoundLook ? &Round : White();
	}

	const FSlateBrush* SwitchBox()
	{
		static const FSlateRoundedBoxBrush Round(FLinearColor::White, 4.5f);
		return bRoundLook ? &Round : White();
	}

	const FSlateBrush* CardBox()
	{
		if (PTTheme::Active()) return PTTheme::CardBox();
		static const FSlateRoundedBoxBrush Round(FLinearColor::White, RoundCard);
		return bRoundLook ? &Round : White();
	}

	const FSlateBrush* OutlineBox()
	{
		return PTTheme::Active() ? PTTheme::ControlFrame() : White();
	}

	const FSlateBrush* RowBox()
	{
		return PTTheme::Active() ? PTTheme::RowBox() : White();
	}

	const FEditableTextBoxStyle& TextBoxStyle()
	{
		const FEditableTextBoxStyle& Core = FCoreStyle::Get().GetWidgetStyle<FEditableTextBoxStyle>("NormalEditableTextBox");
		if (!PTTheme::Active()) return Core;
		// the game's own style is made for dark boxes only. Kept per theme: the boxes hold a pointer to their style
		static TMap<uint8, TUniquePtr<FEditableTextBoxStyle>> Styles;
		TUniquePtr<FEditableTextBoxStyle>& Style = Styles.FindOrAdd((uint8)PTTheme::Current());
		if (!Style)
		{
			Style = MakeUnique<FEditableTextBoxStyle>(Core);
			const FSlateBrush& Box = *PTTheme::FieldBox(); // filled in the color of the box itself
			Style->SetBackgroundImageNormal(Box).SetBackgroundImageHovered(Box).SetBackgroundImageFocused(Box).SetBackgroundImageReadOnly(Box);
			Style->SetForegroundColor(FSlateColor(TextTitle)).SetFocusedForegroundColor(FSlateColor(TextTitle)).SetReadOnlyForegroundColor(FSlateColor(TextNormal));
		}
		return *Style;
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

	namespace
	{
	TSharedRef<SWidget> MakeCloseX(TFunction<void()> OnClick, const FText& Tooltip, int32 Size, const FLinearColor& Normal, const FLinearColor& Hovered)
	{
		TSharedPtr<SButton> Button;
		SAssignNew(Button, SButton)
			.ButtonStyle(&FlatButton())
			.ContentPadding(FMargin(4.f, 0.f))
			.ToolTipText(Tooltip)
			.OnClicked_Lambda([OnClick]() { if (OnClick) OnClick(); return FReply::Handled(); });
		TWeakPtr<SButton> WeakButton = Button;
		Button->SetContent(
			SNew(STextBlock)
			.Text(FText::AsCultureInvariant(TEXT("X")))
			.Font(Font(Size, true))
			.ColorAndOpacity_Lambda([WeakButton, Normal, Hovered]()
			{
				const TSharedPtr<SButton> B = WeakButton.Pin();
				return FSlateColor(B.IsValid() && B->IsHovered() ? Hovered : Normal);
			}));
		return Button.ToSharedRef();
	}
	}

	TSharedRef<SWidget> MakeCloseButton(TFunction<void()> OnClick, const FText& Tooltip, int32 Size)
	{
		return MakeCloseX(MoveTemp(OnClick), Tooltip, Size, TextMuted, TextTitle);
	}

	TSharedRef<SWidget> Fixed::MakeCloseButton(TFunction<void()> OnClick, const FText& Tooltip, int32 Size)
	{
		return MakeCloseX(MoveTemp(OnClick), Tooltip, Size, Fixed::TextMuted, Fixed::TextTitle);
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
