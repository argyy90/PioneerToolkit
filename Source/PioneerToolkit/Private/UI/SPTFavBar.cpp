#include "UI/SPTFavBar.h"

#include "Framework/Application/SlateApplication.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Text/STextBlock.h"
#include "Engine/Texture2D.h"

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
	return Set ? Set->Accent : DefaultAccent;
}

bool SPTFloatingBar::IsVertical() const
{
	const FPTSettings* Set = GetSet();
	return Set && Bar.Vertical && Set->*Bar.Vertical; // bars without a Vertical setting stay horizontal
}

float SPTFloatingBar::WidthScale() const
{
	const FPTSettings* Set = GetSet();
	return Set && Bar.Width ? FMath::Clamp(Set->*Bar.Width, 0.5f, 2.f) : 1.f;
}

float SPTFloatingBar::HeightScale() const
{
	const FPTSettings* Set = GetSet();
	return Set && Bar.Height ? FMath::Clamp(Set->*Bar.Height, 0.5f, 2.f) : 1.f;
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
		.ToolTipText(NSLOCTEXT("PioneerToolkit", "T_Drag_to_move_lock_it_in_the_toolkit_menu", "Drag to move (lock it in the toolkit menu)"))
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
			.WidthOverride_Lambda([this, bVertical]() { return FOptionalSize(bVertical ? GripLength() : 8.f); })
			.HeightOverride_Lambda([this, bVertical]() { return FOptionalSize(bVertical ? 8.f : GripLength()); })
		];
}

float SPTFloatingBar::GripLength() const
{
	// favorites: icon boxes (icon + padding + outline), across the bar
	return IsVertical() ? IconSize * WidthScale() + 8.f : IconSize * HeightScale() + 8.f;
}

