#include "UI/SPTGameButtons.h"
#include "UI/PTTheme.h"

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/PanelWidget.h"
#include "Components/WidgetSwitcher.h"
#include "Engine/World.h"
#include "UObject/UnrealType.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SCanvas.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#include "FGResearchTree.h"
#include "PTLog.h"
#include "PTSubsystem.h"
#include "PTPermissions.h"
#include "PTPerf.h"
#include "UI/PTStyle.h"

using namespace PTStyle;

namespace
{
	UObject* ReadObjectProp(const UObject* Obj, const TCHAR* Name)
	{
		if (!Obj) return nullptr;
		if (const FObjectPropertyBase* Prop = FindFProperty<FObjectPropertyBase>(Obj->GetClass(), Name))
		{
			return Prop->GetObjectPropertyValue_InContainer(Obj);
		}
		return nullptr;
	}

	/** True if the widget is really on screen: visible up to the window, active in every widget switcher, not faded out */
	bool IsShown(UWidget* Widget)
	{
		if (!Widget) return false;
		const TSharedPtr<SWidget> Slate = Widget->GetCachedWidget();
		if (!Slate.IsValid()) return false;
		const FVector2D Size = FVector2D(Slate->GetCachedGeometry().GetLocalSize());
		if (Size.X < 2.f || Size.Y < 2.f) return false;

		bool bReachedWindow = false;
		int32 Guard = 0;
		for (TSharedPtr<SWidget> It = Slate; It.IsValid() && Guard++ < 200; It = It->GetParentWidget())
		{
			if (!It->GetVisibility().IsVisible()) return false;
			if (It->Advanced_IsWindow()) { bReachedWindow = true; break; }
		}
		if (!bReachedWindow) return false;

		// UMG side: widget switchers keep inactive pages visible in Slate terms
		UWidget* Current = Widget;
		Guard = 0;
		while (Current && Guard++ < 200)
		{
			if (Current->GetRenderOpacity() < 0.05f) return false;
			if (UPanelWidget* Parent = Current->GetParent())
			{
				if (const UWidgetSwitcher* Switcher = Cast<UWidgetSwitcher>(Parent))
				{
					if (Switcher->GetActiveWidget() != Current) return false;
				}
				Current = Parent;
				continue;
			}
			// root of a widget tree: continue with the user widget that owns the tree
			const UWidgetTree* Tree = Cast<UWidgetTree>(Current->GetOuter());
			UUserWidget* Owner = Tree ? Cast<UUserWidget>(Tree->GetOuter()) : nullptr;
			Current = (Owner && Owner != Current) ? Owner : nullptr;
		}
		return true;
	}

	/** Slate only: has a size and every parent up to the window is visible (no UMG switcher / opacity checks) */
	bool IsOnScreen(UWidget* Widget)
	{
		const TSharedPtr<SWidget> Slate = Widget ? Widget->GetCachedWidget() : nullptr;
		if (!Slate.IsValid()) return false;
		const FVector2D Size = FVector2D(Slate->GetCachedGeometry().GetLocalSize());
		if (Size.X < 2.f || Size.Y < 2.f) return false;
		int32 Guard = 0;
		for (TSharedPtr<SWidget> It = Slate; It.IsValid() && Guard++ < 200; It = It->GetParentWidget())
		{
			if (!It->GetVisibility().IsVisible()) return false;
			if (It->Advanced_IsWindow()) return true;
		}
		return false;
	}

