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

	/** a path for display without the user's own folders: C:/Users/<name>/AppData/Local/... -> %LOCALAPPDATA%/... */
	inline FString ShortPath(const FString& Path)
	{
		FString Full = FPaths::ConvertRelativePathToFull(Path);
		FPaths::NormalizeFilename(Full);
		FString Local = FPlatformMisc::GetEnvironmentVariable(TEXT("LOCALAPPDATA"));
		FPaths::NormalizeFilename(Local);
		if (!Local.IsEmpty() && Full.StartsWith(Local, ESearchCase::IgnoreCase)) return TEXT("%LOCALAPPDATA%") + Full.Mid(Local.Len());
		return Full;
	}

	/** rows without hover / selection look: the row draws itself (item grid, research lists) */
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
