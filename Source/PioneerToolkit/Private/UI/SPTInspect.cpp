#include "UI/SPTInspect.h"

#include "UI/PTStyle.h"
#include "InputCoreTypes.h"
#include "Engine/Texture2D.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "PioneerToolkit"

namespace
{
	constexpr float InspectWidth = 270.f;
	constexpr float InspectIconSize = 18.f;
	constexpr int32 InspectStatRows = 4;
	constexpr int32 InspectInputRows = 6;
	constexpr int32 InspectOutputRows = 4;

	TSharedRef<SWidget> InspectDivider()
	{
		return SNew(SBox).HeightOverride(1.f)
		[
			SNew(SBorder).BorderImage(PTStyle::White()).BorderBackgroundColor(FSlateColor(FLinearColor(1.f, 1.f, 1.f, 0.14f)))
		];
	}

	EVisibility InspectVis(bool bOn) { return bOn ? EVisibility::HitTestInvisible : EVisibility::Collapsed; }
}

void SPTInspect::Construct(const FArguments& InArgs)
{
	Accent = InArgs._Accent;
	BgOpacity = InArgs._BgOpacity;
	Pos = InArgs._Pos;
	OnMoved = InArgs._OnMoved;

	TWeakPtr<SPTInspect> WeakSelf = SharedThis(this);
	const auto AccentNow = [WeakSelf]()
	{
		const TSharedPtr<SPTInspect> Self = WeakSelf.Pin();
		return Self.IsValid() ? Self->Accent.Get(PTStyle::DefaultAccent) : PTStyle::DefaultAccent;
	};
	const auto Heading = [](const FText& Text)
	{
		return SNew(STextBlock).Text(Text).Font(PTStyle::FontOutlined(10, true)).ColorAndOpacity(FSlateColor(PTStyle::HudLabel));
	};
	const auto Line = [WeakSelf, AccentNow](FOptionalSize Width, FOptionalSize Height)
	{
		return SNew(SBox).WidthOverride(Width).HeightOverride(Height)
			.Visibility_Lambda([WeakSelf]() { const TSharedPtr<SPTInspect> Self = WeakSelf.Pin(); return InspectVis(Self.IsValid() && Self->bPlacing); })
			[
				SNew(SBorder).BorderImage(PTStyle::White()).BorderBackgroundColor_Lambda([AccentNow]() { return FSlateColor(AccentNow()); })
			];
	};

	ChildSlot
	.HAlign(HAlign_Left)
	.VAlign(VAlign_Top)
	.Padding(TAttribute<FMargin>::CreateSPLambda(this, [this]() { const FVector2D P = GetPanelPos(); return FMargin((float)P.X, (float)P.Y, 0.f, 0.f); }))
	[
		SAssignNew(Panel, SBox)
		.WidthOverride(InspectWidth)
		.Cursor(EMouseCursor::GrabHand)
		[
			SNew(SOverlay)
			+ SOverlay::Slot()
			[
				SNew(SBorder).BorderImage(PTStyle::White()).Padding(0.f)
				.BorderBackgroundColor_Lambda([WeakSelf]()
				{
					const TSharedPtr<SPTInspect> Self = WeakSelf.Pin();
					return FSlateColor(FLinearColor(0.f, 0.f, 0.f, Self.IsValid() ? Self->BgOpacity.Get(0.72f) : 0.72f));
				})
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SBox).HeightOverride(2.f)
						[
							SNew(SBorder).BorderImage(PTStyle::White()).BorderBackgroundColor_Lambda([AccentNow]() { return FSlateColor(AccentNow()); })
						]
					]
					// machine, tier
					+ SVerticalBox::Slot().AutoHeight().Padding(12.f, 8.f, 12.f, 8.f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
							[
								SAssignNew(TitleText, STextBlock).Font(PTStyle::FontOutlined(12, true)).ColorAndOpacity(FSlateColor(FLinearColor::White))
								.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
							]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
							[
								SAssignNew(TierText, STextBlock).Font(PTStyle::FontOutlined(10, true))
								.ColorAndOpacity_Lambda([AccentNow]() { return FSlateColor(AccentNow()); })
							]
						]
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SAssignNew(Body, SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()[InspectDivider()]
						+ SVerticalBox::Slot().AutoHeight().Padding(12.f, 6.f, 12.f, 8.f)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()[MakeRows(StatRows, InspectStatRows)]
							+ SVerticalBox::Slot().AutoHeight()
							[
								SAssignNew(InputBox, SVerticalBox)
								+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[Heading(LOCTEXT("InspectInput", "Input"))]
								+ SVerticalBox::Slot().AutoHeight()[MakeRows(InputRows, InspectInputRows)]
							]
							+ SVerticalBox::Slot().AutoHeight()
							[
								SAssignNew(OutputBox, SVerticalBox)
								+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[Heading(LOCTEXT("InspectOutput", "Output"))]
								+ SVerticalBox::Slot().AutoHeight()[MakeRows(OutputRows, InspectOutputRows)]
							]
						]
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SAssignNew(StatusBox, SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()[InspectDivider()]
						+ SVerticalBox::Slot().AutoHeight().Padding(12.f, 6.f, 12.f, 7.f)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 5.f, 0.f)
							[
								SNew(SBox).WidthOverride(14.f).HeightOverride(14.f)
								[
									SAssignNew(StatusDot, SImage).Image(PTStyle::Icon(TEXT("dot")))
								]
							]
							+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
							[
								SAssignNew(StatusText, STextBlock).Font(PTStyle::FontOutlined(10, true))
							]
						]
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SAssignNew(Hint, SBox).Padding(FMargin(12.f, 0.f, 12.f, 8.f))
						[
							SNew(STextBlock).Text(LOCTEXT("NoticePlaceHint", "Drag to move. Right click: back to the default place."))
							.Font(PTStyle::FontOutlined(9, false)).ColorAndOpacity(FSlateColor(PTStyle::HudLabel))
							.AutoWrapText(true)
						]
					]
				]
			]
			// outline while placing: three lines (the top one is always there), a filled border would shine through the background
			+ SOverlay::Slot().HAlign(HAlign_Left)[Line(1.f, FOptionalSize())]
			+ SOverlay::Slot().HAlign(HAlign_Right)[Line(1.f, FOptionalSize())]
			+ SOverlay::Slot().VAlign(VAlign_Bottom)[Line(FOptionalSize(), 1.f)]
		]
	];
	SetView(FPTInspectView());
	UpdateVisibility();
}