void SPTFloatingBar::Rebuild()
{
	if (!Content.IsValid() || !Subsystem.IsValid()) return;
	bBuilt = true;
	bBuiltVertical = IsVertical();
	const bool bVertical = bBuiltVertical;
	// let go of the old rows first: kept buttons (favorites) are put into the new row below
	Content->SetContent(SNullWidget::NullWidget);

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

void SPTFloatingBar::SyncNow()
{
	const FPTSettings* Set = GetSet();
	if (!bBuilt || !Set || !(Set->*Bar.Visible)) return; // not shown yet: Tick builds it when it is
	if (bBuiltVertical != IsVertical() || NeedsRebuild()) Rebuild();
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

	// button width / height are read live by the buttons (no rebuild while a size slider moves)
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
	B.Width = &FPTSettings::FavBarWidth;
	B.Height = &FPTSettings::FavBarHeight;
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


	// forget buttons of items that are no longer favorites
	for (auto It = Entries.CreateIterator(); It; ++It)
	{
		if (!Set.FavoriteItems.Contains(It->Key)) It.RemoveCurrent();
	}

	const TArray<FPTItemEntry>& List = S->GetItemList();
	for (const FString& Favorite : Set.FavoriteItems)
	{
		if (const FEntry* Existing = Entries.Find(Favorite))
		{
			Add(Existing->Button.ToSharedRef());
			continue;
		}
		const FPTItemEntry* Item = List.FindByPredicate([&Favorite](const FPTItemEntry& E) { return E.ClassName == Favorite; });
		if (!Item) continue;

		FEntry Entry;
		Entry.Brush = MakeShared<FSlateBrush>();
		Entry.Brush->SetResourceObject(Item->Icon);
		Entry.Brush->ImageSize = FVector2D(IconSize, IconSize);

		const TSubclassOf<UFGItemDescriptor> ItemClass = Item->Class;
		Entry.Button =
			SNew(SButton)
			.ButtonStyle(&FlatButton())
			.IsFocusable(false)
			.ContentPadding(0.f)
			.ToolTipText(Item->Name)
			.OnClicked_Lambda([this, ItemClass]()
			{
				if (APTSubsystem* Sx = Subsystem.Get()) ShowResult(Sx->GiveItem(ItemClass, Sx->GetSettings().GiveAmount));
				return FReply::Handled();
			})
			[
				SNew(SBorder)
				.BorderImage(White())
				.BorderBackgroundColor(FSlateColor(Fixed::WindowOutline))
				.Padding(1.f)
				[
					SNew(SBorder)
					.BorderImage(White())
					.BorderBackgroundColor(FSlateColor(Fixed::ControlBg.CopyWithNewOpacity(0.88f)))
					.Padding(3.f)
					[
						// size read live from the settings: the size sliders only resize, nothing is built
						SNew(SBox)
						.WidthOverride_Lambda([this]() { return FOptionalSize(IconSize * WidthScale()); })
						.HeightOverride_Lambda([this]() { return FOptionalSize(IconSize * HeightScale()); })
						.HAlign(HAlign_Center).VAlign(VAlign_Center)
						[
							SNew(SImage).Image(Entry.Brush.Get())
							.DesiredSizeOverride_Lambda([this]() // the icon stays square in the box
							{
								const float Px = IconSize * FMath::Min(WidthScale(), HeightScale());
								return TOptional<FVector2D>(FVector2D(Px, Px));
							})
						]
					]
				]
			];
		Add(Entry.Button.ToSharedRef());
		Entries.Add(Favorite, MoveTemp(Entry));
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
	B.Width = &FPTSettings::FlyBarWidth;
	B.Height = &FPTSettings::FlyBarHeight;
	ConstructBar(InArgs._Subsystem, B);
}

FVector2D SPTFlyBar::FlyButtonSize() const
{
	const FVector2D Base = IsVertical() ? FVector2D(ButtonSize + 40.f, 30.f) : FVector2D(ButtonSize + 18.f, ButtonSize);
	return FVector2D(Base.X * WidthScale(), Base.Y * HeightScale());
}

float SPTFlyBar::GripLength() const
{
	const FVector2D Size = FlyButtonSize();
	return (IsVertical() ? Size.X : Size.Y) + 2.f; // + outline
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
	// one bar button: dark box, outline in accent color when active; size read live (size sliders)
	auto MakeBarButton = [this](TFunction<FText()> Label, TFunction<FLinearColor()> TextColor, TFunction<bool()> IsActive, TFunction<void()> OnClick) -> TSharedRef<SWidget>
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
				.BorderBackgroundColor_Lambda([this, IsActive]() { return FSlateColor(IsActive() ? GetAccent() : Fixed::WindowOutline); })
				[
					SNew(SBorder)
					.BorderImage(White())
					.BorderBackgroundColor(FSlateColor(Fixed::ControlBg.CopyWithNewOpacity(0.88f)))
					.Padding(0.f)
					.HAlign(HAlign_Center)
					.VAlign(VAlign_Center)
					[
						SNew(SBox)
						.WidthOverride_Lambda([this]() { return FOptionalSize(FlyButtonSize().X); })
						.HeightOverride_Lambda([this]() { return FOptionalSize(FlyButtonSize().Y); })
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
		[]() { return NSLOCTEXT("PioneerToolkit", "T_Fly", "Fly"); },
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
	B.Width = &FPTSettings::TpBarWidth;
	B.Height = &FPTSettings::TpBarHeight;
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
	return IsVertical() ? TpVerticalWidth * WidthScale() + 2.f : TpVerticalHeight * HeightScale() + 2.f;
}

void SPTTeleportBar::BuildEntries(TFunctionRef<void(const TSharedRef<SWidget>&)> Add)
{
	APTSubsystem* S = Subsystem.Get();
	if (!S) return;
	BuiltRevision = S->GetTeleportRevision();
	const bool bVertical = IsVertical();
	// size read live (size sliders)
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
				.BorderBackgroundColor(FSlateColor(Fixed::WindowOutline))
				[
					SNew(SBorder)
					.BorderImage(White())
					.BorderBackgroundColor(FSlateColor(Fixed::ControlBg.CopyWithNewOpacity(0.88f)))
					.Padding(FMargin(10.f, 0.f))
					.VAlign(VAlign_Center)
					[
						SNew(SBox)
						.MinDesiredWidth_Lambda([this, bVertical]() { return FOptionalSize(bVertical ? TpVerticalWidth * WidthScale() - 20.f : 60.f * WidthScale()); })
						.MaxDesiredWidth_Lambda([this, bVertical]() { return FOptionalSize(bVertical ? TpVerticalWidth * WidthScale() - 20.f : 220.f * WidthScale()); })
						.HeightOverride_Lambda([this]() { return FOptionalSize(TpVerticalHeight * HeightScale()); })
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
		[]() { return NSLOCTEXT("PioneerToolkit", "T_Back", "Back"); },
		[this]() { const APTSubsystem* Sx = Subsystem.Get(); return Sx && Sx->CanTeleportBack() ? GetAccent() : Fixed::TextDim; },
		[this]() { if (APTSubsystem* Sx = Subsystem.Get()) ShowResult(Sx->TeleportBack()); }));

	for (const int32 Id : S->GetFavoriteTeleports())
	{
		const FPTTeleport* T = S->GetTeleports().FindByPredicate([Id](const FPTTeleport& E) { return E.Id == Id; });
		if (!T) continue;
		const FString Name = T->Name;
		Add(MakeTextButton(
			[Name]() { return FText::FromString(Name); },
			[]() { return Fixed::TextTitle; },
			[this, Id]() { if (APTSubsystem* Sx = Subsystem.Get()) ShowResult(Sx->TeleportToLocation(Id)); }));
	}
}

// ---------------------------------------------------------------- quick bar (favorite switches)

namespace
{
	constexpr float QuickVerticalWidth = 170.f;
	constexpr float QuickHeight = 32.f;
}

void SPTToggleBar::Construct(const FArguments& InArgs)
{
	FBarSettings B;
	B.Pos = &FPTSettings::ToggleBarPos;
	B.Visible = &FPTSettings::bToggleBarVisible;
	B.Locked = &FPTSettings::bToggleBarLocked;
	B.Vertical = &FPTSettings::bToggleBarVertical;
	B.Width = &FPTSettings::ToggleBarWidth;
	B.Height = &FPTSettings::ToggleBarHeight;
	ConstructBar(InArgs._Subsystem, B);
}

void SPTToggleBar::UpdateShown() const
{
	const APTSubsystem* S = Subsystem.Get();
	if (!S) { Shown.Reset(); return; }
	const double Now = FPlatformTime::Seconds();
	// favorites / settings / menu changed: at once; "most used" moves with every click: once a second is enough
	if (ShownRevision == S->GetToggleRevision() && Now < NextShownCheck) return;
	ShownRevision = S->GetToggleRevision();
	NextShownCheck = Now + 1.0;

	const TArray<FString> Wanted = S->GetQuickBarToggles();
	const int32 Source = S->GetSettings().ToggleBarSource;
	if (Source == 0)
	{
		Shown = Wanted; // favorites: their own order
		return;
	}
	// most used: the ones that stay keep their place, new ones come at the end (favorites first when "Both")
	TArray<FString> Fixed;
	TArray<FString> Used;
	for (const FString& Key : Wanted)
	{
		if (Source == 2 && S->IsFavoriteToggle(Key)) Fixed.Add(Key);
		else Used.Add(Key);
	}
	TArray<FString> Ordered;
	for (const FString& Key : Shown)
	{
		if (Used.Contains(Key)) Ordered.Add(Key);
	}
	for (const FString& Key : Used) Ordered.AddUnique(Key);
	Fixed.Append(Ordered);
	Shown = MoveTemp(Fixed);
}

bool SPTToggleBar::HasContent() const
{
	UpdateShown();
	return Shown.Num() > 0;
}

bool SPTToggleBar::NeedsRebuild() const
{
	UpdateShown();
	return Shown != Built;
}

float SPTToggleBar::GripLength() const
{
	return IsVertical() ? QuickVerticalWidth * WidthScale() + 2.f : QuickHeight * HeightScale() + 2.f;
}

TSharedRef<SWidget> SPTToggleBar::MakeEntry(const FString& Key)
{
	const APTSubsystem* S = Subsystem.Get();
	const FPTToggleEntry* Entry = S ? S->FindToggle(Key) : nullptr;
	const FText Label = Entry ? Entry->Label : FText::FromString(Key);
	const FText Tip = Entry ? Entry->Tooltip : FText::GetEmpty();
	// on / off read live (a few switches, cheap reads); the switch's Get belongs to the menu, so look it up each time
	auto IsOn = [this, Key]()
	{
		const APTSubsystem* Sx = Subsystem.Get();
		const FPTToggleEntry* E = Sx ? Sx->FindToggle(Key) : nullptr;
		return E && !APTSubsystem::IsToggleLocked(Key) && E->Get();
	};
	// locked by the game update protection: red like in the menu, a click does nothing
	auto IsLocked = [Key]() { return APTSubsystem::IsToggleLocked(Key); };
	return SNew(SButton)
		.ButtonStyle(&FlatButton())
		.IsFocusable(false)
		.ContentPadding(0.f)
		.ToolTipText_Lambda([IsLocked, Tip]()
		{
			return IsLocked() ? NSLOCTEXT("PioneerToolkit", "CompatLockedTip", "Turned off to prevent a crash: the game was updated. Check for a Pioneer Toolkit update.") : Tip;
		})
		.OnClicked_Lambda([this, Key]()
		{
			if (APTSubsystem* Sx = Subsystem.Get()) Sx->UseToggleFromBar(Key);
			return FReply::Handled();
		})
		[
			SNew(SBorder)
			.BorderImage(White())
			.Padding(1.f)
			.BorderBackgroundColor_Lambda([this, IsOn]() { return FSlateColor(IsOn() ? GetAccent() : Fixed::WindowOutline); })
			[
				SNew(SBorder)
				.BorderImage(White())
				.BorderBackgroundColor(FSlateColor(Fixed::ControlBg.CopyWithNewOpacity(0.88f)))
				.Padding(FMargin(10.f, 0.f))
				.VAlign(VAlign_Center)
				[
					SNew(SBox)
					.MinDesiredWidth_Lambda([this]() { return FOptionalSize(IsVertical() ? QuickVerticalWidth * WidthScale() - 20.f : 60.f * WidthScale()); })
					.MaxDesiredWidth_Lambda([this]() { return FOptionalSize(IsVertical() ? QuickVerticalWidth * WidthScale() - 20.f : 220.f * WidthScale()); })
					.HeightOverride_Lambda([this]() { return FOptionalSize(QuickHeight * HeightScale()); })
					.HAlign(IsVertical() ? HAlign_Left : HAlign_Center)
					.VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Font(Font(10, true))
						.Text(Label)
						.ColorAndOpacity_Lambda([IsOn, IsLocked]() { return FSlateColor(IsLocked() ? Fixed::Danger : IsOn() ? Fixed::TextTitle : Fixed::TextDim); })
					]
				]
			]
		];
}

void SPTToggleBar::BuildEntries(TFunctionRef<void(const TSharedRef<SWidget>&)> Add)
{
	UpdateShown();
	Built = Shown;
	// turned vertical / horizontal: the alignment is fixed per button, make them again
	const bool bVertical = IsVertical();
	if (bVertical != bButtonsVertical) Buttons.Reset();
	bButtonsVertical = bVertical;
	for (auto It = Buttons.CreateIterator(); It; ++It)
	{
		if (!Shown.Contains(It->Key)) It.RemoveCurrent();
	}
	for (const FString& Key : Shown)
	{
		TSharedPtr<SWidget>& Button = Buttons.FindOrAdd(Key);
		if (!Button.IsValid()) Button = MakeEntry(Key);
		Add(Button.ToSharedRef());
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
			return FSlateColor(S && S->IsStopwatchRunning() ? GetAccent() : Fixed::WindowOutline);
		})
		.Padding(1.f)
		[
			SNew(SBorder)
			.BorderImage(White())
			// opaque, otherwise the accent outline shines through and tints the inside while running
			.BorderBackgroundColor(FSlateColor(Fixed::ControlBg))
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
						return FSlateColor(S && S->IsStopwatchRunning() ? GetAccent() : Fixed::TextTitle);
					})
				]
			]
		]);
}