	/** First widget whose class name starts with Prefix, searched through nested user widgets too (Depth levels) */
	UWidget* FindWidgetByClassPrefix(UUserWidget* Root, const TCHAR* Prefix, const TCHAR* NotPrefix, int32 Depth)
	{
		if (!Root || !Root->WidgetTree || Depth < 0) return nullptr;
		UWidget* Found = nullptr;
		TArray<UUserWidget*> Nested;
		Root->WidgetTree->ForEachWidget([&](UWidget* W)
		{
			if (Found || !W) return;
			const FString ClassName = W->GetClass()->GetName();
			if (ClassName.StartsWith(Prefix) && !(NotPrefix && ClassName.StartsWith(NotPrefix))) { Found = W; return; }
			if (UUserWidget* User = Cast<UUserWidget>(W)) Nested.Add(User);
		});
		for (int32 i = 0; !Found && i < Nested.Num(); ++i) Found = FindWidgetByClassPrefix(Nested[i], Prefix, NotPrefix, Depth - 1);
		return Found;
	}

	/** value of an enum / byte property, -1 if there is none */
	int64 ReadEnumProp(const UObject* Obj, const TCHAR* Name)
	{
		if (!Obj) return -1;
		const FProperty* Prop = FindFProperty<FProperty>(Obj->GetClass(), Name);
		if (const FEnumProperty* EnumProp = CastField<FEnumProperty>(Prop))
		{
			return EnumProp->GetUnderlyingProperty()->GetSignedIntPropertyValue(EnumProp->ContainerPtrToValuePtr<void>(Obj));
		}
		if (const FByteProperty* ByteProp = CastField<FByteProperty>(Prop))
		{
			return ByteProp->GetPropertyValue_InContainer(Obj);
		}
		return -1;
	}

	/** Absolute rectangle of a widget converted into our own local space */
	bool GetLocalRect(UWidget* Widget, const FGeometry& Ours, FVector2D& OutPos, FVector2D& OutSize)
	{
		const TSharedPtr<SWidget> Slate = Widget ? Widget->GetCachedWidget() : nullptr;
		if (!Slate.IsValid()) return false;
		const FGeometry& Geo = Slate->GetCachedGeometry();
		OutPos = Ours.AbsoluteToLocal(FVector2D(Geo.GetAbsolutePosition()));
		OutSize = FVector2D(Geo.GetAbsoluteSize()) / FMath::Max(Ours.Scale, 0.01f);
		return true;
	}
}

void SPTGameButtons::Construct(const FArguments& InArgs)
{
	Subsystem = InArgs._Subsystem;
	SetVisibility(EVisibility::SelfHitTestInvisible);

	ChildSlot
	[
		SNew(SCanvas)
		.Visibility(EVisibility::SelfHitTestInvisible)
		+ SCanvas::Slot()
		.Position(TAttribute<FVector2D>::CreateLambda([this]() { return Targets[0].Position; }))
		.Size(TAttribute<FVector2D>::CreateLambda([this]() { return Targets[0].Size; }))
		[
			MakeButton(0)
		]
		+ SCanvas::Slot()
		.Position(TAttribute<FVector2D>::CreateLambda([this]() { return Targets[1].Position; }))
		.Size(TAttribute<FVector2D>::CreateLambda([this]() { return Targets[1].Size; }))
		[
			MakeButton(1)
		]
		+ SCanvas::Slot()
		.Position(TAttribute<FVector2D>::CreateLambda([this]() { return TreeTarget.Position; }))
		.Size(TAttribute<FVector2D>::CreateLambda([this]() { return TreeTarget.Size; }))
		[
			MakeTreeButton()
		]
		+ SCanvas::Slot()
		.Position(TAttribute<FVector2D>::CreateLambda([this]() { return BlueprintTarget.Position; }))
		.Size(TAttribute<FVector2D>::CreateLambda([this]() { return BlueprintTarget.Size; }))
		[
			MakeBlueprintButton()
		]
	];
}

