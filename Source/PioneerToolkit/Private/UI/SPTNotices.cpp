#include "UI/SPTNotices.h"

#include "UI/PTStyle.h"
#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	constexpr float NoticeInTime = 0.22f;
	constexpr float NoticeOutTime = 0.3f;
	constexpr int32 MaxNotices = 5;      // more at once: the oldest goes
	constexpr float NoticeWidth = 340.f;
	float NoticeEase(float T) { T = 1.f - FMath::Clamp(T, 0.f, 1.f); return 1.f - T * T * T; }
}

void SPTNotices::Construct(const FArguments& InArgs)
{
	Accent = InArgs._Accent;
	Pos = InArgs._Pos;
	OnMoved = InArgs._OnMoved;
	TWeakPtr<SPTNotices> WeakSelf = SharedThis(this);
	const auto AccentColor = [WeakSelf]()
	{
		const TSharedPtr<SPTNotices> Self = WeakSelf.Pin();
		return FSlateColor(Self.IsValid() ? Self->Accent.Get(PTStyle::DefaultAccent) : PTStyle::DefaultAccent);
	};
	ChildSlot
	.HAlign(HAlign_Left)
	.VAlign(VAlign_Top)
	.Padding(TAttribute<FMargin>::CreateSP(this, &SPTNotices::GetStackPadding))
	[
		SNew(SVerticalBox)
		// placing: a sample toast with an outline in the menu color, the only part that takes the mouse
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
		[
			SAssignNew(Sample, SBox)
			.WidthOverride(NoticeWidth)
			.Visibility(EVisibility::Collapsed)
			.Cursor(EMouseCursor::GrabHand)
			[
				SNew(SBorder).BorderImage(PTStyle::White()).Padding(1.f)
				.BorderBackgroundColor_Lambda(AccentColor)
				[
					SNew(SBorder).BorderImage(PTStyle::White()).Padding(FMargin(14.f, 8.f, 12.f, 9.f))
					.BorderBackgroundColor(FSlateColor(FLinearColor(0.f, 0.f, 0.f, 0.8f)))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock).Text(NSLOCTEXT("PioneerToolkit", "NoticePlaceTitle", "Toolkit notifications"))
							.Font(PTStyle::FontOutlined(11, true)).ColorAndOpacity(FSlateColor(FLinearColor::White))
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)
						[
							SNew(STextBlock).Text(NSLOCTEXT("PioneerToolkit", "NoticePlaceHint", "Drag to move. Right click: back to the default place."))
							.Font(PTStyle::FontOutlined(10, false)).ColorAndOpacity(FSlateColor(PTStyle::HudLabel))
							.AutoWrapText(true)
						]
					]
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SAssignNew(Box, SVerticalBox)
		]
	];
	UpdateVisibility();
}

FVector2D SPTNotices::GetStackPos() const
{
	// default: top left, about where the game shows its notifications
	return Pos.X < 0.0 ? FVector2D(28.0, 150.0) : Pos;
}

FMargin SPTNotices::GetStackPadding() const
{
	const FVector2D P = GetStackPos();
	return FMargin((float)P.X, (float)P.Y, 0.f, 0.f);
}

void SPTNotices::UpdateVisibility()
{
	// placing: only the sample takes the mouse; otherwise clicks go through everywhere
	SetVisibility(bPlacing ? EVisibility::SelfHitTestInvisible : EVisibility::HitTestInvisible);
	if (Sample.IsValid()) Sample->SetVisibility(bPlacing ? EVisibility::Visible : EVisibility::Collapsed);
}

void SPTNotices::SetPlacing(bool bOn)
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

bool SPTNotices::IsOverSample(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) const
{
	return bPlacing && Sample.IsValid() && Sample->GetPaintSpaceGeometry().IsUnderLocation(MouseEvent.GetScreenSpacePosition());
}

FReply SPTNotices::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (!IsOverSample(MyGeometry, MouseEvent)) return FReply::Unhandled();
	if (MouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
	{
		Pos = FVector2D(-1.0, -1.0);
		if (OnMoved) OnMoved(Pos);
		return FReply::Handled();
	}
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
	bDragging = true;
	DragStartMouse = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());
	DragStartPos = GetStackPos();
	return FReply::Handled().CaptureMouse(SharedThis(this));
}

