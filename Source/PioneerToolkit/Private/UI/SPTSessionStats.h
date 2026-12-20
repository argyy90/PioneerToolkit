#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "PTSessionStatsData.h"

class APTSubsystem;
class SWidgetSwitcher;
struct FSlateBrush;

/**
 * "Session statistics" (2.0.1): own window above the (hidden) menu, opened from the World page ("Game" card), from a
 * click on the playtime popup of the time bar or with its own key. Like the admin panel: the menu is hidden while it
 * is open, the window can be moved by its title line.
 * Top: six tiles (playtime, built, items produced, sink points, deaths, distance), below three tabs: Production
 * (produced items, per minute right now), Building (built types), Pioneer (distance by kind, crafted, picked up ...).
 * Switch "This session / Whole save" in the title line.
 * The list rows are built once (MaxListEntries per list) and only read their line from the arrays below; the numbers
 * are read again every 2 seconds while the window is open (joined client: asked from the server every 3 seconds).
 */
class SPTSessionStats : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPTSessionStats) {}
		SLATE_ARGUMENT(APTSubsystem*, Subsystem)
	SLATE_END_ARGS()

	virtual ~SPTSessionStats() override;
	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

	void Open();
	void Close();
	bool IsOpen() const { return bOpen; }
	/** keyboard focus or mouse capture is in this window: the menu must not take its input back */
	bool OwnsInput() const;

private:
	struct FRow
	{
		const FSlateBrush* Brush = nullptr;
		FText Name;
		FText Value;
	};
	enum EList : int32 { ListProduced = 0, ListPerMinute = 1, ListBuilt = 2, NumLists = 3 };

	void Refresh();
	void FillList(EList List, const TArray<FPTStatCount>& Lines, bool bBuildings, bool bPerMinute);
	TSharedRef<SWidget> MakeTile(const FText& Label, TFunction<FText()> Value, TFunction<FText()> Sub);
	TSharedRef<SWidget> MakeListCard(const FText& Title, EList List, const FText& EmptyText);
	TSharedRef<SWidget> MakeTabButton(int32 Tab, const FText& Label);
	TSharedRef<SWidget> MakeScopeButton(bool bSave, const FText& Label, const FText& Tooltip);
	TSharedRef<SWidget> MakePioneerTab();
	TSharedRef<SWidget> MakeInfoRow(const FText& Label, TFunction<FText()> Value);
	FLinearColor Accent() const;
	FReply StartDrag(const FPointerEvent& MouseEvent);
	const FPTStatsData& Shown() const { return bWholeSave ? Save : Session; }
	/** item icon / building icon (from its build descriptor), kept while the window lives */
	const FSlateBrush* BrushFor(UClass* Class, bool bBuilding);
	FText NameFor(UClass* Class, bool bBuilding);
	/** building class -> its build descriptor (name, icon), made once */
	UClass* DescriptorOf(UClass* BuildingClass);
	UClass* IconFallbackFor(UClass* BuildingClass);

	TWeakObjectPtr<APTSubsystem> Subsystem;
	bool bOpen = false;
	bool bWholeSave = false;
	int32 ActiveTab = 0;
	TSharedPtr<SWidgetSwitcher> Tabs;

	/** what the window shows (Session / Save of the last reading) */
	FPTStatsData Session;
	FPTStatsData Save;
	/** false: nothing to show from the game's statistics (joined client: no answer yet / server without the toolkit) */
	bool bHaveGameStats = false;
	bool bNoServerMod = false;
	double NextRefresh = 0.0;
	double NextRequest = 0.0;
	int32 SeenServerRevision = -1;

	TArray<FRow> Lists[NumLists];
	TMap<TWeakObjectPtr<UClass>, TSharedPtr<FSlateBrush>> Brushes;
	TMap<const UClass*, TWeakObjectPtr<UClass>> Descriptors;
	bool bDescriptorsMade = false;

	FVector2D AreaPos = FVector2D::ZeroVector;
	FVector2D AreaSize = FVector2D(1000.f, 660.f);
	bool bPlaced = false;
	bool bDragging = false;
	FVector2D DragStartCursor = FVector2D::ZeroVector;
	FVector2D DragStartPos = FVector2D::ZeroVector;
};
