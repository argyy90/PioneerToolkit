#include "UI/SPTNotices.h"

#include "UI/PTStyle.h"
#include "Framework/Application/SlateApplication.h"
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
	SetVisibility(EVisibility::HitTestInvisible);
	// top left, about where the game shows its notifications
	ChildSlot
	.HAlign(HAlign_Left)
	.VAlign(VAlign_Top)
	.Padding(FMargin(28.f, 150.f, 0.f, 0.f))
	[
		SAssignNew(Box, SVerticalBox)
	];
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
			]
		]
	];
	Box->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[Entry->Widget.ToSharedRef()];
	ApplyVisual(*Entry);
	Entries.Add(Entry);
	SetPreTick(true);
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
