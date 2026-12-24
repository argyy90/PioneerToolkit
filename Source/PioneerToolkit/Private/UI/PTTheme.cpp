#include "UI/PTTheme.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/Texture2D.h"
#include "ImageUtils.h"
#include "UI/PTStyle.h"
#include "UI/PTThemeArt.h"

using namespace PTStyle;

namespace
{
	/** prefix of the pictures in PTThemeArt.h */
	const TCHAR* const ArtPrefix[] = { TEXT(""), TEXT("Werk"), TEXT("Blau"), TEXT("Uran"), TEXT("Tag"), TEXT("Rose") };
	constexpr int32 NumThemes = (int32)PTTheme::EId::Num;
	static_assert(UE_ARRAY_COUNT(ArtPrefix) == NumThemes);

	PTTheme::EId GTheme = PTTheme::EId::Default;

	/** what a theme changes besides the palette of PTStyle */
	struct FThemeShape
	{
		FColor Button, ButtonHover, ButtonPressed, ButtonLine;
		FVector4 ControlRadius, CardRadius, RowRadius; // corners: top left, top right, bottom right, bottom left
		bool bButtonArt = false; // buttons with a raised edge are pictures (btn, btnh, btnp, btnd)
	};

	const FThemeShape& ThemeShape()
	{
		static const FThemeShape Shapes[NumThemes] = {
			{ FColor(30, 30, 30), FColor(40, 40, 40), FColor(22, 22, 22), FColor(48, 48, 48), FVector4(1, 1, 1, 1), FVector4(0, 0, 0, 0), FVector4(0, 0, 0, 0), false },
			{ FColor(0x38, 0x33, 0x2e), FColor(0x46, 0x40, 0x3a), FColor(0x28, 0x25, 0x22), FColor(0x54, 0x4c, 0x44), FVector4(2, 2, 2, 2), FVector4(3, 3, 3, 3), FVector4(2, 2, 2, 2), true },
			{ FColor(0x23, 0x28, 0x2e), FColor(0x2e, 0x35, 0x3d), FColor(0x1b, 0x1f, 0x24), FColor(0x59, 0x61, 0x6b), FVector4(0, 0, 0, 0), FVector4(0, 0, 0, 0), FVector4(0, 0, 0, 0), false },
			{ FColor(0x25, 0x29, 0x25), FColor(0x33, 0x38, 0x33), FColor(0x17, 0x19, 0x17), FColor(0x3a, 0x3e, 0x3a), FVector4(3, 3, 3, 3), FVector4(5, 5, 5, 5), FVector4(3, 3, 3, 3), true },
			{ FColor(0xf6, 0xf8, 0xf9), FColor(0xe4, 0xe9, 0xec), FColor(0xd9, 0xde, 0xe2), FColor(0xb9, 0xc1, 0xc7), FVector4(5, 5, 5, 5), FVector4(8, 8, 8, 8), FVector4(5, 5, 5, 5), true },
			{ FColor(0x28, 0x2d, 0x5e), FColor(0x34, 0x3a, 0x76), FColor(0x1d, 0x20, 0x46), FColor(0x44, 0x4b, 0x8c), FVector4(9, 4, 9, 4), FVector4(22, 6, 22, 6), FVector4(6, 6, 6, 6), false } };
		return Shapes[(int32)GTheme];
	}

	FLinearColor ThemeLinear(const FColor& C) { return FLinearColor::FromSRGBColor(C); }

	double ThemeLuminance(const FLinearColor& C) { return 0.2126 * C.R + 0.7152 * C.G + 0.0722 * C.B; }

	/** contrast like the web guidelines (WCAG): 1 = none, 21 = black on white */
	double ThemeContrast(const FLinearColor& A, const FLinearColor& B)
	{
		const double LA = ThemeLuminance(A) + 0.05;
		const double LB = ThemeLuminance(B) + 0.05;
		return LA > LB ? LA / LB : LB / LA;
	}

	UTexture2D* LoadThemeArt(const PTThemeArt::FEntry& Entry)
	{
		TArray<uint8> Buffer(Entry.Data, Entry.Bytes);
		UTexture2D* Texture = FImageUtils::ImportBufferAsTexture2D(Buffer);
		if (Texture) Texture->AddToRoot(); // keep it alive for the whole session
		return Texture;
	}

	const PTThemeArt::FEntry* FindThemeArt(const FString& Name)
	{
		static const TMap<FString, const PTThemeArt::FEntry*> Table = []()
		{
			TMap<FString, const PTThemeArt::FEntry*> Out;
			for (const PTThemeArt::FEntry& Entry : PTThemeArt::Entries) Out.Add(Entry.Name, &Entry);
			return Out;
		}();
		return Table.FindRef(Name);
	}