FReply SPTNotices::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (!bDragging) return FReply::Unhandled();
	const FVector2D Delta = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition()) - DragStartMouse;
	const FVector2D Size = MyGeometry.GetLocalSize();
	Pos.X = FMath::Clamp(DragStartPos.X + Delta.X, 0.0, FMath::Max(0.0, Size.X - NoticeWidth));
	Pos.Y = FMath::Clamp(DragStartPos.Y + Delta.Y, 0.0, FMath::Max(0.0, Size.Y - 60.0));
	Invalidate(EInvalidateWidgetReason::Layout);
	return FReply::Handled();
}

FReply SPTNotices::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (!bDragging) return FReply::Unhandled();
	bDragging = false;
	if (OnMoved) OnMoved(Pos);
	return FReply::Handled().ReleaseMouseCapture();
}

SPTNotices::~SPTNotices()
{
	SetPreTick(false);
}

void SPTNotices::SetPreTick(bool bOn)
{
	if (bOn == PreTickHandle.IsValid() || !FSlateApplication::IsInitialized()) return;
	if (bOn) PreTickHandle = FSlateApplication::Get().OnPreTick().AddSP(this, &SPTNotices::OnSlatePreTick);
	else
	{
		FSlateApplication::Get().OnPreTick().Remove(PreTickHandle);
		PreTickHandle.Reset();
	}
}