TSharedRef<SWidget> SPTGameButtons::MakeBlueprintButton()
{
	return SNew(SBox)
		.Visibility_Lambda([this]() { return BlueprintTarget.bVisible ? EVisibility::Visible : EVisibility::Collapsed; })
		[
			SNew(SBorder)
			.BorderImage(White())
			.BorderBackgroundColor(FSlateColor(Fixed::WindowOutline))
			.Padding(1.f)
			[
				SNew(SButton)
				.ButtonStyle(&Fixed::DarkButton())
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				.ContentPadding(FMargin(8.f, 0.f))
				.ToolTipText(NSLOCTEXT("PioneerToolkit", "BpTabReloadTip", "Loads blueprint files you copied into the world's blueprint folder while playing"))
				.OnClicked_Lambda([this]()
				{
					if (APTSubsystem* S = Subsystem.Get())
					{
						BlueprintResult = S->ReloadBlueprints();
						BlueprintResultTime = FPlatformTime::Seconds();
						UE_LOG(LogPioneerToolkit, Display, TEXT("Build menu: %s"), *BlueprintResult.ToString());
					}
					return FReply::Handled();
				})
				[
					SNew(SScaleBox)
					.Stretch(EStretch::ScaleToFit)
					.StretchDirection(EStretchDirection::DownOnly)
					[
						SNew(STextBlock)
						.Font(Font(13, true))
						.ColorAndOpacity_Lambda([this]()
						{
							const APTSubsystem* S = Subsystem.Get();
							return FSlateColor(S ? PTTheme::OnDark(const_cast<APTSubsystem*>(S)->GetSettings().Accent) : FLinearColor::White);
						})
						.Text_Lambda([this]()
						{
							if (FPlatformTime::Seconds() - BlueprintResultTime < 3.0) return BlueprintResult;
							return NSLOCTEXT("PioneerToolkit", "BpTabReload", "Load new blueprints");
						})
					]
				]
			]
		];
}

