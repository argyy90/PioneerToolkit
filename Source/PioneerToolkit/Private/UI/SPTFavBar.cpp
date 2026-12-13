#include "UI/SPTFavBar.h"

#include "Framework/Application/SlateApplication.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#include "PTSubsystem.h"
#include "Resources/FGItemDescriptor.h"
#include "UI/PTStyle.h"

using namespace PTStyle;

namespace
{
	constexpr float IconSize = 40.f;
	constexpr float ButtonSize = IconSize + 8.f; // icon + padding + outline
}

// ---------------------------------------------------------------- base

FPTSettings* SPTFloatingBar::GetSet() const
{
	APTSubsystem* S = Subsystem.Get();
	return S ? &S->GetSettings() : nullptr;
}

FLinearColor SPTFloatingBar::GetAccent() const
{
	const FPTSettings* Set = GetSet();
	return Set ? Set->Accent : Hex(0, 210, 225);
}

bool SPTFloatingBar::IsVertical() const
{
	const FPTSettings* Set = GetSet();
	return Set && Set->*Bar.Vertical;
}

void SPTFloatingBar::ShowResult(const FText& Text)
{
	LastResult = Text;
	LastResultTime = FPlatformTime::Seconds();
}

void SPTFloatingBar::ConstructBar(APTSubsystem* InSubsystem, const FBarSettings& InBar)
{
	Subsystem = InSubsystem;
	Bar = InBar;

	SetVisibility(TAttribute<EVisibility>::CreateLambda([this]()
	{
		const FPTSettings* Set = GetSet();
		return Set && Set->*Bar.Visible && HasContent() ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed;
	}));

	ChildSlot
	.HAlign(HAlign_Left)
	.VAlign(VAlign_Top)
	[
		SAssignNew(Content, SBox)
		.RenderTransform_Lambda([this]()
		{
			const FPTSettings* Set = GetSet();
			const FVector2D Pos = Set ? Set->*Bar.Pos : FVector2D::ZeroVector;
			return FSlateRenderTransform(FVector2f(Pos));
		})
	];
}

TSharedRef<SWidget> SPTFloatingBar::MakeGrip()
{
	const bool bVertical = bBuiltVertical;
	return SNew(SBorder)
		.BorderImage(White())
		.Padding(0.f)
		.Cursor(EMouseCursor::GrabHand)
		.ToolTipText(FText::FromString(TEXT("Drag to move (lock it in the toolkit menu)")))
		.Visibility_Lambda([this]()
		{
			const FPTSettings* Set = GetSet();
			return Set && !(Set->*Bar.Locked) ? EVisibility::Visible : EVisibility::Collapsed;
		})
		.BorderBackgroundColor_Lambda([this]() { return FSlateColor(GetAccent().CopyWithNewOpacity(bDragging ? 1.f : 0.75f)); })
		.OnMouseButtonDown_Lambda([this](const FGeometry&, const FPointerEvent& MouseEvent)
		{
			if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
			// no mouse capture: the open menu re-applies its input mode, which would release it and end the drag
			bDragging = true;
			DragStartCursor = FVector2D(MouseEvent.GetScreenSpacePosition());
			if (const FPTSettings* Set = GetSet()) DragStartPos = Set->*Bar.Pos;
			return FReply::Handled();
		})
		[
			SNew(SBox)
			.WidthOverride(bVertical ? GripLength() : 8.f)
			.HeightOverride(bVertical ? 8.f : GripLength())
		];
}

float SPTFloatingBar::GripLength() const
{
	return ButtonSize;
}

