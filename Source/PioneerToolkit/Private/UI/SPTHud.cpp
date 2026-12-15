#include "UI/SPTHud.h"

#include "PTSubsystem.h"
#include "UI/PTStyle.h"

#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "CoreGlobals.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/SLeafWidget.h"
#include "Rendering/DrawElements.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/PlayerController.h"

#define LOCTEXT_NAMESPACE "PioneerToolkit"

TSharedRef<SWidget> SPTHud::MakeTimeItem(const FText& Label, TFunction<FText()> Value)
{
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
		[
			SNew(STextBlock).Text(Label).Font(PTStyle::FontOutlined(9, true)).ColorAndOpacity(FSlateColor(PTStyle::Hex(170, 170, 170)))
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(STextBlock).Font(PTStyle::FontOutlined(12, true)).ColorAndOpacity(FSlateColor(FLinearColor::White))
			.Text_Lambda([Value]() { return Value(); })
		]
	;
}

namespace
{
	/** corner brackets around the part the mass upgrade tool points at */
	class SPTToolMarker : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SPTToolMarker) {}
		SLATE_END_ARGS()

		void Construct(const FArguments&, TWeakObjectPtr<APTSubsystem> InSubsystem) { Subsystem = InSubsystem; }
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
		virtual bool ComputeVolatility() const override { return true; }

		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& Culling,
			FSlateWindowElementList& Out, int32 LayerId, const FWidgetStyle& Style, bool bParentEnabled) const override
		{
			const APTSubsystem* S = Subsystem.Get();
			FVector Hit;
			const AActor* Target = S ? S->GetUpgradeToolTarget(Hit) : nullptr;
			APlayerController* PC = S ? S->GetLocalPlayerController() : nullptr;
			if (!Target || !PC) return LayerId;

			// small fixed box around the crosshair (the point the tool hits)
			(void)Hit;
			const FVector2f Size = G.GetLocalSize();
			const FVector2f Center = Size * 0.5f;
			const FVector2f Half(42.f, 42.f);
			const FVector2f Min = Center - Half;
			const FVector2f Max = Center + Half;
			const float Len = 14.f;
			const FLinearColor Color = S->GetSettings().Accent;
			auto Corner = [&](FVector2f P, float Dx, float Dy)
			{
				TArray<FVector2f> Points = { P + FVector2f(Dx * Len, 0.f), P, P + FVector2f(0.f, Dy * Len) };
				FSlateDrawElement::MakeLines(Out, LayerId, G.ToPaintGeometry(), Points, ESlateDrawEffect::None, FLinearColor(0.f, 0.f, 0.f, 0.7f), true, 5.f);
				FSlateDrawElement::MakeLines(Out, LayerId + 1, G.ToPaintGeometry(), Points, ESlateDrawEffect::None, Color, true, 2.5f);
			};
			Corner(Min, 1.f, 1.f);
			Corner(FVector2f(Max.X, Min.Y), -1.f, 1.f);
			Corner(FVector2f(Min.X, Max.Y), 1.f, -1.f);
			Corner(Max, -1.f, -1.f);
			return LayerId + 2;
		}

	private:
		TWeakObjectPtr<APTSubsystem> Subsystem;
	};
}

TSharedRef<SWidget> SPTHud::MakeTimePart(int32 Part, TSharedRef<SWidget> Item)
{
	// one value of the time bar: hidden when turned off in the menu, gap only after a shown value
	return SNew(SBox)
		.Visibility_Lambda([this, Part]()
		{
			const APTSubsystem* S = Subsystem.Get();
			return !S || S->IsTimeBarPartShown(Part) ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
		})
		.Padding_Lambda([this, Part]()
		{
			const APTSubsystem* S = Subsystem.Get();
			bool bBefore = false;
			for (int32 i = 0; i < Part; ++i) bBefore |= !S || S->IsTimeBarPartShown(i);
			return FMargin(bBefore ? 18.f : 0.f, 0.f, 0.f, 0.f);
		})
		[
			Item
		];
}