TSharedRef<SWidget> SPTInspect::MakeRows(TArray<FRow>& Rows, int32 Count)
{
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	for (int32 i = 0; i < Count; ++i)
	{
		FRow Row;
		Row.Brush = MakeShared<FSlateBrush>();
		Row.Brush->DrawAs = ESlateBrushDrawType::Image;
		Row.Brush->ImageSize = FVector2D(InspectIconSize, InspectIconSize);
		Box->AddSlot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)
		[
			SAssignNew(Row.Root, SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 7.f, 0.f)
			[
				SNew(SBox).WidthOverride(InspectIconSize).HeightOverride(InspectIconSize)
				[
					SAssignNew(Row.Image, SImage).Visibility(EVisibility::Hidden)
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SAssignNew(Row.Label, STextBlock).Font(PTStyle::FontOutlined(10, false)).ColorAndOpacity(FSlateColor(FLinearColor::White))
				.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f, 0.f, 0.f)
			[
				SAssignNew(Row.Value, STextBlock).Font(PTStyle::FontOutlined(10, true)).ColorAndOpacity(FSlateColor(FLinearColor::White))
			]
		];
		Rows.Add(Row);
	}
	return Box;
}

void SPTInspect::SetTextIfNew(const TSharedPtr<STextBlock>& Block, const FText& Text)
{
	if (!Block->GetText().EqualTo(Text)) Block->SetText(Text);
}

void SPTInspect::SetRows(TArray<FRow>& Rows, const TArray<FPTInspectView::FLine>& Lines)
{
	for (int32 i = 0; i < Rows.Num(); ++i)
	{
		const bool bUsed = Lines.IsValidIndex(i);
		Rows[i].Root->SetVisibility(InspectVis(bUsed));
		if (!bUsed) continue;
		FRow& Row = Rows[i];
		UTexture2D* Texture = Lines[i].Item ? Lines[i].Item : Lines[i].Icon ? PTStyle::IconTexture(Lines[i].Icon) : nullptr;
		if (Row.Shown.Get() != Texture)
		{
			Row.Image->SetImage(nullptr); // the brush is the same one: without this the image would not notice the change
			Row.Shown.Reset(Texture);
			Row.Brush->SetResourceObject(Texture);
			if (Texture) Row.Image->SetImage(Row.Brush.Get());
			// no icon: the place stays empty, so the names stay in one line
			Row.Image->SetVisibility(Texture ? EVisibility::HitTestInvisible : EVisibility::Hidden);
			Row.Image->SetColorAndOpacity(FSlateColor(Lines[i].Item ? FLinearColor::White : PTStyle::HudLabel));
		}
		SetTextIfNew(Rows[i].Label, Lines[i].Label);
		SetTextIfNew(Rows[i].Value, Lines[i].Value);
	}
}