void SPTFloatingBar::Rebuild()
{
	if (!Content.IsValid() || !Subsystem.IsValid()) return;
	bBuilt = true;
	bBuiltVertical = IsVertical();
	const bool bVertical = bBuiltVertical;

	TSharedRef<SVerticalBox> VBox = SNew(SVerticalBox);
	TSharedRef<SHorizontalBox> HBox = SNew(SHorizontalBox);
	auto Add = [&](const TSharedRef<SWidget>& Widget)
	{
		if (bVertical) VBox->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 3.f)[Widget];
		else HBox->AddSlot().AutoWidth().Padding(0.f, 0.f, 3.f, 0.f)[Widget];
	};
	Add(MakeGrip());
	BuildEntries(Add);

	Content->SetContent(
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			bVertical ? StaticCastSharedRef<SWidget>(VBox) : StaticCastSharedRef<SWidget>(HBox)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f, 0.f, 0.f)
		[
			SNew(STextBlock)
			.Font(Font(9, true))
			.ShadowOffset(FVector2D(1.f, 1.f))
			.ColorAndOpacity_Lambda([this]() { return FSlateColor(GetAccent()); })
			.Text_Lambda([this]() { return FPlatformTime::Seconds() - LastResultTime < 2.5 ? LastResult : FText::GetEmpty(); })
			.Visibility_Lambda([this]() { return FPlatformTime::Seconds() - LastResultTime < 2.5 ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
		]);
}

void SPTFloatingBar::StopDragging()
{
	if (!bDragging) return;
	bDragging = false;
	if (APTSubsystem* S = Subsystem.Get()) S->SaveSettings();
}

void SPTFloatingBar::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	FPTSettings* Set = GetSet();
	if (!Set || !(Set->*Bar.Visible)) return;

	if (!bBuilt || bBuiltVertical != IsVertical() || NeedsRebuild()) Rebuild();

	FVector2D& Pos = Set->*Bar.Pos;
	if (bDragging && FSlateApplication::IsInitialized())
	{
		FSlateApplication& App = FSlateApplication::Get();
		if (!App.GetPressedMouseButtons().Contains(EKeys::LeftMouseButton))
		{
			StopDragging(); // released (also when the button-up went to another widget)
		}
		else
		{
			const float Scale = FMath::Max(AllottedGeometry.Scale, 0.01f);
			Pos = DragStartPos + (FVector2D(App.GetCursorPos()) - DragStartCursor) / Scale;
		}
	}

	// keep it on screen (e.g. after a resolution change)
	if (Content.IsValid() && !bDragging)
	{
		const FVector2D Screen = FVector2D(AllottedGeometry.GetLocalSize());
		const FVector2D Size = FVector2D(Content->GetDesiredSize());
		if (Screen.X > 10.f && Screen.Y > 10.f)
		{
			Pos.X = FMath::Clamp(Pos.X, 0.0, FMath::Max(0.0, Screen.X - Size.X));
			Pos.Y = FMath::Clamp(Pos.Y, 0.0, FMath::Max(0.0, Screen.Y - Size.Y));
		}
	}
}

// ---------------------------------------------------------------- favorites

void SPTFavBar::Construct(const FArguments& InArgs)
{
	FBarSettings B;
	B.Pos = &FPTSettings::FavBarPos;
	B.Visible = &FPTSettings::bFavBarVisible;
	B.Locked = &FPTSettings::bFavBarLocked;
	B.Vertical = &FPTSettings::bFavBarVertical;
	ConstructBar(InArgs._Subsystem, B);
}

bool SPTFavBar::HasContent() const
{
	const FPTSettings* Set = GetSet();
	return Set && Set->FavoriteItems.Num() > 0;
}

bool SPTFavBar::NeedsRebuild() const
{
	const APTSubsystem* S = Subsystem.Get();
	const FPTSettings* Set = GetSet();
	return S && Set && (BuiltRevision != S->GetFavoritesRevision() || BuiltCount != Set->FavoriteItems.Num());
}

