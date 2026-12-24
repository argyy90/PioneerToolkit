// Artwork of the menu theme (UI/PTTheme) for the window, the cards and the edge bar, and the theme card on the Settings page.
// Part of SPTMenu. The ring draws its own artwork (SPTMenuRing.cpp). In the default look everything here is empty.
#include "UI/SPTMenuInternal.h"

#define LOCTEXT_NAMESPACE "PioneerToolkit"

using namespace PTStyle;
using namespace PTMenuUtil;

TSharedRef<SWidget> SPTMenu::MakeThemeArt(const TCHAR* Name, bool bFill, bool bMirrored) const
{
	if (!PTTheme::Art(Name)) return SNullWidget::NullWidget;
	TSharedRef<SWidget> Art = SNew(SPTThemeArt).Name(Name).Fill(bFill).Accent_Lambda([this]() { return GetAccent(); });
	if (bMirrored)
	{
		Art->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
		Art->SetRenderTransform(FSlateRenderTransform(FScale2D(-1.f, 1.f)));
	}
	return Art;
}

TSharedRef<SWidget> SPTMenu::MakeThemeGlyph() const
{
	if (!PTTheme::Art(TEXT("glyph"))) return SNullWidget::NullWidget;
	return SNew(SBox).Padding(FMargin(0.f, 0.f, 7.f, 0.f))[MakeThemeArt(TEXT("glyph"))];
}

TSharedRef<SWidget> SPTMenu::MakeThemePattern(bool bCard) const
{
	const FSlateBrush* Pattern = PTTheme::Pattern();
	if (!Pattern) return SNullWidget::NullWidget;
	return SNew(SImage).Image(Pattern).Visibility(EVisibility::HitTestInvisible)
		.ColorAndOpacity_Lambda([bCard]() { return FSlateColor(FLinearColor(1.f, 1.f, 1.f, bCard ? GetCardOpacity() : 1.f)); });
}

TSharedRef<SWidget> SPTMenu::MakeThemeCardDeco() const
{
	if (!PTTheme::Art(TEXT("deco"))) return SNullWidget::NullWidget;
	TSharedRef<SOverlay> Deco = SNew(SOverlay).Visibility(EVisibility::HitTestInvisible);
	// the picture is drawn for the top left corner, the other corners get it flipped
	auto Corners = [this, &Deco](float Inset)
	{
		for (int32 i = 0; i < 4; ++i)
		{
			const bool bRight = i % 2 == 1;
			const bool bBottom = i >= 2;
			TSharedRef<SWidget> Art = MakeThemeArt(TEXT("deco"));
			Art->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
			Art->SetRenderTransform(FSlateRenderTransform(FScale2D(bRight ? -1.f : 1.f, bBottom ? -1.f : 1.f)));
			Deco->AddSlot().HAlign(bRight ? HAlign_Right : HAlign_Left).VAlign(bBottom ? VAlign_Bottom : VAlign_Top).Padding(Inset)[Art];
		}
	};
	switch (PTTheme::Current())
	{
	case PTTheme::EId::Workshop: Corners(3.f); break; // screws
	case PTTheme::EId::Blueprint: Corners(0.f); break; // corner marks
	case PTTheme::EId::Uranium: // cooling slots, right of the middle of the title line
		Deco->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(60.f, 15.f, 0.f, 0.f)[MakeThemeArt(TEXT("deco"))];
		break;
	case PTTheme::EId::DayShift: // punched holes
		Deco->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0.f, 3.f, 0.f, 0.f)[MakeThemeArt(TEXT("deco"))];
		break;
	case PTTheme::EId::BlueRose: // petals
		Deco->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(0.f, 1.f, 64.f, 0.f)[MakeThemeArt(TEXT("deco"))];
		break;
	default: break;
	}
	// RenderOpacity takes no lambda, the color of a border without a brush reaches its children the same way
	return SNew(SBorder).BorderImage(FStyleDefaults::GetNoBrush()).Padding(0.f).Visibility(EVisibility::HitTestInvisible)
		.ColorAndOpacity_Lambda([]() { return FLinearColor(1.f, 1.f, 1.f, GetCardOpacity()); })[Deco];
}

TSharedRef<SWidget> SPTMenu::MakeThemeTopLine() const
{
	const PTTheme::FArt* Line = PTTheme::Art(TEXT("topline"));
	if (!Line) return MakeTopLine();
	// as wide as the edge bar; the window needs it more than once, the rest is cut off
	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	for (int32 i = 0; i < (Layout == EPTMenuLayout::Edge ? 1 : 2); ++i) Row->AddSlot().AutoWidth()[MakeThemeArt(TEXT("topline"))];
	return SNew(SBox).HeightOverride(Line->Size.Y).WidthOverride(0.f).HAlign(HAlign_Left).Clipping(EWidgetClipping::ClipToBounds)[Row];
}

bool SPTMenu::IsRailInAccent() const
{
	return Layout == EPTMenuLayout::Edge && PTTheme::Current() == PTTheme::EId::Workshop;
}