void SPTGameButtons::TickBlueprintButton(const FGeometry& AllottedGeometry)
{
	FTarget& T = BlueprintTarget;
	T.bVisible = false;
	APTSubsystem* S = Subsystem.Get();
	if (!S || !S->GetWorld() || S->GetWorld()->GetNetMode() == NM_Client) return; // clients get blueprints from the host
	if (!S->GetBlueprintTabButton()) return; // switched off in the toolkit

	// the build menu on screen
	UUserWidget* BuildMenu = nullptr;
	for (const TWeakObjectPtr<UUserWidget>& Weak : S->GetGameUIWidgetsOfKind(2))
	{
		if (IsOnScreen(Weak.Get())) { BuildMenu = Weak.Get(); break; }
	}

	// Blueprints tab: the game's mode (Builder 0, Customizer 1, Blueprints 2) or its blueprint page on screen
	const int64 Mode = ReadEnumProp(BuildMenu, TEXT("mBuildMenuMode"));
	bool bPageShown = false;
	for (const TWeakObjectPtr<UUserWidget>& Weak : S->GetGameUIWidgetsOfKind(3))
	{
		if (IsShown(Weak.Get())) { bPageShown = true; break; }
	}
	// (the page check alone flickers while the tabs slide, the mode is reliable: 2 = Blueprints, seen in the log)
	const bool bBlueprintTab = BuildMenu && (Mode == 2 || (Mode < 0 && bPageShown));

	// the tab bar (Widget_SlidingTabs): the build menu's mTabs, else searched in its widgets
	UWidget* Tabs = nullptr;
	if (BuildMenu)
	{
		Tabs = Cast<UWidget>(ReadObjectProp(BuildMenu, TEXT("mTabs")));
		if (!Tabs || !IsOnScreen(Tabs))
		{
			if (UWidget* Found = FindWidgetByClassPrefix(BuildMenu, TEXT("Widget_SlidingTabs"), TEXT("Widget_SlidingTabs_Button"), 3)) Tabs = Found;
		}
	}
	FVector2D BarPos(0.f), BarSize(0.f);
	const bool bBar = Tabs && GetLocalRect(Tabs, AllottedGeometry, BarPos, BarSize);

	// right edge of the last tab: every tab button the bar has, so tabs added by other mods count too
	float Right = -1.f, Top = BarPos.Y, Height = 0.f;
	int32 TabCount = 0;
	auto TakeRect = [&](UWidget* W)
	{
		FVector2D P, Sz;
		if (!IsOnScreen(W) || !GetLocalRect(W, AllottedGeometry, P, Sz)) return;
		++TabCount;
		if (P.X + Sz.X > Right) { Right = P.X + Sz.X; Top = P.Y; Height = Sz.Y; }
	};
	if (bBlueprintTab && bBar)
	{
		if (const FArrayProperty* Arr = FindFProperty<FArrayProperty>(Tabs->GetClass(), TEXT("mButtons")))
		{
			if (const FObjectPropertyBase* Inner = CastField<FObjectPropertyBase>(Arr->Inner))
			{
				FScriptArrayHelper Helper(Arr, Arr->ContainerPtrToValuePtr<void>(Tabs));
				for (int32 i = 0; i < Helper.Num(); ++i) TakeRect(Cast<UWidget>(Inner->GetObjectPropertyValue(Helper.GetRawPtr(i))));
			}
		}
		if (Right < 0.f)
		{
			// no button list: the box the tabs sit in, else the whole tab widget
			TakeRect(Cast<UWidget>(ReadObjectProp(Tabs, TEXT("mHorizontalBox"))));
			if (Right < 0.f) { Right = BarPos.X + BarSize.X * 0.5f; Top = BarPos.Y; Height = FMath::Min(BarSize.Y, 50.f); }
		}
	}

	// log only when the Blueprints tab is open but the button can't be placed (once per change)
	const FString State = FString::Printf(TEXT("open %d, mode %lld, bar %s (%s, %.0f x %.0f at %.0f/%.0f), tabs %d, last tab ends at %.0f"),
		BuildMenu ? 1 : 0, Mode, Tabs ? *Tabs->GetClass()->GetName() : TEXT("none"), Tabs && Tabs->GetCachedWidget().IsValid() ? TEXT("slate ok") : TEXT("no slate"),
		BarSize.X, BarSize.Y, BarPos.X, BarPos.Y, TabCount, Right);
	if (bBlueprintTab && (!bBar || Right < 0.f) && State != LastBlueprintState)
	{
		LastBlueprintState = State;
		UE_LOG(LogPioneerToolkit, Display, TEXT("Build menu blueprint button: %s"), *State);
	}

	if (!bBlueprintTab || !bBar || Right < 0.f) return;
	if (Height < 8.f) Height = FMath::Clamp(BarSize.Y, 30.f, 50.f);

	const float Gap = 8.f;
	const float Want = 240.f;
	float BarRight = BarPos.X + BarSize.X;
	if (BarRight - (Right + Gap) < 140.f)
	{
		// the tab widget may only be as wide as its tabs: use the build menu's window (minus room for its X button)
		for (TFieldIterator<FObjectPropertyBase> It(BuildMenu->GetClass()); It; ++It)
		{
			UWidget* W = Cast<UWidget>(It->GetObjectPropertyValue_InContainer(BuildMenu));
			if (!W || !W->GetClass()->GetName().StartsWith(TEXT("Widget_Window"))) continue;
			FVector2D WinPos, WinSize;
			if (IsOnScreen(W) && GetLocalRect(W, AllottedGeometry, WinPos, WinSize))
			{
				BarRight = FMath::Max(BarRight, WinPos.X + WinSize.X - 90.f);
			}
			break;
		}
	}
	const float Free = BarRight - (Right + Gap);
	if (Free >= 140.f || BarSize.X < 8.f)
	{
		// in the free part of the bar, right after the last tab
		T.Size = FVector2D(BarSize.X < 8.f ? Want : FMath::Min(Want, Free), Height);
		T.Position = FVector2D(Right + Gap, Top);
	}
	else
	{
		// bar full of tabs: right end of the bar, just above it, so no tab is covered
		T.Size = FVector2D(Want, FMath::Min(Height, 36.f));
		T.Position = FVector2D(BarRight - Want, BarPos.Y - T.Size.Y - 4.f);
	}
	T.bVisible = true;
}