void SPTFavBar::BuildEntries(TFunctionRef<void(const TSharedRef<SWidget>&)> Add)
{
	APTSubsystem* S = Subsystem.Get();
	if (!S) return;
	const FPTSettings& Set = S->GetSettings();
	BuiltRevision = S->GetFavoritesRevision();
	BuiltCount = Set.FavoriteItems.Num();

	Brushes.Reset();
	const TArray<FPTItemEntry>& List = S->GetItemList();
	for (const FString& Favorite : Set.FavoriteItems)
	{
		const FPTItemEntry* Entry = List.FindByPredicate([&Favorite](const FPTItemEntry& E) { return E.ClassName == Favorite; });
		if (!Entry) continue;

		TSharedPtr<FSlateBrush> Brush = MakeShared<FSlateBrush>();
		Brush->SetResourceObject(Entry->Icon);
		Brush->ImageSize = FVector2D(IconSize, IconSize);
		Brushes.Add(Brush);

		const TSubclassOf<UFGItemDescriptor> ItemClass = Entry->Class;
		Add(
			SNew(SButton)
			.ButtonStyle(&FlatButton())
			.IsFocusable(false)
			.ContentPadding(0.f)
			.ToolTipText(Entry->Name)
			.OnClicked_Lambda([this, ItemClass]()
			{
				if (APTSubsystem* Sx = Subsystem.Get()) ShowResult(Sx->GiveItem(ItemClass, Sx->GetSettings().GiveAmount));
				return FReply::Handled();
			})
			[
				SNew(SBorder)
				.BorderImage(White())
				.BorderBackgroundColor(FSlateColor(WindowOutline))
				.Padding(1.f)
				[
					SNew(SBorder)
					.BorderImage(White())
					.BorderBackgroundColor(FSlateColor(ControlBg.CopyWithNewOpacity(0.88f)))
					.Padding(3.f)
					[
						SNew(SImage).Image(Brush.Get()).DesiredSizeOverride(FVector2D(IconSize, IconSize))
					]
				]
			]);
	}
}

// ---------------------------------------------------------------- fly

void SPTFlyBar::Construct(const FArguments& InArgs)
{
	FBarSettings B;
	B.Pos = &FPTSettings::FlyBarPos;
	B.Visible = &FPTSettings::bFlyBarVisible;
	B.Locked = &FPTSettings::bFlyBarLocked;
	B.Vertical = &FPTSettings::bFlyBarVertical;
	ConstructBar(InArgs._Subsystem, B);
}

bool SPTFlyBar::NeedsRebuild() const
{
	const FPTSettings* Set = GetSet();
	return Set && Set->FlyPresets.Num() != BuiltPresetCount;
}

void SPTFlyBar::BuildEntries(TFunctionRef<void(const TSharedRef<SWidget>&)> Add)
{
	const FPTSettings* Set = GetSet();
	if (!Set) return;
	BuiltPresetCount = Set->FlyPresets.Num();
	const bool bVertical = IsVertical();
	const FVector2D Size = bVertical ? FVector2D(ButtonSize + 40.f, 30.f) : FVector2D(ButtonSize + 18.f, ButtonSize);

	// one bar button: dark box, outline in accent color when active
	auto MakeBarButton = [this, Size](TFunction<FText()> Label, TFunction<FLinearColor()> TextColor, TFunction<bool()> IsActive, TFunction<void()> OnClick) -> TSharedRef<SWidget>
	{
		return SNew(SButton)
			.ButtonStyle(&FlatButton())
			.IsFocusable(false)
			.ContentPadding(0.f)
			.OnClicked_Lambda([OnClick]() { OnClick(); return FReply::Handled(); })
			[
				SNew(SBorder)
				.BorderImage(White())
				.Padding(1.f)
				.BorderBackgroundColor_Lambda([this, IsActive]() { return FSlateColor(IsActive() ? GetAccent() : WindowOutline); })
				[
					SNew(SBorder)
					.BorderImage(White())
					.BorderBackgroundColor(FSlateColor(ControlBg.CopyWithNewOpacity(0.88f)))
					.Padding(0.f)
					.HAlign(HAlign_Center)
					.VAlign(VAlign_Center)
					[
						SNew(SBox)
						.WidthOverride(Size.X)
						.HeightOverride(Size.Y)
						.HAlign(HAlign_Center)
						.VAlign(VAlign_Center)
						[
							SNew(STextBlock)
							.Font(Font(10, true))
							.Text_Lambda([Label]() { return Label(); })
							.ColorAndOpacity_Lambda([TextColor]() { return FSlateColor(TextColor()); })
						]
					]
				]
			];
	};

	// on / off
	Add(MakeBarButton(
		[]() { return FText::FromString(TEXT("Fly")); },
		[this]() { const APTSubsystem* S = Subsystem.Get(); return S && S->IsFlyEnabled() ? FLinearColor(0.2f, 0.9f, 0.3f) : FLinearColor(0.95f, 0.25f, 0.2f); },
		[this]() { const APTSubsystem* S = Subsystem.Get(); return S && S->IsFlyEnabled(); },
		[this]() { if (APTSubsystem* S = Subsystem.Get()) S->SetFly(!S->IsFlyEnabled()); }));

	// speed presets
	for (int32 i = 0; i < Set->FlyPresets.Num(); ++i)
	{
		const FString Key = Set->FlyPresets[i].Key;
		const FLinearColor Color = Set->FlyPresets[i].Color;
		Add(MakeBarButton(
			[Key]() { return FText::FromString(Key.ToUpper()); },
			[Color]() { return Color; },
			[this, i]() { const APTSubsystem* S = Subsystem.Get(); return S && S->GetFlyPresetIndex() == i; },
			[this, i]() { if (APTSubsystem* S = Subsystem.Get()) S->SetFlyPresetIndex(i); }));
	}
}

