#include "UI/SPTHud.h"
#include "UI/PTTheme.h"

#include "PTSubsystem.h"
#include "PTSessionStatsData.h"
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
#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h"
#include "Widgets/Layout/SBox.h"

#define LOCTEXT_NAMESPACE "PioneerToolkit"

TSharedRef<SWidget> SPTHud::MakeTimeItem(const FText& Label, TFunction<FText()> Value)
{
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
		[
			SNew(STextBlock).Text(Label).Font(PTStyle::FontOutlined(9, true)).ColorAndOpacity(FSlateColor(PTStyle::HudLabel))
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
			const FLinearColor Color = PTTheme::OnDark(S->GetSettings().Accent);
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

// ---------------------------------------------------------------- playtime popup (click on Session in the time bar)

namespace
{
	constexpr float ToastInTime = 0.22f;
	constexpr float ToastOutTime = 0.16f;
	constexpr double ToastShowSeconds = 5.0; // closes by itself after this, like a notification
	constexpr float GreetingInTime = 0.45f;
	constexpr float GreetingOutTime = 0.4f;
	constexpr double GreetingShowSeconds = 15.0;
	float ToastEaseOut(float T) { T = 1.f - FMath::Clamp(T, 0.f, 1.f); return 1.f - T * T * T; }
	/** 1:02:03 */
	FText FormatHms(int32 Seconds)
	{
		Seconds = FMath::Max(0, Seconds);
		return FText::FromString(FString::Printf(TEXT("%d:%02d:%02d"), Seconds / 3600, (Seconds / 60) % 60, Seconds % 60));
	}
	/** 4:05 below an hour, else 1:04:05 */
	FText FormatShort(int32 Seconds)
	{
		Seconds = FMath::Max(0, Seconds);
		return Seconds < 3600 ? FText::FromString(FString::Printf(TEXT("%d:%02d"), Seconds / 60, Seconds % 60)) : FormatHms(Seconds);
	}
}

FSlateColor SPTHud::BarBackground() const
{
	const APTSubsystem* S = Subsystem.Get();
	return FSlateColor(FLinearColor(0.f, 0.f, 0.f, S ? S->GetSettings().TimeBarBgOpacity : 0.45f));
}

TSharedRef<SWidget> SPTHud::MakeToastRow(const FText& Label, TFunction<FText()> Value)
{
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
		[
			SNew(STextBlock).Text(Label).Font(PTStyle::FontOutlined(9, true)).ColorAndOpacity(FSlateColor(PTStyle::HudLabel))
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(STextBlock).Font(PTStyle::FontOutlined(10, true)).ColorAndOpacity(FSlateColor(FLinearColor::White))
			.Text_Lambda([Value]() { return Value(); })
		];
}

TSharedRef<SWidget> SPTHud::MakePlaytimeToast()
{
	// texts are only read while the popup is drawn; collapsed = nothing is evaluated
	const auto Cell = [this](const FText& Label, TFunction<FText()> Value) -> SVerticalBox::FSlot::FSlotArguments
	{
		// the slot builders return a reference: moved out (slot arguments can not be copied)
		return MoveTemp(SVerticalBox::Slot().AutoHeight().Padding(0.f, 1.f)[MakeToastRow(Label, MoveTemp(Value))]);
	};
	return SAssignNew(Toast, SBox)
		.Visibility(EVisibility::Collapsed)
		// as wide as the time bar (wider only if the bar shows a single value and the texts need more room)
		.MinDesiredWidth_Lambda([this]() { return FOptionalSize(BarPart.IsValid() ? BarPart->GetDesiredSize().X : 0.f); })
		.RenderTransformPivot(FVector2D(0.5f, 0.f))
		[
			// same look as the time bar: black box, darkness from the time bar background slider, outlined text
			SNew(SBorder).BorderImage(PTStyle::White())
			.BorderBackgroundColor_Lambda([this]() { return BarBackground(); })
			.Padding(FMargin(12.f, 5.f, 12.f, 7.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
					[
						SNew(STextBlock).Text(LOCTEXT("ToastSaveTitle", "PLAYTIME OF THIS SAVE")).Font(PTStyle::FontOutlined(9, true))
						.ColorAndOpacity(FSlateColor(PTStyle::HudLabel))
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(STextBlock).Font(PTStyle::FontOutlined(15, true)).ColorAndOpacity(FSlateColor(FLinearColor::White))
						.Text_Lambda([this]() { const APTSubsystem* S = Subsystem.Get(); return FormatHms(S ? S->GetSavePlaySeconds() : 0); })
					]
					// whole Steam playtime of the game, same row (hidden without Steam, e.g. Epic)
					+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(14.f, 0.f, 0.f, 0.f)
					[
						SNew(SHorizontalBox)
						.Visibility_Lambda([this]() { return bSteamKnown ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
						[
							SNew(STextBlock).Text(LOCTEXT("ToastSteam", "STEAM")).Font(PTStyle::FontOutlined(9, true))
							.ColorAndOpacity(FSlateColor(PTStyle::HudLabel))
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							SNew(STextBlock).Font(PTStyle::FontOutlined(15, true)).ColorAndOpacity(FSlateColor(FLinearColor::White))
							.Text_Lambda([this]() { const APTSubsystem* S = Subsystem.Get(); return FormatHms(S ? S->GetSteamPlaySeconds() : 0); })
						]
					]
				]
				// 2 columns x 3 rows: times left, progress right
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 9.f, 0.f)
					[
						SNew(SVerticalBox)
						+ Cell(LOCTEXT("ToastSession", "Since loading"), [this]()
						{
							const APTSubsystem* S = Subsystem.Get();
							return FormatHms(S ? S->GetSessionPlaySeconds() : 0);
						})
						+ Cell(LOCTEXT("ToastLastSave", "Last saved"), [this]()
						{
							const APTSubsystem* S = Subsystem.Get();
							const float Ago = S ? S->GetSecondsSinceSave() : -1.f;
							return Ago < 0.f ? LOCTEXT("ToastNotYet", "not yet this session")
								: FText::Format(LOCTEXT("ToastAgo", "{0} ago"), FormatShort(FMath::FloorToInt(Ago)));
						})
						+ Cell(LOCTEXT("ToastAutosave", "Next autosave"), [this]()
						{
							const APTSubsystem* S = Subsystem.Get();
							const float Left = S ? S->GetSecondsToAutosave() : -1.f;
							return Left < 0.f ? LOCTEXT("ToastAutosaveOff", "off")
								: FText::Format(LOCTEXT("ToastIn", "in {0}"), FormatShort(FMath::CeilToInt(Left)));
						})
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).Padding(9.f, 0.f, 0.f, 0.f)
					[
						SNew(SVerticalBox)
						+ Cell(LOCTEXT("ToastPhase", "Phase"), [this]() { return StatPhase; })
						+ Cell(LOCTEXT("ToastMilestones", "Milestones"), [this]() { return StatMilestones; })
						+ Cell(LOCTEXT("ToastBuildings", "Buildings"), [this]() { return StatBuildings; })
					]
				]
				// this session in one line, and where the details are (a click on the popup opens Session statistics)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 5.f, 0.f, 0.f)
				[
					SNew(SHorizontalBox)
					// statistics switched off (World page): no line, a click does nothing
					.Visibility_Lambda([this]() { const APTSubsystem* MS = Subsystem.Get(); return MS && MS->GetStatsOn() ? EVisibility::Visible : EVisibility::Collapsed; })
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
					[
						SNew(STextBlock).Font(PTStyle::FontOutlined(9, true)).ColorAndOpacity(FSlateColor(FLinearColor::White))
						.Text_Lambda([this]() { return StatSession; })
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(STextBlock).Text(LOCTEXT("ToastStatsHint", "Click: statistics")).Font(PTStyle::FontOutlined(9, true))
						.ColorAndOpacity(FSlateColor(PTStyle::HudLabel))
					]
				]
			]
		];
}

TSharedRef<SWidget> SPTHud::MakeGreetingToast()
{
	// the look of the toolkit's toasts (black box, outlined text), a little more noticeable: a line on top and the title
	// in the menu color, larger centered text
	const auto AccentColor = [this]()
	{
		const APTSubsystem* S = Subsystem.Get();
		return FSlateColor(S ? PTTheme::OnDark(S->GetSettings().Accent) : PTStyle::DefaultAccent);
	};
	return SAssignNew(Greeting, SBorder)
		.Visibility(EVisibility::Collapsed)
		.RenderTransformPivot(FVector2D(0.5f, 0.f))
		.BorderImage(PTStyle::White())
		.BorderBackgroundColor(FSlateColor(FLinearColor(0.f, 0.f, 0.f, 0.72f)))
		.Padding(0.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SBox).HeightOverride(2.f)
				[
					SNew(SBorder).BorderImage(PTStyle::White()).BorderBackgroundColor_Lambda(AccentColor)
				]
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(20.f, 7.f, 20.f, 0.f)
			[
				SAssignNew(GreetingTitle, STextBlock).Font(PTStyle::FontOutlined(15, true))
				.ColorAndOpacity_Lambda(AccentColor)
				.Justification(ETextJustify::Center).WrapTextAt(460.f)
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(20.f, 2.f, 20.f, 9.f)
			[
				SAssignNew(GreetingBody, STextBlock).Font(PTStyle::FontOutlined(10, true))
				.ColorAndOpacity(FSlateColor(FLinearColor::White))
				.Justification(ETextJustify::Center).WrapTextAt(460.f)
			]
		];
}

void SPTHud::ShowGreeting(const FText& Title, const FText& Body)
{
	if (!Greeting.IsValid()) return;
	GreetingTitle->SetText(Title);
	GreetingBody->SetText(Body);
	bGreetingOpen = true;
	GreetingCloseAt = FPlatformTime::Seconds() + GreetingShowSeconds;
	if (GreetingAnim <= 0.f) ApplyGreetingVisual(); // shown at 0 opacity before the first frame moves it
	SetPreTick(true);
}

void SPTHud::ApplyGreetingVisual()
{
	if (GreetingAnim <= 0.f && !bGreetingOpen)
	{
		Greeting->SetVisibility(EVisibility::Collapsed);
		Greeting->SetRenderTransform(TOptional<FSlateRenderTransform>());
		return;
	}
	const float T = ToastEaseOut(GreetingAnim);
	Greeting->SetVisibility(EVisibility::HitTestInvisible);
	Greeting->SetRenderOpacity(T);
	// drops out from under the bar like the playtime popup, a little further
	Greeting->SetRenderTransform(FSlateRenderTransform(FScale2f(0.96f + 0.04f * T), FVector2f(0.f, -16.f * (1.f - T))));
}

SPTHud::~SPTHud()
{
	SetPreTick(false);
}

void SPTHud::SetPreTick(bool bOn)
{
	if (bOn == PreTickHandle.IsValid() || !FSlateApplication::IsInitialized()) return;
	if (bOn) PreTickHandle = FSlateApplication::Get().OnPreTick().AddSP(this, &SPTHud::OnSlatePreTick);
	else
	{
		FSlateApplication::Get().OnPreTick().Remove(PreTickHandle);
		PreTickHandle.Reset();
	}
}

bool SPTHud::HandleClickAt(const FVector2D& ScreenPos)
{
	APTSubsystem* S = Subsystem.Get();
	if (!S || !S->GetShowTimeBar() || !BarPart.IsValid()) return false;
	// a click on the open popup: Session statistics (2.0.1)
	if (bToastOpen && Toast.IsValid())
	{
		const FGeometry& TG = Toast->GetPaintSpaceGeometry();
		const FVector2D TL = TG.AbsoluteToLocal(ScreenPos);
		const FVector2D TS = TG.GetLocalSize();
		if (TS.X > 0.f && TL.X >= 0.f && TL.Y >= 0.f && TL.X <= TS.X && TL.Y <= TS.Y)
		{
			bToastOpen = false;
			SetPreTick(true); // fades out
			S->OpenSessionStats();
			return true;
		}
	}
	// the whole bar, a little larger, easier to hit
	const FGeometry& G = BarPart->GetPaintSpaceGeometry();
	const FVector2D Local = G.AbsoluteToLocal(ScreenPos);
	const FVector2D Size = G.GetLocalSize();
	if (Size.X <= 0.f || Local.X < -6.f || Local.Y < -6.f || Local.X > Size.X + 6.f || Local.Y > Size.Y + 6.f) return false;
	TogglePlaytime();
	return true;
}

void SPTHud::TogglePlaytime()
{
	bToastOpen = !bToastOpen;
	if (bToastOpen)
	{
		// the values that do not tick: read once now
		const APTSubsystem* S = Subsystem.Get();
		const APTSubsystem::FSaveStats Stats = S ? S->GetSaveStats() : APTSubsystem::FSaveStats();
		StatPhase = Stats.Phase.IsEmpty() ? FText::FromString(TEXT("-")) : Stats.Phase;
		StatMilestones = FText::AsNumber(Stats.Milestones);
		StatBuildings = FText::AsNumber(Stats.Buildings);
		// this session (2.0.1): built and sink points; joined client: the server's last answer (a new one is asked for)
		StatSession = FText::GetEmpty();
		if (APTSubsystem* MS = Subsystem.Get())
		{
			FPTStatsData Session;
			FPTStatsData Save;
			bool bNoServerMod = false;
			MS->RequestSessionStats();
			if (MS->GetSessionStats(Session, Save, bNoServerMod))
			{
				StatSession = FText::Format(LOCTEXT("ToastSessionStats", "This session: +{0} built, +{1} sink points"),
					FText::AsNumber(Session.Built), FText::AsNumber(Session.SinkPoints));
			}
		}
		bSteamKnown = S && S->GetSteamPlaySeconds() >= 0; // reads Steam's file the first time only
		ToastCloseAt = FPlatformTime::Seconds() + ToastShowSeconds;
		if (ToastAnim <= 0.f) ApplyToastVisual(); // shown at 0 opacity before the first frame moves it
	}
	SetPreTick(true);
}

void SPTHud::OnSlatePreTick(float DeltaTime)
{
	DeltaTime = FMath::Min(DeltaTime, 0.05f); // a hitch must not skip the animation
	if (bToastOpen && FPlatformTime::Seconds() >= ToastCloseAt) bToastOpen = false;
	const float Target = bToastOpen ? 1.f : 0.f;
	if (ToastAnim != Target)
	{
		ToastAnim = FMath::FInterpConstantTo(ToastAnim, Target, DeltaTime, 1.f / (bToastOpen ? ToastInTime : ToastOutTime));
		ApplyToastVisual();
	}

	if (bGreetingOpen && FPlatformTime::Seconds() >= GreetingCloseAt) bGreetingOpen = false;
	const float GreetingTarget = bGreetingOpen ? 1.f : 0.f;
	if (GreetingAnim != GreetingTarget)
	{
		GreetingAnim = FMath::FInterpConstantTo(GreetingAnim, GreetingTarget, DeltaTime, 1.f / (bGreetingOpen ? GreetingInTime : GreetingOutTime));
		ApplyGreetingVisual();
	}

	// both closed and faded out: nothing runs any more
	if (!bToastOpen && ToastAnim <= 0.f && !bGreetingOpen && GreetingAnim <= 0.f) SetPreTick(false);
	// open and arrived: only the close times above are checked until they go
}

void SPTHud::ApplyToastVisual()
{
	if (!Toast.IsValid()) return;
	if (ToastAnim <= 0.f && !bToastOpen)
	{
		Toast->SetVisibility(EVisibility::Collapsed);
		Toast->SetRenderTransform(TOptional<FSlateRenderTransform>());
		return;
	}
	const float T = ToastEaseOut(ToastAnim);
	Toast->SetVisibility(EVisibility::HitTestInvisible);
	Toast->SetRenderOpacity(T);
	// drops 10 px out from under the bar and grows from 96 % to full size
	Toast->SetRenderTransform(FSlateRenderTransform(FScale2f(0.96f + 0.04f * T), FVector2f(0.f, -10.f * (1.f - T))));
}

void SPTHud::Construct(const FArguments& InArgs)
{
	Subsystem = InArgs._Subsystem;
	// only the session value of the time bar takes clicks (playtime popup), everything else lets them through
	SetVisibility(EVisibility::SelfHitTestInvisible);

	const FLinearColor Green = PTStyle::Hex(51, 255, 51);
	const FLinearColor Red = PTStyle::Hex(255, 51, 51);

	ChildSlot
	[
		SNew(SOverlay)
		.Visibility(EVisibility::SelfHitTestInvisible)

		// time bar (top, middle): session, in-game, local; the playtime popup opens under it
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Top)
		.Padding(0.f, 6.f, 0.f, 0.f)
		[
			SNew(SVerticalBox)
			.Visibility(EVisibility::SelfHitTestInvisible)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[
			// a click anywhere on the bar (cursor shown, e.g. in a game window) opens the playtime popup; with the toolkit
			// menu open the menu lies above and passes its unused clicks on (HandleClickAt)
			SAssignNew(BarPart, SBorder)
			.Visibility_Lambda([this]()
			{
				const APTSubsystem* S = Subsystem.Get();
				return S && S->GetShowTimeBar() ? EVisibility::Visible : EVisibility::Collapsed;
			})
			.BorderImage(PTStyle::White())
			.BorderBackgroundColor_Lambda([this]() { return BarBackground(); })
			.Padding(FMargin(12.f, 3.f))
			.Cursor(EMouseCursor::Hand)
			.OnMouseButtonDown_Lambda([this](const FGeometry&, const FPointerEvent& E)
			{
				if (E.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
				TogglePlaytime();
				return FReply::Handled();
			})
			[
				SNew(SHorizontalBox)
				.Visibility(EVisibility::HitTestInvisible)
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
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 6.f, 0.f, 0.f)
			[
				MakePlaytimeToast()
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 6.f, 0.f, 0.f)
			[
				MakeGreetingToast()
			]
		]

		// game speed + fly indicator (left, middle)
		+ SOverlay::Slot()
		.HAlign(HAlign_Left)
		.VAlign(VAlign_Center)
		.Padding(15.f, 0.f, 0.f, 0.f)
		[
			SNew(SVerticalBox)
			.Visibility(EVisibility::HitTestInvisible)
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
				return FSlateColor(S ? PTTheme::OnDark(S->GetSettings().Accent) : FLinearColor::White);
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
