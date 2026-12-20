#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Views/SListView.h"
#include "PTActivityData.h"

class APTSubsystem;
class SEditableTextBox;
class ITableRow;
class STableViewBase;

/**
 * "Activity log" (2.0.1, multiplayer, host and server admins): own window above the menu, opened from the purple admin
 * line at the bottom of the menu. The menu stays visible; the window closes with the menu or its X and can be moved by
 * its title. Newest entries first, filters (players, building, toolkit, admin), a search over names and texts, "Copy"
 * (the shown lines to the clipboard). The host can switch recording and building lines on / off here.
 * Data: PTActivity (host: the buffer; server admin: asked every 2 s while open).
 */
class SPTActivityLog : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPTActivityLog) {}
		SLATE_ARGUMENT(APTSubsystem*, Subsystem)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

	void Open();
	void Close();
	bool IsOpen() const { return bOpen; }
	/** keyboard focus (search box) or mouse capture is in this window: the menu must not take its input back */
	bool OwnsInput() const;
	/** the server has more entries: ask again soon */
	void AskSoon();

private:
	typedef TSharedPtr<FPTActivityEntry> FItem;

	enum EFilter : int32 { FilterAll = 0, FilterPlayers, FilterBuilding, FilterToolkit, FilterAdmin, NumFilters };

	void Rebuild();
	bool Matches(const FPTActivityEntry& Entry) const;
	TSharedRef<ITableRow> MakeRow(FItem Item, const TSharedRef<STableViewBase>& Owner);
	TSharedRef<SWidget> MakeFilterButton(int32 Filter, const FText& Label);
	TSharedRef<SWidget> MakeSmallButton(const FText& Label, const FText& Tooltip, TFunction<void()> OnClick, TFunction<bool()> IsOn = nullptr);
	void CopyShown();
	FText StatusText() const;
	FLinearColor Accent() const;
	FReply StartDrag(const FPointerEvent& MouseEvent);

	TWeakObjectPtr<APTSubsystem> Subsystem;
	bool bOpen = false;
	bool bNoServerMod = false;
	int32 Filter = FilterAll;
	FString Search;
	bool bDirty = true;
	int32 SeenRevision = -1;
	double NextRequest = 0.0;
	double CopiedUntil = 0.0;
	TArray<FItem> Items;
	int32 TotalShown = 0;
	TSharedPtr<SListView<FItem>> List;
	TSharedPtr<SEditableTextBox> SearchBox;

	FVector2D AreaPos = FVector2D::ZeroVector;
	FVector2D AreaSize = FVector2D(940.f, 600.f);
	bool bPlaced = false;
	bool bDragging = false;
	FVector2D DragStartCursor = FVector2D::ZeroVector;
	FVector2D DragStartPos = FVector2D::ZeroVector;
};