// ---------------------------------------------------------------- teleport

namespace
{
	constexpr float TpVerticalWidth = 170.f;
	constexpr float TpVerticalHeight = 32.f;
}

void SPTTeleportBar::Construct(const FArguments& InArgs)
{
	FBarSettings B;
	B.Pos = &FPTSettings::TpBarPos;
	B.Visible = &FPTSettings::bTpBarVisible;
	B.Locked = &FPTSettings::bTpBarLocked;
	B.Vertical = &FPTSettings::bTpBarVertical;
	ConstructBar(InArgs._Subsystem, B);
}

bool SPTTeleportBar::HasContent() const
{
	const APTSubsystem* S = Subsystem.Get();
	return S && S->GetFavoriteTeleports().Num() > 0;
}

bool SPTTeleportBar::NeedsRebuild() const
{
	const APTSubsystem* S = Subsystem.Get();
	return S && S->GetTeleportRevision() != BuiltRevision;
}

float SPTTeleportBar::GripLength() const
{
	return IsVertical() ? TpVerticalWidth + 2.f : TpVerticalHeight + 2.f;
}

void SPTTeleportBar::BuildEntries(TFunctionRef<void(const TSharedRef<SWidget>&)> Add)
{
	APTSubsystem* S = Subsystem.Get();
	if (!S) return;
	BuiltRevision = S->GetTeleportRevision();
	const bool bVertical = IsVertical();

	auto MakeTextButton = [this, bVertical](TFunction<FText()> Label, TFunction<FLinearColor()> TextColor, TFunction<void()> OnClick) -> TSharedRef<SWidget>
	{
		return SNew(SButton)
			.ButtonStyle(&FlatButton())
			.IsFocusable(false)
			.ContentPadding(0.f)
			.OnClicked_Lambda([OnClick]() { OnClick(); return FReply::Handled(); })
			[
				SNew(SBorder)
				.BorderImage(White())
				.Padding(1.f)
				.BorderBackgroundColor(FSlateColor(WindowOutline))
				[
					SNew(SBorder)
					.BorderImage(White())
					.BorderBackgroundColor(FSlateColor(ControlBg.CopyWithNewOpacity(0.88f)))
					.Padding(FMargin(10.f, 0.f))
					.VAlign(VAlign_Center)
					[
						SNew(SBox)
						.MinDesiredWidth(bVertical ? TpVerticalWidth - 20.f : 60.f)
						.MaxDesiredWidth(bVertical ? TpVerticalWidth - 20.f : 220.f)
						.HeightOverride(TpVerticalHeight)
						.HAlign(bVertical ? HAlign_Left : HAlign_Center)
						.VAlign(VAlign_Center)
						[
							SNew(STextBlock)
							.Font(Font(10, true))
							.Text_Lambda([Label]() { return Label(); })
							.ColorAndOpacity_Lambda([TextColor]() { return FSlateColor(TextColor()); })
						]
					]
				]
			];
	};

	// back to the spot before the last teleport
	Add(MakeTextButton(
		[]() { return FText::FromString(TEXT("Back")); },
		[this]() { const APTSubsystem* Sx = Subsystem.Get(); return Sx && Sx->CanTeleportBack() ? GetAccent() : TextDim; },
		[this]() { if (APTSubsystem* Sx = Subsystem.Get()) ShowResult(Sx->TeleportBack()); }));

	for (const int32 Id : S->GetFavoriteTeleports())
	{
		const FPTTeleport* T = S->GetTeleports().FindByPredicate([Id](const FPTTeleport& E) { return E.Id == Id; });
		if (!T) continue;
		const FString Name = T->Name;
		Add(MakeTextButton(
			[Name]() { return FText::FromString(Name); },
			[]() { return TextTitle; },
			[this, Id]() { if (APTSubsystem* Sx = Subsystem.Get()) ShowResult(Sx->TeleportToLocation(Id)); }));
	}
}