void SPTInspect::SetView(const FPTInspectView& View)
{
	SetTextIfNew(TitleText, View.Title);
	SetTextIfNew(TierText, View.Tier);
	TierText->SetVisibility(InspectVis(!View.Tier.IsEmpty()));
	SetRows(StatRows, View.Stats);
	SetRows(InputRows, View.Inputs);
	SetRows(OutputRows, View.Outputs);
	InputBox->SetVisibility(InspectVis(View.Inputs.Num() > 0));
	OutputBox->SetVisibility(InspectVis(View.Outputs.Num() > 0));
	Body->SetVisibility(InspectVis(View.Stats.Num() + View.Inputs.Num() + View.Outputs.Num() > 0));
	StatusBox->SetVisibility(InspectVis(!View.Status.IsEmpty()));
	SetTextIfNew(StatusText, View.Status);
	StatusText->SetColorAndOpacity(FSlateColor(View.StatusColor));
	StatusDot->SetColorAndOpacity(FSlateColor(View.StatusColor));
}

FVector2D SPTInspect::ClampToScreen(FVector2D P, FVector2D Screen) const
{
	if (Screen.X < 1.0 || Screen.Y < 1.0) return P; // not laid out yet
	const FVector2D Size = Panel.IsValid() ? FVector2D(Panel->GetDesiredSize()) : FVector2D::ZeroVector;
	return FVector2D(
		FMath::Clamp(P.X, 0.0, FMath::Max(0.0, Screen.X - InspectWidth)),
		FMath::Clamp(P.Y, 0.0, FMath::Max(0.0, Screen.Y - Size.Y)));
}

FVector2D SPTInspect::GetPanelPos() const
{
	const FVector2D Screen = FVector2D(GetTickSpaceGeometry().GetLocalSize());
	// default: left side, below the notifications and next to the toolkit menu
	return ClampToScreen(Pos.X < 0.0 ? FVector2D(28.0, FMath::Max(150.0, Screen.Y * 0.36)) : Pos, Screen);
}

void SPTInspect::UpdateVisibility()
{
	// placing: only the window takes the mouse; otherwise clicks go through everywhere
	SetVisibility(bPlacing ? EVisibility::SelfHitTestInvisible : EVisibility::HitTestInvisible);
	Panel->SetVisibility(bPlacing ? EVisibility::Visible : bShown ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
	Hint->SetVisibility(InspectVis(bPlacing));
}

void SPTInspect::SetShown(bool bOn)
{
	if (bShown == bOn) return;
	bShown = bOn;
	UpdateVisibility();
}

void SPTInspect::SetPlacing(bool bOn)
{
	if (bPlacing == bOn) return;
	bPlacing = bOn;
	if (!bOn && bDragging)
	{
		bDragging = false;
		if (OnMoved) OnMoved(Pos);
	}
	UpdateVisibility();
}

void SPTInspect::SetPos(FVector2D NewPos)
{
	Pos = NewPos;
	Invalidate(EInvalidateWidgetReason::Layout);
}

FReply SPTInspect::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (!bPlacing || !Panel->GetPaintSpaceGeometry().IsUnderLocation(MouseEvent.GetScreenSpacePosition())) return FReply::Unhandled();
	if (MouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
	{
		if (bDragging) return FReply::Handled();
		SetPos(FVector2D(-1.0, -1.0));
		if (OnMoved) OnMoved(Pos);
		return FReply::Handled();
	}
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
	bDragging = true;
	DragStartMouse = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());
	DragStartPos = GetPanelPos();
	Pos = DragStartPos;
	return FReply::Handled().CaptureMouse(SharedThis(this));
}

FReply SPTInspect::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (!bDragging) return FReply::Unhandled();
	const FVector2D Delta = FVector2D(MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition())) - DragStartMouse;
	SetPos(ClampToScreen(DragStartPos + Delta, FVector2D(MyGeometry.GetLocalSize())));
	return FReply::Handled();
}

FReply SPTInspect::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (!bDragging || MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
	bDragging = false;
	if (OnMoved) OnMoved(Pos);
	return FReply::Handled().ReleaseMouseCapture();
}

#undef LOCTEXT_NAMESPACE
