#pragma once

// Shared by the SPTMenu*.cpp files only: the menu is split by page (SPTMenu.cpp has the window and the building blocks).
#include "UI/SPTMenu.h"

#include "PTLog.h"
#include "PTSubsystem.h"
#include "PTPerf.h"
#include "Engine/Texture2D.h"
#include "Resources/FGItemDescriptor.h"
#include "FGInventoryComponent.h"
#include "FGSchematic.h"
#include "UI/PTStyle.h"
#include "UI/PTTheme.h"
#include "UI/SPTThemeWidgets.h"
#include "UI/SPTFavBar.h"
#include "UI/SPTColorBar.h"
#include "UI/SPTDoggo.h"
#include "UI/SPTRose.h"
#include "UI/SPTIris.h"

#include "Widgets/Images/SImage.h"
#include "Interfaces/IPluginManager.h"
#include "PTLocalization.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Views/STileView.h"
#include "Widgets/Views/STableRow.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Text/STextBlock.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/SlateRenderer.h"
#include "Brushes/SlateNoResource.h"
#include "Misc/Paths.h"
#include "Styling/CoreStyle.h"

/** lambdas for MakeToggle: read a value from the subsystem / call one of its setters */
#define PT_SUB_CALL(Expr, Fallback) [this]() { APTSubsystem* S = Sub(); return S ? (Expr) : (Fallback); }
#define PT_SUB_SET(Func) [this](bool b) { if (APTSubsystem* S = Sub()) S->Func(b); }

namespace PTMenuUtil
{
	/** edge bar: width of the icon rail and of the whole bar, and of a side panel next to it */
	constexpr float EdgeRailWidth = 72.f;
	constexpr float EdgeWidth = 462.f;
	constexpr float EdgePanelWidth = 330.f;

	/** shrinks a label when a translation is wider than its slot (never enlarges) */
	inline TSharedRef<SWidget> FitText(TSharedRef<SWidget> Content, EHorizontalAlignment HAlign = HAlign_Center)
	{
		return SNew(SScaleBox)
			.Stretch(EStretch::ScaleToFit)
			.StretchDirection(EStretchDirection::DownOnly)
			.HAlign(HAlign)
			.VAlign(VAlign_Center)
			[Content];
	}

	/** "Pioneer Toolkit 1.0.0" with the version from the .uplugin */
	inline FText TitleWithVersion()
	{
		FString Version;
		if (TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("PioneerToolkit")))
		{
			Version = Plugin->GetDescriptor().VersionName;
		}
		return FText::FromString(Version.IsEmpty() ? FString(TEXT("Pioneer Toolkit")) : FString::Printf(TEXT("Pioneer Toolkit %s"), *Version));
	}

	// drag lists (teleports, item favorites, favorite switches): number of rows whose middle is above the cursor (positions from the last drawn frame)
	inline int32 CountRowsAbove(const TArray<TSharedPtr<SWidget>>& Rows, float CursorY)
	{
		int32 Above = 0;
		for (const TSharedPtr<SWidget>& Row : Rows)
		{
			if (!Row.IsValid()) continue;
			const FGeometry& G = Row->GetPaintSpaceGeometry();
			if (G.GetAbsolutePosition().Y + G.GetAbsoluteSize().Y * 0.5f < CursorY) ++Above;
		}
		return Above;
	}

	// near the top / bottom edge of a list while dragging: scroll (faster the further out)
	inline void DragAutoScroll(const TSharedPtr<SScrollBox>& Scroll, float CursorY, float DeltaTime)
	{
		if (!Scroll.IsValid()) return;
		const FGeometry& Geo = Scroll->GetPaintSpaceGeometry();
		const float Top = Geo.GetAbsolutePosition().Y;
		const float Height = Geo.GetAbsoluteSize().Y;
		const float Edge = 30.f * FMath::Max(Geo.Scale, 0.01f);
		float Speed = 0.f;
		if (CursorY < Top + Edge) Speed = -FMath::Min((Top + Edge - CursorY) / Edge, 2.f);
		else if (CursorY > Top + Height - Edge) Speed = FMath::Min((CursorY - (Top + Height - Edge)) / Edge, 2.f);
		if (Speed == 0.f || Height <= 1.f) return;
		Scroll->SetScrollOffset(FMath::Clamp(Scroll->GetScrollOffset() + Speed * 400.f * DeltaTime, 0.f, Scroll->GetScrollOffsetOfEnd()));
	}

	// the dragged row is lit in the menu color (Accent), nullptr = back to normal
	template <typename KeyType>
	void SetDragRowLit(const TMap<KeyType, TWeakPtr<SBorder>>& Borders, const KeyType& Key, const FLinearColor* Accent)
	{
		if (const TWeakPtr<SBorder>* Border = Borders.Find(Key))
		{
			if (TSharedPtr<SBorder> B = Border->Pin()) B->SetBorderBackgroundColor(FSlateColor(Accent ? FMath::Lerp(PTStyle::ControlBg, *Accent, 0.35f) : PTStyle::ControlBg));
		}
	}

	// cursor height while the left button is held; false = released (also when the button-up went to another widget)
	inline bool GetDragCursorY(float& OutY)
	{
		FSlateApplication& App = FSlateApplication::Get();
		if (!App.GetPressedMouseButtons().Contains(EKeys::LeftMouseButton)) return false;
		OutY = App.GetCursorPos().Y;
		return true;
	}

	// Keys with the dragged row moved to where the cursor is (among the rows of Keys)
	template <typename KeyType>
	TArray<KeyType> PlaceDraggedRow(TArray<KeyType> Keys, const KeyType& Dragged, const TMap<KeyType, TSharedPtr<SWidget>>& Rows, float CursorY)
	{
		Keys.Remove(Dragged);
		TArray<TSharedPtr<SWidget>> Widgets;
		for (const KeyType& Key : Keys) Widgets.Add(Rows.FindRef(Key));
		Keys.Insert(Dragged, FMath::Clamp(CountRowsAbove(Widgets, CursorY), 0, Keys.Num()));
		return Keys;
	}

	/** rows without hover / selection look: the row draws itself (item grid, research lists) */
	/** check boxes of the lists: size inside of their line */
	constexpr float CheckBoxInner = 14.f;

	inline const FTableRowStyle& PlainRowStyle()
	{
		static FTableRowStyle PlainRow = []()
		{
			FTableRowStyle Style = FCoreStyle::Get().GetWidgetStyle<FTableRowStyle>("TableView.Row");
			const FSlateNoResource None;
			Style.SetEvenRowBackgroundBrush(None).SetOddRowBackgroundBrush(None)
				.SetEvenRowBackgroundHoveredBrush(None).SetOddRowBackgroundHoveredBrush(None)
				.SetActiveBrush(None).SetActiveHoveredBrush(None).SetInactiveBrush(None).SetInactiveHoveredBrush(None)
				.SetSelectorFocusedBrush(None);
			return Style;
		}();
		return PlainRow;
	}
}