TSharedRef<SWidget> SPTGameButtons::MakeTreeButton()
{
	return SNew(SBox)
		.Visibility_Lambda([this]() { return TreeTarget.bVisible ? EVisibility::Visible : EVisibility::Collapsed; })
		[
			SNew(SBorder)
			.BorderImage(White())
			.BorderBackgroundColor(FSlateColor(Fixed::WindowOutline))
			.Padding(1.f)
			[
				SNew(SButton)
				.ButtonStyle(&Fixed::DarkButton())
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				.ContentPadding(FMargin(8.f, 0.f))
				.ToolTipText(NSLOCTEXT("PioneerToolkit", "MamUnlockTreeTip", "Unlocks this research tree as if you had found its item"))
				.OnClicked_Lambda([this]()
				{
					APTSubsystem* S = Subsystem.Get();
					UClass* Tree = TreeShown.Get();
					if (S && Tree)
					{
						TreeResult = S->UnlockResearchTree(Tree);
						TreeResultTime = FPlatformTime::Seconds();
					}
					return FReply::Handled();
				})
				[
					SNew(SScaleBox)
					.Stretch(EStretch::ScaleToFit)
					.StretchDirection(EStretchDirection::DownOnly)
					[
						SNew(STextBlock)
						.Font(Font(13, true))
						.ColorAndOpacity_Lambda([this]()
						{
							const APTSubsystem* S = Subsystem.Get();
							return FSlateColor(S ? PTTheme::OnDark(const_cast<APTSubsystem*>(S)->GetSettings().Accent) : FLinearColor::White);
						})
						.Text_Lambda([this]()
						{
							if (FPlatformTime::Seconds() - TreeResultTime < 2.5) return TreeResult;
							return NSLOCTEXT("PioneerToolkit", "MamUnlockTree", "Unlock research tree");
						})
					]
				]
			]
		];
}

void SPTGameButtons::TickTreeButton(const FGeometry& AllottedGeometry)
{
	FTarget& T = TreeTarget;
	const bool bShowingResult = FPlatformTime::Seconds() - TreeResultTime < 2.5;
	T.bVisible = false;
	APTSubsystem* S = Subsystem.Get();
	if (!S || !S->GetUnlockButtons() || S->IsPermDenied(EPTPerm::Unlock)) return; // switched off in the toolkit

	for (const TWeakObjectPtr<UUserWidget>& Weak : S->GetGameUIWidgetsOfKind(4))
	{
		UUserWidget* Grid = Weak.Get();
		if (!IsOnScreen(Grid)) continue;
		UClass* Tree = Cast<UClass>(ReadObjectProp(Grid, TEXT("SelectedResearchTree")));
		// locked tree only; after the click it stays a moment to show the result, then the game's own buttons take over
		const bool bLocked = Tree && S->IsResearchTreeLocked(Tree);
		if (!bLocked && !(bShowingResult && Tree == TreeShown.Get())) continue;

		// top left corner of the visible tree area: the grid itself moves when the tree is dragged / zoomed,
		// so take the first parent that clips (the frame the tree is seen through)
		TSharedPtr<SWidget> Area = Grid->GetCachedWidget();
		int32 Guard = 0;
		for (TSharedPtr<SWidget> It = Area; It.IsValid() && Guard++ < 30; It = It->GetParentWidget())
		{
			if (It->Advanced_IsWindow()) break;
			if (It->GetClipping() != EWidgetClipping::Inherit && It->GetCachedGeometry().GetLocalSize().X > 200.f) { Area = It; break; }
		}
		if (!Area.IsValid()) continue;
		const FGeometry& Geo = Area->GetCachedGeometry();
		const FVector2D AreaPos = AllottedGeometry.AbsoluteToLocal(FVector2D(Geo.GetAbsolutePosition()));
		const FVector2D AreaSize = FVector2D(Geo.GetAbsoluteSize()) / FMath::Max(AllottedGeometry.Scale, 0.01f);

		const FString State = FString::Printf(TEXT("tree %s %s, button area %s %.0f x %.0f at %.0f/%.0f"),
			*Tree->GetName(), bLocked ? TEXT("locked") : TEXT("just unlocked"), *Area->GetType().ToString(), AreaSize.X, AreaSize.Y, AreaPos.X, AreaPos.Y);
		if (State != LastTreeState)
		{
			LastTreeState = State;
			UE_LOG(LogPioneerToolkit, Display, TEXT("MAM: %s"), *State);
		}

		TreeShown = Tree;
		T.Size = FVector2D(FMath::Min(260.f, FMath::Max(AreaSize.X - 24.f, 120.f)), 40.f);
		T.Position = AreaPos + FVector2D(12.f, 12.f);
		T.bVisible = true;
		return;
	}
}

