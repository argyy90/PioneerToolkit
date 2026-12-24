#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"

/** Menu layout "Ring": the pages as sectors of a ring (icon + name), the first one at the top, then clockwise.
    Draws everything itself; the middle stays free for the text on top of it. */
class SPTMenuRing : public SLeafWidget
{
public:
	struct FEntry
	{
		int32 Page = 0;
		const FSlateBrush* Icon = nullptr;
		FText Name;
	};
	/** diameter of the ring, and radius of its hole */
	static constexpr float Diameter = 460.f;
	static constexpr float HoleRadius = 124.f;

	SLATE_BEGIN_ARGS(SPTMenuRing) {}
		SLATE_ARGUMENT(TArray<FEntry>, Entries)
		SLATE_ATTRIBUTE(int32, ActivePage)
		SLATE_ATTRIBUTE(FLinearColor, Accent)
		/** menu theme "Uranium": value of the gauge above the ring (0..60) */
		SLATE_ATTRIBUTE(float, Gauge)
		/** room for the drawings of a menu theme, centered on the ring; what is wider is cut off */
		SLATE_ATTRIBUTE(float, ArtWidth)
		/** small text at the bottom of the middle */
		SLATE_ARGUMENT(FText, Caption)
		SLATE_ARGUMENT(TFunction<void(int32)>, OnPick)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(Diameter, Diameter); }
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseLeave(const FPointerEvent& MouseEvent) override;
	virtual FCursorReply OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	/** entry under a point of the screen, INDEX_NONE outside of the ring */
	int32 EntryAt(const FGeometry& Geometry, const FVector2D& ScreenPosition) const;

	TArray<FEntry> Entries;
	/** 0..1 per entry: how far it is lit (mouse over it / its page is open) */
	TArray<float> Hover;
	TArray<float> Selected;
	TAttribute<int32> ActivePage;
	/** the ring in the look of a menu theme (UI/PTTheme) */
	int32 PaintThemed(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer, float Opacity) const;
	/** icon and name of an entry */
	void PaintEntry(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer, int32 Index, const FLinearColor& Color) const;

	TAttribute<FLinearColor> Accent;
	TAttribute<float> Gauge;
	TAttribute<float> ArtWidth;
	FText Caption;
	float GaugeShown = 0.f; // the hand moves there slowly
	TFunction<void(int32)> OnPick;
	int32 HoveredEntry = INDEX_NONE;
};
