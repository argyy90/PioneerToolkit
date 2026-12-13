#include "UI/SPTGameButtons.h"

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/PanelWidget.h"
#include "Components/WidgetSwitcher.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SCanvas.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#include "PTLog.h"
#include "PTSubsystem.h"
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
	];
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
			.BorderBackgroundColor(FSlateColor(WindowOutline))
			.Padding(1.f)
			[
				SNew(SButton)
				.ButtonStyle(&DarkButton())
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
							return FSlateColor(S ? const_cast<APTSubsystem*>(S)->GetSettings().Accent : FLinearColor::White);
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

	APTSubsystem* S = Subsystem.Get();
	for (int32 Kind = 0; Kind < 2; ++Kind)
	{
		FTarget& T = Targets[Kind];
		const bool bWasVisible = T.bVisible;
		T.bVisible = false;
		if (!S) continue;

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

		if (T.bVisible && !bWasVisible)
		{
			if (UUserWidget* Game = T.GameWidget.Get())
			{
				S->DumpGameUIOnce(Game);
				UE_LOG(LogPioneerToolkit, Display, TEXT("%s button shown at %.0f,%.0f"), Kind == 1 ? TEXT("HUB") : TEXT("MAM"), T.Position.X, T.Position.Y);
			}
		}
	}
}