UClass* SPTGameButtons::GetSchematic(int32 Kind) const
{
	const UUserWidget* Game = Targets[Kind].GameWidget.Get();
	if (!Game) return nullptr;
	if (Kind == 1)
	{
		UClass* Selected = Cast<UClass>(ReadObjectProp(Game, TEXT("mSelectedSchematic")));
		return Selected ? Selected : Cast<UClass>(ReadObjectProp(Game, TEXT("mActiveSchematic")));
	}
	return Cast<UClass>(ReadObjectProp(Game, TEXT("mSchematic")));
}

bool SPTGameButtons::IsUnlocked(int32 Kind) const
{
	const APTSubsystem* S = Subsystem.Get();
	UClass* Schematic = GetSchematic(Kind);
	return S && Schematic && S->IsSchematicUnlocked(Schematic);
}

FReply SPTGameButtons::OnClicked(int32 Kind)
{
	APTSubsystem* S = Subsystem.Get();
	UClass* Schematic = GetSchematic(Kind);
	if (S && Schematic)
	{
		LastResult = IsUnlocked(Kind) ? S->UnresearchSchematic(Schematic) : S->UnlockSchematic(Schematic);
		LastResultTime = FPlatformTime::Seconds();
		UE_LOG(LogPioneerToolkit, Display, TEXT("%s"), *LastResult.ToString());
	}
	return FReply::Handled();
}

TSharedRef<SWidget> SPTGameButtons::MakeButton(int32 Kind)
{
	return SNew(SBox)
		.Visibility_Lambda([this, Kind]() { return Targets[Kind].bVisible ? EVisibility::Visible : EVisibility::Collapsed; })
		[
			SNew(SBorder)
			.BorderImage(White())
			.BorderBackgroundColor(FSlateColor(Fixed::WindowOutline))
			.Padding(1.f)
			[
				SNew(SButton)
				.ButtonStyle(&Fixed::DarkButton())
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				.OnClicked_Lambda([this, Kind]() { return OnClicked(Kind); })
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
					[
						SNew(STextBlock)
						.Font(Font(13, true))
						.ColorAndOpacity_Lambda([this, Kind]()
						{
							if (IsUnlocked(Kind)) return FSlateColor(FLinearColor(1.f, 0.35f, 0.3f));
							const APTSubsystem* S = Subsystem.Get();
							return FSlateColor(S ? PTTheme::OnDark(const_cast<APTSubsystem*>(S)->GetSettings().Accent) : FLinearColor::White);
						})
						.Text_Lambda([this, Kind]()
						{
							if (FPlatformTime::Seconds() - LastResultTime < 2.5) return LastResult;
							if (IsUnlocked(Kind)) return FText::FromString(Kind == 1 ? TEXT("Unresearch milestone") : TEXT("Unresearch"));
							return FText::FromString(Kind == 1 ? TEXT("Unlock milestone") : TEXT("Unlock research"));
						})
					]
				]
			]
		];
}