	TSharedPtr<FSlateBrush> MakeArtBrush(const PTThemeArt::FEntry* Entry)
	{
		if (!Entry) return nullptr;
		UTexture2D* Texture = LoadThemeArt(*Entry);
		if (!Texture) return nullptr;
		TSharedPtr<FSlateBrush> Brush = MakeShared<FSlateBrush>();
		Brush->DrawAs = ESlateBrushDrawType::Image;
		Brush->ImageSize = FVector2D(Entry->W, Entry->H);
		Brush->SetResourceObject(Texture);
		return Brush;
	}

	FSlateBrush ButtonBrush(const TCHAR* ArtName, const FColor& Fill, const FColor& Line)
	{
		const FThemeShape& S = ThemeShape();
		if (S.bButtonArt)
		{
			if (const PTTheme::FArt* Art = PTTheme::Art(ArtName))
			{
				if (Art->Fixed.IsValid())
				{
					FSlateBrush Brush = *Art->Fixed;
					Brush.DrawAs = ESlateBrushDrawType::Box;
					Brush.Margin = FMargin(8.f / 24.f);
					return Brush;
				}
			}
		}
		return FSlateRoundedBoxBrush(ThemeLinear(Fill), S.ControlRadius, ThemeLinear(Line), 1.f);
	}
}

namespace PTTheme
{
	EId Current() { return GTheme; }

	void Apply(int32 Id)
	{
		GTheme = (EId)FMath::Clamp(Id, 0, NumThemes - 1);
		// window line, title bar, rail, open tab, page, card line, card, row, line of buttons and boxes, text, weak text, titles, between
		switch (GTheme)
		{
		case EId::Workshop:
			SetPalette({ Hex(0x16, 0x13, 0x0f), Hex(0x16, 0x13, 0x0f), Hex(0x16, 0x13, 0x0f), Hex(0x1d, 0x1b, 0x19), Hex(0x1d, 0x1b, 0x19), Hex(0x3d, 0x38, 0x33), Hex(0x28, 0x25, 0x22),
				Hex(0x21, 0x1e, 0x1b), Hex(0x54, 0x4c, 0x44), Hex(0xdd, 0xd6, 0xce), Hex(0xa8, 0x9f, 0x95), Hex(0xff, 0xf4, 0xe6), Hex(0xc2, 0xb9, 0xaf) }, false);
			break;
		case EId::Blueprint:
			SetPalette({ Hex(0x59, 0x61, 0x6b), Hex(0x12, 0x14, 0x17), Hex(0x12, 0x14, 0x17), Hex(0x22, 0x26, 0x2b), Hex(0x18, 0x1b, 0x1f), Hex(0x4a, 0x50, 0x58), Hex(0x1b, 0x1f, 0x24),
				Hex(0x23, 0x28, 0x2e), Hex(0x59, 0x61, 0x6b), Hex(0xcf, 0xd4, 0xda), Hex(0x99, 0xa1, 0xab), Hex(0xf2, 0xf4, 0xf6), Hex(0xb4, 0xbb, 0xc3) }, false);
			break;
		case EId::Uranium:
			SetPalette({ Hex(0x0a, 0x0b, 0x0a), Hex(0x0c, 0x0d, 0x0c), Hex(0x0c, 0x0d, 0x0c), Hex(0x1c, 0x1e, 0x1c), Hex(0x13, 0x14, 0x13), Hex(0x2e, 0x31, 0x2e), Hex(0x17, 0x19, 0x17),
				Hex(0x1e, 0x21, 0x1e), Hex(0x3a, 0x3e, 0x3a), Hex(0xcb, 0xcf, 0xca), Hex(0x92, 0x98, 0x91), Hex(0xee, 0xf1, 0xed), Hex(0xae, 0xb3, 0xad) }, false);
			break;
		case EId::DayShift:
			SetPalette({ Hex(0x5f, 0x6a, 0x73), Hex(0xdf, 0xe3, 0xe6), Hex(0x35, 0x3c, 0x42), Hex(0xe9, 0xec, 0xee), Hex(0xe9, 0xec, 0xee), Hex(0xd3, 0xd8, 0xdc), Hex(0xff, 0xff, 0xff),
				Hex(0xf1, 0xf3, 0xf5), Hex(0xb9, 0xc1, 0xc7), Hex(0x34, 0x3b, 0x41), Hex(0x5f, 0x6a, 0x73), Hex(0x14, 0x18, 0x1b), Hex(0x4c, 0x56, 0x5e) }, true);
			break;
		case EId::BlueRose:
			SetPalette({ Hex(0x0d, 0x0f, 0x24), Hex(0x0d, 0x0f, 0x24), Hex(0x0d, 0x0f, 0x24), Hex(0x25, 0x29, 0x57), Hex(0x13, 0x15, 0x2f), Hex(0x33, 0x38, 0x6c), Hex(0x1d, 0x20, 0x46),
				Hex(0x25, 0x29, 0x57), Hex(0x44, 0x4b, 0x8c), Hex(0xd5, 0xd8, 0xf2), Hex(0xa0, 0xa5, 0xd2), Hex(0xff, 0xff, 0xff), Hex(0xbb, 0xbf, 0xe2) }, false);
			break;
		default:
			SetDefaultPalette();
			break;
		}
	}