void SPTNotices::Push(const FPTNotice& Notice)
{
	const double Now = FPlatformTime::Seconds();
	const double CloseAt = Now + FMath::Clamp(Notice.Seconds, 2.f, 30.f);

	// same key (autosave countdown): the shown toast gets the new text and its time again
	if (!Notice.Key.IsNone())
	{
		for (const TSharedPtr<FEntry>& Entry : Entries)
		{
			if (Entry->Key != Notice.Key || Entry->bClosing) continue;
			Entry->Title->SetText(Notice.Title);
			Entry->Body->SetText(Notice.Body);
			Entry->Body->SetVisibility(Notice.Body.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
			for (int32 i = 0; i < Entry->Parts.Num() && i < Notice.Parts.Num(); ++i) Entry->Parts[i]->SetText(Notice.Parts[i].Text);
			Entry->CloseAt = CloseAt;
			return;
		}
	}

	// too many: the oldest that is still shown goes
	int32 Open = 0;
	for (const TSharedPtr<FEntry>& Entry : Entries) if (!Entry->bClosing) ++Open;
	for (const TSharedPtr<FEntry>& Entry : Entries)
	{
		if (Open < MaxNotices) break;
		if (!Entry->bClosing) { Entry->bClosing = true; --Open; }
	}

	TSharedPtr<FEntry> Entry = MakeShared<FEntry>();
	Entry->Key = Notice.Key;
	Entry->CloseAt = CloseAt;
	const bool bIcon = Notice.Icon.GetResourceObject() != nullptr;
	if (bIcon)
	{
		Entry->Brush = MakeShared<FSlateBrush>(Notice.Icon);
		Entry->Brush->ImageSize = FVector2D(30.f, 30.f);
		Entry->Brush->DrawAs = ESlateBrushDrawType::Image;
		Entry->IconObject.Reset(Notice.Icon.GetResourceObject());
	}

	// colored pieces in one line (under the title, like the body)
	TSharedRef<SHorizontalBox> PartsRow = SNew(SHorizontalBox)
		.Visibility(Notice.Parts.Num() > 0 ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
	for (const FPTNotice::FPart& Part : Notice.Parts)
	{
		TSharedPtr<STextBlock> Text;
		PartsRow->AddSlot().AutoWidth().Padding(0.f, 0.f, 14.f, 0.f)
		[
			SAssignNew(Text, STextBlock).Text(Part.Text)
			.Font(PTStyle::FontOutlined(10, true)).ColorAndOpacity(FSlateColor(Part.Color))
		];
		Entry->Parts.Add(Text);
	}

	TWeakPtr<SPTNotices> WeakSelf = SharedThis(this);
	SAssignNew(Entry->Widget, SBox)
	.WidthOverride(NoticeWidth)
	.Visibility(EVisibility::HitTestInvisible)
	.RenderOpacity(0.f)
	[
		SNew(SBorder).BorderImage(PTStyle::White()).Padding(0.f)
		.BorderBackgroundColor(FSlateColor(FLinearColor(0.f, 0.f, 0.f, 0.72f)))
		[
			SNew(SHorizontalBox)
			// menu color stripe
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox).WidthOverride(3.f)
				[
					SNew(SBorder).BorderImage(PTStyle::White())
					.BorderBackgroundColor_Lambda([WeakSelf]()
					{
						const TSharedPtr<SPTNotices> Self = WeakSelf.Pin();
						return FSlateColor(Self.IsValid() ? Self->Accent.Get(PTStyle::DefaultAccent) : PTStyle::DefaultAccent);
					})
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 8.f, 0.f, 8.f)
			[
				SNew(SBox).WidthOverride(30.f).HeightOverride(30.f)
				.Visibility(bIcon ? EVisibility::HitTestInvisible : EVisibility::Collapsed)
				[
					SNew(SImage).Image(bIcon ? Entry->Brush.Get() : nullptr)
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(10.f, 7.f, 12.f, 8.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SAssignNew(Entry->Title, STextBlock).Text(Notice.Title)
					.Font(PTStyle::FontOutlined(11, true)).ColorAndOpacity(FSlateColor(FLinearColor::White))
					.AutoWrapText(true)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)
				[
					SAssignNew(Entry->Body, STextBlock).Text(Notice.Body)
					.Visibility(Notice.Body.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible)
					.Font(PTStyle::FontOutlined(10, false)).ColorAndOpacity(FSlateColor(PTStyle::HudLabel))
					.AutoWrapText(true)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)
				[
					PartsRow
				]
			]
		]
	];
	Box->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[Entry->Widget.ToSharedRef()];
	ApplyVisual(*Entry);
	Entries.Add(Entry);
	SetPreTick(true);
}

void SPTNotices::Close(FName Key)
{
	if (Key.IsNone()) return;
	for (const TSharedPtr<FEntry>& Entry : Entries)
	{
		if (Entry->Key == Key) Entry->bClosing = true; // the pre-tick fades it out (it runs while a toast is shown)
	}
}

void SPTNotices::ClearAll()
{
	Entries.Reset();
	if (Box.IsValid()) Box->ClearChildren();
	SetPreTick(false);
}

void SPTNotices::OnSlatePreTick(float DeltaTime)
{
	DeltaTime = FMath::Min(DeltaTime, 0.05f); // a hitch must not skip the animation
	const double Now = FPlatformTime::Seconds();
	for (int32 i = Entries.Num() - 1; i >= 0; --i)
	{
		FEntry& Entry = *Entries[i];
		if (!Entry.bClosing && Now >= Entry.CloseAt) Entry.bClosing = true;
		const float Target = Entry.bClosing ? 0.f : 1.f;
		if (Entry.Anim != Target)
		{
			Entry.Anim = FMath::FInterpConstantTo(Entry.Anim, Target, DeltaTime, 1.f / (Entry.bClosing ? NoticeOutTime : NoticeInTime));
			ApplyVisual(Entry);
		}
		else if (Entry.bClosing)
		{
			// faded out: the slot goes (before Slate lays out and paints this frame)
			Box->RemoveSlot(Entry.Widget.ToSharedRef());
			Entries.RemoveAt(i);
		}
	}
	if (Entries.Num() == 0) SetPreTick(false); // nothing shown: nothing runs any more
}

void SPTNotices::ApplyVisual(const FEntry& Entry)
{
	const float T = NoticeEase(Entry.Anim);
	Entry.Widget->SetRenderOpacity(T);
	// slides in from the left edge
	Entry.Widget->SetRenderTransform(FSlateRenderTransform(FVector2f(-24.f * (1.f - T), 0.f)));
}