void SPTGameButtons::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	PTPerf::FScope PerfScope(PTPerf::GameButtons);
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);

	TickBlueprintButton(AllottedGeometry);
	TickTreeButton(AllottedGeometry);

	APTSubsystem* S = Subsystem.Get();
	for (int32 Kind = 0; Kind < 2; ++Kind)
	{
		FTarget& T = Targets[Kind];
		T.bVisible = false;
		if (!S || !S->GetUnlockButtons() || S->IsPermDenied(EPTPerm::Unlock)) continue; // switched off in the toolkit

		for (const TWeakObjectPtr<UUserWidget>& Weak : S->GetGameUIWidgets(Kind == 1))
		{
			UUserWidget* Game = Weak.Get();
			if (!Game || !IsShown(Game)) continue;
			if (Kind == 0 && S->HasMamButtonInjected(Game)) continue; // our button is inside the box

			T.GameWidget = Game;
			if (!GetSchematic(Kind)) continue;

			FVector2D Pos, Size;
			if (Kind == 0)
			{
				// MAM: left of the node info box, top aligned. The box is a popup that swallows clicks in its whole area
				// (also the empty part below it), so our button has to stay outside of it.
				if (!GetLocalRect(Game, AllottedGeometry, Pos, Size)) continue;
				T.Size = FVector2D(260.f, 46.f);
				T.Position = FVector2D(Pos.X - T.Size.X - 8.f, Pos.Y);
			}
			else
			{
				// HUB: left of the big "Select Milestone" button
				UWidget* Select = Cast<UWidget>(ReadObjectProp(Game, TEXT("BPW_Hub_SelectMilestoneButton")));
				FVector2D GamePos, GameSize;
				const bool bHaveGame = GetLocalRect(Game, AllottedGeometry, GamePos, GameSize);
				if (IsShown(Select) && GetLocalRect(Select, AllottedGeometry, Pos, Size))
				{
					// centered in the free space between the left edge of the cost panel and the big button
					float Left = Pos.X - 400.f;
					FVector2D CostPos, CostSize;
					UWidget* Cost = Cast<UWidget>(ReadObjectProp(Game, TEXT("mCostContainer")));
					if (Cost && GetLocalRect(Cost, AllottedGeometry, CostPos, CostSize) && CostPos.X < Pos.X) Left = CostPos.X;
					const float Gap = Pos.X - Left;
					T.Size = FVector2D(FMath::Clamp(Gap - 60.f, 180.f, 330.f), FMath::Clamp(Size.Y * 0.45f, 46.f, 64.f));
					T.Position = FVector2D(Left + (Gap - T.Size.X) * 0.5f, Pos.Y + (Size.Y - T.Size.Y) * 0.5f);
					// remember the spot relative to the HUB window, the "Active Milestone" tab uses the same one
					if (bHaveGame)
					{
						HubOffset = T.Position - GamePos;
						HubSize = T.Size;
						bHaveHubOffset = true;
					}
				}
				else if (bHaveHubOffset && bHaveGame)
				{
					T.Size = HubSize;
					T.Position = GamePos + HubOffset;
				}
				else
				{
					// other tab: next to the cost row
					UWidget* Anchor = Cast<UWidget>(ReadObjectProp(Game, TEXT("mCostContainer")));
					if (!IsShown(Anchor) || !GetLocalRect(Anchor, AllottedGeometry, Pos, Size)) continue;
					T.Size = FVector2D(330.f, 46.f);
					T.Position = FVector2D(Pos.X + Size.X - T.Size.X - 12.f, Pos.Y + Size.Y - T.Size.Y - 6.f);
				}
			}
			T.bVisible = true;
			break;
		}

	}
}