	FLinearColor StartAccent(int32 Id)
	{
		static const FColor Colors[NumThemes] = { FColor(0, 210, 225), FColor(0xf5, 0x93, 0x2e), FColor(0x8f, 0xc1, 0xff), FColor(0xb4, 0xff, 0x3c), FColor(0xb5, 0x48, 0x00), FColor(0x7f, 0x9b, 0xff) };
		return ThemeLinear(Colors[FMath::Clamp(Id, 0, NumThemes - 1)]);
	}

	FLinearColor OnDark(const FLinearColor& Raw)
	{
		if (GTheme != EId::DayShift) return Raw;
		static FLinearColor LastRaw(-1.f, -1.f, -1.f);
		static FLinearColor LastResult;
		if (LastRaw == Raw) return LastResult;
		LastRaw = Raw;
		const FColor C = Raw.ToFColor(true);
		const FLinearColor Dark = Hex(24, 24, 24);
		for (int32 Step = 0; Step <= 20; ++Step)
		{
			const float K = Step * 0.05f;
			auto Mix = [K](uint8 V) { return (uint8)FMath::RoundToInt(V + (255.f - V) * K); };
			LastResult = Hex(Mix(C.R), Mix(C.G), Mix(C.B));
			if (ThemeContrast(LastResult, Dark) >= 4.5) break;
		}
		return LastResult;
	}

	FLinearColor Readable(const FLinearColor& Raw)
	{
		if (!Active()) return Raw;
		// asked for many times per frame: only worked out again when the color or the theme changed
		static FLinearColor LastRaw(-1.f, -1.f, -1.f);
		static FLinearColor LastResult;
		static EId LastTheme = EId::Default;
		if (LastTheme == GTheme && LastRaw == Raw) return LastResult;
		LastTheme = GTheme;
		LastRaw = Raw;

		const bool bLight = GTheme == EId::DayShift;
		const FColor C = Raw.ToFColor(true);
		const FLinearColor Surfaces[] = { ContentBg, GroupBg, ControlBg, ThemeLinear(ThemeShape().Button) };
		LastResult = bLight ? Hex(0x14, 0x18, 0x1b) : FLinearColor::White;
		if (bLight && FMath::Max3(C.R, C.G, C.B) - FMath::Min3(C.R, C.G, C.B) < 24)
		{
			LastResult = Hex(0x2b, 0x32, 0x38); // white and gray menu colors: a dark gray
			return LastResult;
		}
		for (int32 Step = 0; Step <= 25; ++Step)
		{
			const float K = Step * 0.04f;
			auto Mix = [bLight, K](uint8 V) { return (uint8)FMath::RoundToInt(bLight ? V * (1.f - K) : V + (255.f - V) * K); };
			const FLinearColor Try = Hex(Mix(C.R), Mix(C.G), Mix(C.B));
			bool bReadable = true;
			for (const FLinearColor& Surface : Surfaces) bReadable &= ThemeContrast(Try, Surface) >= 4.5;
			if (!bReadable) continue;
			LastResult = Step == 0 ? Raw : Try;
			break;
		}
		return LastResult;
	}

	FLinearColor Ink(const FLinearColor& Accent)
	{
		const FLinearColor Dark = Hex(0x0f, 0x0e, 0x0d);
		return ThemeContrast(Accent, FLinearColor::White) > ThemeContrast(Accent, Dark) ? FLinearColor::White : Dark;
	}

	FLinearColor OnAccent(const FLinearColor& Accent)
	{
		return Active() ? Ink(Accent) : FLinearColor::White;
	}

	FLinearColor RailText(const FLinearColor& Accent, bool bLit, bool bOnAccent)
	{
		if (bOnAccent) return Ink(Accent).CopyWithNewOpacity(bLit ? 1.f : 0.82f);
		if (GTheme == EId::DayShift) return bLit ? FLinearColor::White : Hex(0xc3, 0xcc, 0xd3); // its rail is dark
		return bLit ? TextTitle : TextDim;
	}