TSharedRef<SWidget> SPTMenu::MakeThemeEdgeStrip()
{
	// the blueprint ruler has numbers, they need their own picture for the other side
	const TCHAR* Name = bEdgeRight && PTTheme::Art(TEXT("edger")) ? TEXT("edger") : TEXT("edge");
	const PTTheme::FArt* Strip = PTTheme::Art(Name);
	if (!Strip) return SNullWidget::NullWidget;
	return SNew(SBox)
		.Visibility(EVisibility::HitTestInvisible)
		.HAlign(bEdgeRight ? HAlign_Right : HAlign_Left)
		.Padding(TAttribute<FMargin>::CreateLambda([this]() { return bEdgeRight ? FMargin(0.f, 0.f, GetEdgeWidth(), 0.f) : FMargin(GetEdgeWidth(), 0.f, 0.f, 0.f); }))
		[
			SNew(SBox).WidthOverride(Strip->Size.X)[MakeThemeArt(Name, true, bEdgeRight)]
		];
}

TSharedRef<SWidget> SPTMenu::MakeThemePageArt()
{
	const PTTheme::FArt* Art = PTTheme::Art(TEXT("bottom"));
	if (!Art) return SNullWidget::NullWidget;
	constexpr float Width = 390.f;
	constexpr float Height = 250.f;
	TSharedRef<SOverlay> Drawing = SNew(SOverlay)
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(Art->Offset.X, Art->Offset.Y, 0.f, 0.f)[MakeThemeArt(TEXT("bottom"))];
	if (PTTheme::Current() == PTTheme::EId::Uranium)
	{
		// the hand of the gauge shows how much is switched on, like the one on the ring
		constexpr float Length = 58.f;
		Drawing->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(107.f - Length, 182.f - Length, 0.f, 0.f)
		[
			SNew(SPTGaugeHand).Length(Length).Accent_Lambda([this]() { return GetAccent(); })
			.Value_Lambda([this]() { return FMath::Max(0, ActiveCount) / 60.f; })
		];
	}
	return SNew(SBox).WidthOverride(Width).HeightOverride(Height)
		// only on pages that are short enough to leave the space free
		.Visibility_Lambda([this]()
		{
			static const TSet<int32> ShortPages = { 0, 4, 5, 6, 7, 8, QuickTab };
			if (!Pages.IsValid() || !ShortPages.Contains(ActiveTab)) return EVisibility::Hidden;
			const TSharedPtr<SWidget> Page = Pages->GetActiveWidget();
			const double Free = Page.IsValid() ? Pages->GetTickSpaceGeometry().GetLocalSize().Y - Page->GetDesiredSize().Y : 0.0;
			return Free > Height ? EVisibility::HitTestInvisible : EVisibility::Hidden;
		})
		[
			Drawing
		];
}

TSharedRef<SWidget> SPTMenu::MakeThemeGroup()
{
	TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
	TSharedPtr<SHorizontalBox> Row;
	int32 Count = 0;
	auto Add = [this, &Rows, &Row, &Count](PTTheme::EId Theme, const FText& Label, const FText& Tip)
	{
		if (Count++ % 3 == 0) Rows->AddSlot().AutoHeight().Padding(0.f, Count > 1 ? Spacing::Block : 0.f, 0.f, 0.f)[SAssignNew(Row, SHorizontalBox)];
		Row->AddSlot().FillWidth(1.f).Padding(3.f, 0.f)
		[
			MakeIrisChoiceButton(Label, Tip, [Theme]() { return PTTheme::Current() == Theme; }, [this, Theme]() { if (APTSubsystem* S = Sub()) S->SetMenuTheme((int32)Theme); })
		];
	};
	Add(PTTheme::EId::Default, LOCTEXT("ThemeDefault", "Default"), LOCTEXT("ThemeDefaultTip", "The plain dark look"));
	Add(PTTheme::EId::Workshop, LOCTEXT("ThemeWorkshop", "Workshop"), LOCTEXT("ThemeWorkshopTip", "Gears, chains, screws and hazard stripes"));
	Add(PTTheme::EId::Blueprint, LOCTEXT("ThemeBlueprint", "Blueprint"), LOCTEXT("ThemeBlueprintTip", "A technical drawing with rulers and dimension lines"));
	Add(PTTheme::EId::Uranium, LOCTEXT("ThemeUranium", "Uranium"), LOCTEXT("ThemeUraniumTip", "Glow tubes, and a gauge that shows how much is switched on"));
	Add(PTTheme::EId::DayShift, LOCTEXT("ThemeDayShift", "Day shift"), LOCTEXT("ThemeDayShiftTip", "Bright, like a clipboard in the office"));
	Add(PTTheme::EId::BlueRose, LOCTEXT("ThemeBlueRose", "Blue rose"), LOCTEXT("ThemeBlueRoseTip", "Petals and vines on midnight blue"));
	Rows->AddSlot().AutoHeight()[MakeInfo(LOCTEXT("ThemeInfo",
		"Theme: changes the look of the menu and the toolkit windows. All layouts can be combined with all themes.\n"
		"Menu color: stays yours. If you still use the start color of a theme, the next theme brings its own. A color that would be hard to read is shown a bit lighter or darker.\n"
		"The bars on your screen keep their look. The theme is the same in every profile."))];
	return MakeGroup(LOCTEXT("GrpTheme", "Menu theme"), Rows);
}

#undef LOCTEXT_NAMESPACE