// ---------------------------------------------------------------- stopwatch

void SPTStopwatchBar::Construct(const FArguments& InArgs)
{
	FBarSettings B;
	B.Pos = &FPTSettings::StopwatchPos;
	B.Visible = &FPTSettings::bStopwatchBarOn;
	B.Locked = &FPTSettings::bStopwatchLocked;
	B.Vertical = &FPTSettings::bStopwatchVertical;
	ConstructBar(InArgs._Subsystem, B);
}

bool SPTStopwatchBar::HasContent() const
{
	const APTSubsystem* S = Subsystem.Get();
	return S && S->ShouldShowStopwatch();
}

FText SPTStopwatchBar::FormatTime(double Seconds)
{
	const int64 Centis = (int64)FMath::FloorToDouble(FMath::Max(0.0, Seconds) * 100.0);
	const int64 Hours = Centis / 360000;
	const int64 Minutes = (Centis / 6000) % 60;
	const int64 Secs = (Centis / 100) % 60;
	const int64 Hundredths = Centis % 100;
	return FText::FromString(Hours > 0
		? FString::Printf(TEXT("%lld:%02lld:%02lld.%02lld"), Hours, Minutes, Secs, Hundredths)
		: FString::Printf(TEXT("%02lld:%02lld.%02lld"), Minutes, Secs, Hundredths));
}

void SPTStopwatchBar::BuildEntries(TFunctionRef<void(const TSharedRef<SWidget>&)> Add)
{
	Add(
		SNew(SBorder)
		.BorderImage(White())
		.BorderBackgroundColor_Lambda([this]()
		{
			const APTSubsystem* S = Subsystem.Get();
			return FSlateColor(S && S->IsStopwatchRunning() ? GetAccent() : WindowOutline);
		})
		.Padding(1.f)
		[
			SNew(SBorder)
			.BorderImage(White())
			// opaque, otherwise the accent outline shines through and tints the inside while running
			.BorderBackgroundColor(FSlateColor(ControlBg))
			.Padding(FMargin(14.f, 0.f))
			.VAlign(VAlign_Center)
			[
				SNew(SBox)
				.HeightOverride(ButtonSize - 2.f)
				.MinDesiredWidth(130.f)
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Font(Font(18, true))
					.Text_Lambda([this]() { const APTSubsystem* S = Subsystem.Get(); return FormatTime(S ? S->GetStopwatchSeconds() : 0.0); })
					.ColorAndOpacity_Lambda([this]()
					{
						const APTSubsystem* S = Subsystem.Get();
						return FSlateColor(S && S->IsStopwatchRunning() ? GetAccent() : TextTitle);
					})
				]
			]
		]);
}