	FLinearColor RailSelected(const FLinearColor& Accent)
	{
		return GTheme == EId::BlueRose ? FLinearColor::White : Accent;
	}

	const FButtonStyle& Button(bool bTight)
	{
		// widgets keep a pointer to their style: made once per theme, never changed again
		static TUniquePtr<FButtonStyle> Styles[NumThemes][2];
		TUniquePtr<FButtonStyle>& Style = Styles[(int32)GTheme][bTight ? 1 : 0];
		if (!Style)
		{
			const FThemeShape& S = ThemeShape();
			Style = MakeUnique<FButtonStyle>();
			Style->SetNormal(ButtonBrush(TEXT("btn"), S.Button, S.ButtonLine))
				.SetHovered(ButtonBrush(TEXT("btnh"), S.ButtonHover, S.ButtonLine))
				.SetPressed(ButtonBrush(TEXT("btnp"), S.ButtonPressed, S.ButtonLine))
				.SetDisabled(ButtonBrush(TEXT("btnd"), S.ButtonPressed, S.ButtonPressed))
				.SetNormalPadding(bTight ? FMargin(0.f) : FMargin(10.f, 5.f))
				.SetPressedPadding(bTight ? FMargin(0.f, 1.f, 0.f, 0.f) : FMargin(10.f, 6.f, 10.f, 4.f))
				// arrow of the dropdowns
				.SetNormalForeground(TextNormal).SetHoveredForeground(TextTitle).SetPressedForeground(TextTitle).SetDisabledForeground(TextDim);
		}
		return *Style;
	}

	namespace
	{
		const FSlateBrush* RoundedThemeBox(TUniquePtr<FSlateBrush>* Cache, const FVector4& Radius)
		{
			TUniquePtr<FSlateBrush>& Brush = Cache[(int32)GTheme];
			if (!Brush) Brush = MakeUnique<FSlateRoundedBoxBrush>(FLinearColor::White, Radius);
			return Brush.Get();
		}
	}

	const FSlateBrush* ControlFrame()
	{
		static TUniquePtr<FSlateBrush> Cache[NumThemes];
		return RoundedThemeBox(Cache, ThemeShape().ControlRadius);
	}

	const FSlateBrush* CardBox()
	{
		static TUniquePtr<FSlateBrush> Cache[NumThemes];
		return RoundedThemeBox(Cache, ThemeShape().CardRadius);
	}

	const FSlateBrush* RowBox()
	{
		static TUniquePtr<FSlateBrush> Cache[NumThemes];
		return RoundedThemeBox(Cache, ThemeShape().RowRadius);
	}

	const FSlateBrush* FieldBox()
	{
		static TUniquePtr<FSlateBrush> Cache[NumThemes];
		TUniquePtr<FSlateBrush>& Brush = Cache[(int32)GTheme];
		if (!Brush) Brush = MakeUnique<FSlateRoundedBoxBrush>(FLinearColor::White, ThemeShape().RowRadius, PTStyle::ControlOutline, 1.f);
		return Brush.Get();
	}

	const FArt* Art(const TCHAR* Name)
	{
		if (!Active()) return nullptr;
		static TMap<FString, TUniquePtr<FArt>> Loaded; // only what is shown is ever decoded
		const FString Key = FString::Printf(TEXT("%s_%s"), ArtPrefix[(int32)GTheme], Name);
		if (const TUniquePtr<FArt>* Found = Loaded.Find(Key)) return Found->Get();
		const PTThemeArt::FEntry* Fixed = FindThemeArt(Key + TEXT("_f"));
		const PTThemeArt::FEntry* Accent = FindThemeArt(Key + TEXT("_a"));
		TUniquePtr<FArt> New;
		if (const PTThemeArt::FEntry* Any = Fixed ? Fixed : Accent)
		{
			New = MakeUnique<FArt>();
			New->Fixed = MakeArtBrush(Fixed);
			New->Accent = MakeArtBrush(Accent);
			New->Ink = MakeArtBrush(FindThemeArt(Key + TEXT("_i")));
			New->Offset = FVector2f(Any->X, Any->Y);
			New->Size = FVector2f(Any->W, Any->H);
		}
		return Loaded.Add(Key, MoveTemp(New)).Get();
	}

	const FSlateBrush* Pattern()
	{
		const FArt* Tile = Art(TEXT("tile"));
		if (!Tile || !Tile->Fixed.IsValid()) return nullptr;
		Tile->Fixed->Tiling = ESlateBrushTileType::Both;
		return Tile->Fixed.Get();
	}
}