void SPTHud::Construct(const FArguments& InArgs)
{
	Subsystem = InArgs._Subsystem;
	SetVisibility(EVisibility::HitTestInvisible);

	const FLinearColor Green = PTStyle::Hex(51, 255, 51);
	const FLinearColor Red = PTStyle::Hex(255, 51, 51);

	ChildSlot
	[
		SNew(SOverlay)
		.Visibility(EVisibility::HitTestInvisible)

		// time bar (top, middle): session, in-game, local
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Top)
		.Padding(0.f, 6.f, 0.f, 0.f)
		[
			SNew(SBorder)
			.Visibility_Lambda([this]()
			{
				const APTSubsystem* S = Subsystem.Get();
				return S && S->GetShowTimeBar() ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
			})
			.BorderImage(PTStyle::White())
			.BorderBackgroundColor_Lambda([this]()
			{
				const APTSubsystem* S = Subsystem.Get();
				return FSlateColor(FLinearColor(0.f, 0.f, 0.f, S ? S->GetSettings().TimeBarBgOpacity : 0.45f));
			})
			.Padding(FMargin(12.f, 3.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[MakeTimePart(0, MakeTimeItem(LOCTEXT("HudSession", "SESSION"), []()
				{
					// since the game was started
					const int32 Total = FMath::FloorToInt(FPlatformTime::Seconds() - GStartTime);
					return FText::FromString(FString::Printf(TEXT("%d:%02d:%02d"), Total / 3600, (Total / 60) % 60, Total % 60));
				}))]
				+ SHorizontalBox::Slot().AutoWidth()[MakeTimePart(1, MakeTimeItem(LOCTEXT("HudIngame", "IN-GAME"), [this]()
				{
					const APTSubsystem* S = Subsystem.Get();
					const int32 Minutes = S ? FMath::FloorToInt(S->GetTimeOfDayHours() * 60.f) : 0;
					return FText::FromString(FString::Printf(TEXT("%02d:%02d"), (Minutes / 60) % 24, Minutes % 60));
				}))]
				+ SHorizontalBox::Slot().AutoWidth()[MakeTimePart(2, MakeTimeItem(LOCTEXT("HudLocal", "LOCAL"), []()
				{
					return FText::FromString(FDateTime::Now().ToString(TEXT("%H:%M:%S")));
				}))]
			]
		]

		// game speed + fly indicator (left, middle)
		+ SOverlay::Slot()
		.HAlign(HAlign_Left)
		.VAlign(VAlign_Center)
		.Padding(15.f, 0.f, 0.f, 0.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)
			[
				SNew(STextBlock)
				.Font(PTStyle::FontOutlined(16))
				.ColorAndOpacity(FSlateColor(PTStyle::Hex(255, 200, 60)))
				.Visibility_Lambda([this]()
				{
					const APTSubsystem* S = Subsystem.Get();
					return S && S->GetShowGameSpeedHud() && S->IsGameSpeedActive() ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
				})
				.Text_Lambda([this]()
				{
					const APTSubsystem* S = Subsystem.Get();
					return FText::Format(NSLOCTEXT("PioneerToolkit", "T_GameSpeedHud", "Game speed {0}x"), FText::FromString(FString::Printf(TEXT("%g"), S ? S->GetGameSpeed() : 1.f)));
				})
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
			SNew(SVerticalBox)
			.Visibility_Lambda([this]()
			{
				const APTSubsystem* S = Subsystem.Get();
				return S && S->GetShowFlyHud() ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
			})
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock)
				.Text(LOCTEXT("HudFly", "!Fly"))
				.Font(PTStyle::FontOutlined(16))
				.ColorAndOpacity_Lambda([this, Green, Red]()
				{
					const APTSubsystem* S = Subsystem.Get();
					return FSlateColor(S && S->IsFlyEnabled() ? Green : Red);
				})
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock)
				.Font(PTStyle::FontOutlined(16))
				.Text_Lambda([this]()
				{
					const APTSubsystem* S = Subsystem.Get();
					const FPTFlyPreset* P = S ? S->GetActiveFlyPreset() : nullptr;
					return P ? P->GetDisplayLabel() : FText::GetEmpty();
				})
				.ColorAndOpacity_Lambda([this]()
				{
					const APTSubsystem* S = Subsystem.Get();
					const FPTFlyPreset* P = S ? S->GetActiveFlyPreset() : nullptr;
					return FSlateColor(P ? P->Color : FLinearColor::White);
				})
			]
			]
		]

		// marker on the part the mass upgrade tool points at
		+ SOverlay::Slot()
		[
			SNew(SPTToolMarker, Subsystem).Visibility(EVisibility::HitTestInvisible)
		]

		// mass upgrade tool in hand
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Bottom)
		.Padding(0.f, 0.f, 0.f, 150.f)
		[
			SNew(STextBlock)
			.Font(PTStyle::FontOutlined(11, true))
			.ColorAndOpacity_Lambda([this]()
			{
				const APTSubsystem* S = Subsystem.Get();
				return FSlateColor(S ? S->GetSettings().Accent : FLinearColor::White);
			})
			.Visibility_Lambda([this]()
			{
				const APTSubsystem* S = Subsystem.Get();
				return S && !S->GetUpgradeToolHint().IsEmpty() ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
			})
			.Text_Lambda([this]()
			{
				const APTSubsystem* S = Subsystem.Get();
				return S ? S->GetUpgradeToolHint() : FText::GetEmpty();
			})
		]

		// FPS
		+ SOverlay::Slot()
		.HAlign(HAlign_Right)
		.VAlign(VAlign_Top)
		.Padding(0.f, 8.f, 14.f, 0.f)
		[
			SNew(STextBlock)
			.Font(PTStyle::FontOutlined(12))
			.ColorAndOpacity(FSlateColor(PTStyle::Hex(149, 220, 60)))
			.Visibility_Lambda([this]()
			{
				const APTSubsystem* S = Subsystem.Get();
				return S && S->GetShowFps() ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
			})
			.Text_Lambda([this]()
			{
				const APTSubsystem* S = Subsystem.Get();
				return FText::Format(LOCTEXT("HudFps", "{0} FPS"), FText::AsNumber(S ? FMath::RoundToInt(S->GetFps()) : 0));
			})
		]
	];
}

#undef LOCTEXT_NAMESPACE
