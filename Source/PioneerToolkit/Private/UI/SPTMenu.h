#pragma once

#include "CoreMinimal.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Views/STileView.h"
#include "Widgets/Views/SListView.h"
#include "Widgets/SCompoundWidget.h"
#include "PTSettings.h"
#include "UI/PTStyle.h"
#include "UI/SPTMenuLayout.h"

class APTSubsystem;
class SWidgetSwitcher;
class SBorder;
class SButton;
class SImage;
struct FPTTeleport;
struct FPTSkin;
struct FPTSavedSorting;

/** The main toolkit window: icon sidebar on the left, pages on the right. */
class SPTMenu : public SCompoundWidget
{
public:
	/** set by UI/SPTMenu_Dev.cpp when it is built in (null without it): content of the dev tools window */
	static TSharedRef<SWidget> (*DevTools)(SPTMenu& Menu);
	SLATE_BEGIN_ARGS(SPTMenu) {}
		SLATE_ARGUMENT(APTSubsystem*, Subsystem)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual ~SPTMenu() override;

	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;

	/** ring: a click next to the panel in the middle closes it (not a click on a control, that one does its job) */
	void ClosePanelOnOutsideClick(const FVector2D& ScreenPosition, bool bInfoWasOpen);
	/** ring / edge bar: a click next to the menu (APTSubsystem::MenuBackdrop) */
	FReply OnBackdropClicked(const FPointerEvent& MouseEvent);

	/** The menu is built once and kept: called when it is put on screen / taken off */
	void OnMenuShown();

	/** side bar: where the Settings page stands, kept when a theme or a language builds the menu again */
	float GetSettingsScroll() const;
	void SetSettingsScroll(float Offset);
	void OnMenuHidden();
	/** true when the item or research list changed size since the menu was built (e.g. built before the game was ready) */
	bool IsStale() const;
	/** the "Machine inspect" side panel is open: the window shows a sample that can be dragged */
	bool IsInspectPanelOpen() const { return bInspectPanelOpen && IsPanelPage(8); }
	/** teleports changed: stars and names are updated in place; bAllowRebuild = rows added / deleted / moved are put
	    in place (only from OnSlatePreTick, never inside a click on a row). Kept rows are reused, never rebuilt. */
	void SyncTeleportList(bool bAllowRebuild);
	/** runs before Slate lays out and draws the frame: list rebuilds here never show a half-built frame */
	void OnSlatePreTick(float DeltaTime);
	FDelegateHandle PreTickHandle;

private:
	/** easter egg: 5 quick clicks on the logo let a Lizard Doggo walk along the bottom edge of the window */
	TSharedPtr<class SPTDoggo> Doggo;
	/** easter egg: blue rose (20 %), afterwards faint over the window and as logo until the game is closed */
	TSharedPtr<class SPTRose> Rose;      // in front of the window: the bloom
	TSharedPtr<class SPTRose> RoseBack;  // behind the cards: faint, static
	/** easter egg: mascot Iris, left of the window, comes with the rose */
	TSharedPtr<class SPTIris> Iris;
	TSharedPtr<class SImage> LogoImage;
	int32 LogoClicks = 0;
	double LastLogoClick = 0.0;
	FReply OnLogoClicked();
	/** easter egg: row at the bottom of the window once the rose was found (card see-through, Iris on/off + size, rose look on/off) */
	TSharedRef<SWidget> MakeRoseSettings();

	/** which shape the menu has (setting menuLayout); fixed while it is built, a change builds it again */
	EPTMenuLayout Layout = EPTMenuLayout::Window;
	// parts every layout has, and the frame of each layout around them
	TSharedRef<SWidget> MakeLogo();
	TSharedRef<SWidget> MakeIrisButton();
	TSharedRef<SWidget> MakePlayerName();
	TSharedRef<SWidget> MakeWelcome();
	TSharedRef<SWidget> MakePlayersButton();
	TSharedRef<SWidget> MakeWindowCloseButton();
	/** behind the cards: rose (easter egg) and snow; in front of the menu: rose bloom and doggo (easter eggs). Clicks go through */
	TSharedRef<SWidget> MakeBackLayer(float RoseSize);
	TSharedRef<SWidget> MakeFrontLayer();
	TSharedRef<SWidget> MakeWindowFrame();
	/** size of the whole menu area (the screen) in Slate units */
	FVector2D GetScreenSize() const;
	/** Iris (easter egg) next to the menu */
	float GetIrisHeight() const;
	FVector2D GetIrisOffset() const;
	/** the page is on screen now (page changed, menu opened) */
	void OnPageShown();
	/** a side panel is open; asked once per frame (OnSlatePreTick) */
	bool bPanelOpen = false;

	// artwork of the menu theme (SPTMenu_Theme.cpp, UI/PTTheme); all of it is nothing in the default look
	/** a picture of the theme in the menu color. bMirrored: flipped left / right */
	TSharedRef<SWidget> MakeThemeArt(const TCHAR* Name, bool bFill = false, bool bMirrored = false) const;
	/** screws, corner marks, petals ... of a card, behind its content */
	TSharedRef<SWidget> MakeThemeCardDeco() const;
	/** small mark in front of a card title */
	TSharedRef<SWidget> MakeThemeGlyph() const;
	/** 0..1, the slider of the easter egg */
	static float GetCardOpacity();
	/** small pattern of a page or card; bCard: fades with the see-through cards */
	TSharedRef<SWidget> MakeThemePattern(bool bCard) const;
	/** line on top of the window or bar */
	TSharedRef<SWidget> MakeThemeTopLine() const;
	/** drawing in the free space at the bottom of a page of the edge bar */
	TSharedRef<SWidget> MakeThemePageArt();
	/** strip along the free side of the edge bar */
	TSharedRef<SWidget> MakeThemeEdgeStrip();
	/** the rail of the edge bar is painted in the menu color */
	bool IsRailInAccent() const;
	TSharedRef<SWidget> MakeThemeGroup();

	// edge bar (SPTMenu_Edge.cpp)
	TSharedRef<SWidget> MakeEdgeFrame();
	TSharedRef<SWidget> MakeEdgeRail();
	TSharedRef<SWidget> ArrangeEdgePage(int32 Page);
	TSharedRef<SWidget> MakeEdgeTextButton(TAttribute<FText> Label, const FText& Tooltip, TFunction<bool()> IsOn, TFunction<void()> OnClick);
	void SetEdgeCollapsed(bool bCollapsed);
	float GetEdgeWidth() const;
	bool bEdgeRight = false;
	bool bEdgeCollapsed = false;

	// ring (SPTMenu_Ring.cpp)
	TSharedRef<SWidget> MakeRingFrame();
	TSharedRef<SWidget> ArrangeRingPage(int32 Page);
	TSharedRef<SWidget> MakeRingColumns(TSharedRef<SWidget> Left, TSharedRef<SWidget> Right);
	/** card with a line in the menu color at the side of the ring */
	TSharedRef<SWidget> MakeRingCard(TSharedRef<SWidget> Card, bool bLeft);
	/** width of a column of cards, and of the room between the two columns */
	float GetRingCardWidth() const;
	float GetRingGap() const;
	/** ring: these side panels are cards of their page (always there, no button to open them) */
	bool IsPanelInPage(FName PanelId) const;
	bool IsPanelInPage(const bool* OpenFlag) const;
	TMap<FName, TSharedPtr<SWidget>> PagePanels;
	bool bMakingPagePanel = false;

	/** "Layout" card on the Settings page */
	TSharedRef<SWidget> MakeLayoutGroup();

	// building blocks
	static const TArray<FPTMenuTab>& GetTabs();
	static FText ShortPageName(int32 Page);
	TSharedRef<SWidget> MakeSidebar();
	TSharedRef<SWidget> MakeTabButton(int32 Index, const FString& IconName, const FText& Tooltip);
	TSharedRef<SWidget> MakeGroup(const FText& Title, TSharedRef<SWidget> Content, TSharedPtr<SWidget> HeaderExtra = nullptr);
	/** outline + background of a card, Body inside */
	TSharedRef<SWidget> MakeCardFrame(TSharedRef<SWidget> Body);
	/** always visible small text; MakeInfo texts go behind the card's "i" button */
	TSharedRef<SWidget> MakeNote(const FText& Text);
	/** name + explanation pairs under the rows of a side panel (name normal, explanation dim below it) */
	TSharedRef<SWidget> MakeLegend(std::initializer_list<TPair<FText, FText>> Entries);
	TSharedRef<SWidget> MakeHeaderButton(const FText& Label, const FLinearColor& Color, TFunction<bool()> IsActive, TFunction<void()> OnClick, const FText& Tooltip);
	/** help texts made since the last card, claimed by the next MakeGroup */
	TArray<FText> PendingInfoTexts;
	/** "i" button: opens a popup with the help text next to it */
	TSharedRef<SWidget> MakeInfoButton(const FText& Title, const FText& Body);
	void CloseInfoPopup();
	FVector2D GetInfoPopupPosition() const;
	TSharedPtr<SWidget> InfoPopup;
	TWeakPtr<SWidget> InfoAnchor;
	int32 InfoOpenId = INDEX_NONE;
	int32 NextInfoId = 0;
	FText InfoTitle;
	FText InfoBody;
	TSharedPtr<class SBox> InfoBodyBox;
	/** popup text: one line per function, "Name: text" with the name in the accent color */
	TSharedRef<SWidget> MakeInfoBody(const FText& Body);
	TSharedRef<SWidget> MakeDisplayPage();
	bool bUnresearchRiskOpen = false;
	FText MassUpgradeResult;
	double MassUpgradeResultTime = -100.0;
	void ShowMassUpgradeResult(const FText& Text) { MassUpgradeResult = Text; MassUpgradeResultTime = FPlatformTime::Seconds(); }
	/** OutLabel: the label's text block, for a label that changes (set it through a state visual, not a binding) */
	TSharedRef<SWidget> MakeToggle(const FText& Label, TFunction<bool()> Getter, TFunction<void(bool)> Setter, const FText& Tooltip = FText::GetEmpty(), TSharedPtr<class STextBlock>* OutLabel = nullptr);
	/** the switch itself (box + label), without the favorite star and without registering it (MakeToggle adds both) */
	TSharedRef<SWidget> MakeToggleButton(const FText& Label, TFunction<bool()> Getter, TFunction<void(bool)> Setter, const FText& Tooltip, TSharedPtr<class STextBlock>* OutLabel);
	/** false for switches that make no sense alone (bar position lock, vertical, the bars' own show switches) */
	static bool CanFavoriteToggle(const FString& Key);
	/** page being built in Construct (stored with each registered switch), -1 = side panels */
	int32 BuildingPage = -1;
	/** colors that follow an on/off state (switches, tabs, choice rows, title buttons): set when the state changes
	    instead of asked every frame; RefreshStateVisuals runs on clicks, when the menu opens and 4x per second while open */
	struct FStateVisual
	{
		TFunction<bool()> IsOn;
		TFunction<void(bool, const FLinearColor&)> Apply;
		FLinearColor Accent = FLinearColor::Black;
		bool bShown = false;
	};
	TArray<FStateVisual> StateVisuals;
	double NextToggleRefresh = 0.0;
	void AddStateVisual(TFunction<bool()> IsOn, TFunction<void(bool, const FLinearColor&)> Apply);
	/** multiplayer: true when joined or hosting (the purple host-only labels and the hint bar at the bottom) */
	bool IsMultiplayer() const;
	/** a toggle label (MakeToggle OutLabel) that only works for the host: purple in multiplayer */
	void MarkHostOnly(const TSharedPtr<class STextBlock>& Label);
	TSharedRef<SWidget> MakeHostOnlyBar();
	TSet<const class STextBlock*> HostOnlyLabels;
	/** admin panel: a menu text (toggle, button row, slider, card title) whose option the host can forbid turns purple
	 *  on a joined client while it is forbidden; found by the text's LOCTEXT key (PTPerm::ForMenuKey) */
	bool FindPerm(const FText& Label, uint8& OutPerm) const;
	bool IsPermDeniedHere(uint8 Perm) const;
	TSharedRef<class STextBlock> PermTint(TSharedRef<class STextBlock> Text, const FText& Label, const FLinearColor& Normal);
	/** game update protection: a menu text whose feature is turned off for this game session (PTCompat::ForMenuKey) is red,
	 *  its switch does nothing; the red line at the bottom (MakeCompatBar, below the host line) says why */
	bool FindCompat(const FText& Label, uint8& OutFeature) const;
	TSharedRef<SWidget> MakeCompatBar();
	void RefreshStateVisuals();
	/** outline + text in the accent color while IsOn (panel buttons, choice buttons) */
	void AddAccentOnOff(const TSharedPtr<class SBorder>& Box, const TSharedPtr<class STextBlock>& Text, TFunction<bool()> IsOn);
	/** text block whose color is the accent color (set again only when the menu color changes) */
	TSharedRef<class STextBlock> TrackAccent(TSharedRef<class STextBlock> Text);
	TSharedRef<SWidget> MakeButton(const FText& Label, TFunction<void()> OnClick);
	/** flat button (20 px) for a title line: the text keeps its size, MakeButton would shrink it to fit its padding */
	TSharedRef<SWidget> MakeTitleButton(const FText& Label, const FText& Tooltip, TFunction<void()> OnClick);
	TSharedRef<SWidget> MakeLabeledButton(const FText& Label, const FText& ButtonText, TFunction<void()> OnClick);
	/** "Button width" / "Button height" sliders of an on-screen bar (50 - 200 %) */
	TSharedRef<SWidget> MakeBarSizeSliders(float FPTSettings::* Width, float FPTSettings::* Height);
	TSharedRef<SWidget> MakeSlider(const FText& Label, float Min, float Max, TFunction<float()> Getter, TFunction<void(float)> Setter, TFunction<FText(float)> Format);
	TSharedRef<SWidget> MakeInfo(const FText& Text);
	/** search field with a small X on the left that clears it (X only shown while there is text) */
	TSharedRef<SWidget> MakeSearchBox(const FText& Hint, TFunction<void(const FText&)> OnChanged);
	/** Button that needs two clicks ("Sure?") before it runs Action; result goes to Status */
	TSharedRef<SWidget> MakeConfirmButton(const FText& Label, const FText& ButtonText, TFunction<FText()> Action, FText* Status);
	TSharedRef<SWidget> MakeChoiceRow(const TArray<int32>& Values, TFunction<int32()> Getter, TFunction<void(int32)> Setter, const FString& Prefix);
	/** Items page: own "Give me" amount next to the fixed ones */
	TSharedRef<SWidget> MakeCustomGiveBox();
	TSharedRef<SWidget> MakeTwoColumns(TSharedRef<SWidget> Left, TSharedRef<SWidget> Right);
	/** hands in a card of the page being built (BuildingPage); cards of a column stand in the order they were added */
	void AddCard(FName Id, EPTCardPlace Place, TSharedRef<SWidget> Card, int32 Band = 0);
	/** puts the cards of a page into their places */
	TSharedRef<SWidget> ArrangePage(int32 Page);
	TArray<FPTMenuCard> PageCards;
	/** a page that is taller than its place scrolls (ring: as it is, its columns scroll on their own) */
	TSharedRef<SWidget> MakePageScroll(TSharedRef<SWidget> Content, TSharedPtr<class SScrollBox>* OutScroll = nullptr);
	/** hands in a side panel, MakeSidePanelLayer puts all of them on screen */
	void AddSidePanel(FName Id, TFunction<bool()> IsOpen, TFunction<TSharedRef<SWidget>()> MakePanel, bool bFullHeight = true);
	void AddSidePanels();
	TSharedRef<SWidget> MakeSidePanelLayer();
	TArray<FPTMenuPanel> SidePanels;

	// pages
	TSharedRef<SWidget> MakeMovementPage();
	TSharedRef<SWidget> MakeFactoryPage();
	TSharedRef<SWidget> MakeResearchPage();
	TSharedRef<SWidget> MakeItemsPage();
	TSharedRef<SWidget> MakeWorldPage();
	TSharedRef<SWidget> MakeChatPage();
	TSharedRef<SWidget> MakeSettingsPage();
	TSharedRef<SWidget> MakeFlyPresetRow();
	/** fly speeds: panel to the right of the window (Movement page), one slider per preset */
	TSharedRef<SWidget> MakeFlySpeedPanel();
	bool bFlySpeedPanelOpen = false;
	/** keys for fly on / off and the speeds: panel to the right of the window, button next to "Fly" */
	TSharedRef<SWidget> MakeFlyKeysPanel();
	bool bFlyKeysPanelOpen = false;
	FText KeysClearStatus; // under "Clear all" on the Settings page
	/** own hoverpack values: panel to the right of the window (Movement page), one slider per value */
	TSharedRef<SWidget> MakeHoverpackPanel();
	bool bHoverpackPanelOpen = false;
	/** machine inspect: panel to the right of the window (Display page), what the window shows and its background */
	TSharedRef<SWidget> MakeInspectPanel();
	TSharedRef<SWidget> MakeInspectPartRow(EPTInspectPart Part, const FText& Name, const FText& Desc);
	bool bInspectPanelOpen = false;
	TSharedRef<SWidget> MakeTeleportPage();
	/** Resource filter: panel that opens to the right of the window (World page) */
	TSharedRef<SWidget> MakeResourceFilterPanel();
	/** Language: button next to the close button, panel to the right of the window (flags + Auto) */
	TSharedRef<SWidget> MakeLanguageButton();
	TSharedRef<SWidget> MakeLanguagePanel();
	/** Christmas look on / off: small tree left of the flag, only there from 1 Dec to 15 Jan (setting christmasOff) */
	TSharedRef<SWidget> MakeChristmasButton();
	/** Menu color panel (Settings page, "+" next to the colors): hue / saturation / brightness bars like the game's
	    color picker, a color code (hex) field and the player's saved colors. Built once; follows the menu color
	    through a state visual, the bars only draw again (no rebuild). */
	TSharedRef<SWidget> MakeColorPanel();
	bool bColorPanelOpen = false;
	/** color square with outline (Settings card and color panel); OutOutline / OutFill for later color changes */
	TSharedRef<SWidget> MakeColorSwatch(const FLinearColor& Color, TFunction<void()> OnClick, const FText& Tooltip,
		TSharedPtr<class SBorder>* OutOutline = nullptr, TSharedPtr<class SBorder>* OutFill = nullptr);
	/** saved color i (or nothing): one swatch of a fixed pool, its color and visibility are set by SyncCustomSwatches */
	TSharedRef<SWidget> MakeCustomSwatch(int32 Index);
	struct FCustomSwatch
	{
		int32 Index = 0;
		TWeakPtr<SWidget> Root;
		TWeakPtr<class SBorder> Fill;
	};
	TArray<FCustomSwatch> CustomSwatches;
	TSharedPtr<SWidget> CustomSwatchRow;      // saved colors in the Settings card (hidden while there are none)
	TSharedPtr<SWidget> PickerSavedEmpty;     // "no saved colors" note in the panel
	/** saved colors changed (save, remove, load): swatches get their colors, unused ones are hidden */
	void SyncCustomSwatches();
	/** picker color: hue kept even when saturation or brightness is 0 */
	TSharedPtr<FVector3f> PickerHsv;
	TArray<TSharedPtr<class SPTColorBar>> PickerBars;
	TSharedPtr<class STextBlock> PickerNumbers[3];
	TSharedPtr<class SBorder> PickerPreview;
	TSharedPtr<class SEditableTextBox> PickerHexBox;
	TSharedPtr<SWidget> PickerHexError;
	/** a bar moved / a code was entered: that becomes the menu color (saved when bSave) */
	void ApplyPickerColor(bool bSave);
	/** bars, numbers, preview and code show the picker color */
	void SyncPickerWidgets();
	/** menu color changed: the other menu parts follow before the next frame is drawn (OnSlatePreTick) */
	bool bAccentRefreshPending = false;
	void SaveCurrentColor();
	void RemoveCurrentColor();
	TSharedRef<SWidget> MakeLanguageRow(const FString& Setting, const FString& FlagIcon, TAttribute<FText> Name);
	bool bLanguagePanelOpen = false;
	/** side panels (language, filters, unresearch risk) share one place: opening one closes the others */
	void CloseSidePanels();
	/** frame of every side panel: title line (title, "i" button when Info is set, close X), Body below it.
	    OnClose only clears the panel's flag; the help popup is closed and the state colors follow here. */
	TSharedRef<SWidget> MakeSidePanel(const FText& Title, const FText& Info, TFunction<void()> OnClose, TSharedRef<SWidget> Body,
		const FLinearColor& TitleColor = PTStyle::TextTitle);
	/** puts a side panel right next to the window (moves with it); shown while IsOpen. bFullHeight: as tall as the window */
	TSharedRef<SWidget> MakeSidePanelSlot(TFunction<bool()> IsOpen, TSharedRef<SWidget> Panel, bool bFullHeight = true);
	TSharedRef<SWidget> MakePurityButton(int32 Purity, const FText& Label, const FLinearColor& Color);
	void RebuildResourceFilter();
	bool bResourceFilterOpen = false;
	bool bCollectibleFilterOpen = false;
	TSharedRef<SWidget> MakeCollectibleFilterPanel();
	void RebuildCollectibleFilter();
	TSharedPtr<class SVerticalBox> CollectibleFilterList;
	TArray<TSharedPtr<FSlateBrush>> CollectibleBrushes;
	TSharedRef<SWidget> MakeRiskPanel();
	/** time bar values (Display page): which of session / in-game / local time the bar shows, at least one stays on.
	    Built once; check boxes follow the settings through RefreshStateVisuals (no rebuild). */
	TSharedRef<SWidget> MakeTimeBarPanel();
	TSharedRef<SWidget> MakeTimeBarPartRow(int32 Part, const FText& Name, const FText& Desc);
	/** check box row of the side panels where the last checked one can not be unchecked (time bar, unlimited length) */
	/** IsUsed: is the switch on that the list belongs to? If not, the row is gray (a checked one keeps a gray check mark) */
	/** IconClasses: item descriptor class names (first one the game has loaded wins), the game's icon is shown before the name */
	TSharedRef<SWidget> MakeLockedCheckRow(const FText& Name, const FText& Desc, TFunction<bool()> IsOn, TFunction<bool()> IsLast, TFunction<void()> Toggle,
		const TArray<FString>& IconClasses = TArray<FString>(), TFunction<bool()> IsUsed = nullptr);
	/** unlimited length (Factory page): belts, pipes, lifts, power wires, vehicle paths one by one, at least one stays on */
	TSharedRef<SWidget> MakeLengthPanel();
	TSharedRef<SWidget> MakeLengthTypeRow(int32 Type, const FText& Name, const FText& Desc, const TArray<FString>& IconClasses);
	bool bLengthPanelOpen = false;
	/** fill / trash list (Factory page), display only. Rows are built when the panel opens and when the subsystem's list
	    changes (revision, checked in OnSlatePreTick only while it is open), never per frame. */
	TSharedRef<SWidget> MakeInfListPanel();
	void RebuildInfList();
	bool bInfListPanelOpen = false;
	/** Vehicles card (Factory page): which of vehicles / trains get full speed in curves (Kind 0) or uphill (Kind 1).
	    Both unchecked = the row is off; switching the row on again checks both. */
	TSharedRef<SWidget> MakeVehSpeedPanel(int32 Kind);
	bool bVehSpeedPanelOpen[2] = { false, false };
	/** Resource nodes card (Factory page): which purity "All nodes" sets (impure / normal / pure, one at a time) */
	TSharedRef<SWidget> MakeNodePurityPanel();
	bool bNodePurityPanelOpen = false;
	/** Production card (Factory page): belt tier whose rate the dimensional depot upload gets (Mk.1 .. Mk.6, one at a time) */
	TSharedRef<SWidget> MakeDepotUploadPanel();
	bool bDepotUploadPanelOpen = false;
	/** button right of a menu row that opens / closes one of the side panels (accent while open); OnOpen fills the panel */
	TSharedRef<SWidget> MakePanelButton(const FText& Label, const FText& Tooltip, bool* OpenFlag, TFunction<void()> OnOpen = nullptr);
	/** Quick page (index 10, SPTMenu_Quick.cpp, 2.0.1): favorite switches (drag to sort), the most used ones and the
	    quick bar settings. Rows are made once per switch from the registered switches (APTSubsystem::FindToggle) and
	    only re-slotted; favorites follow in OnSlatePreTick, "most used" only when the page is opened (no row jumps
	    away under the cursor). */
	static constexpr int32 QuickTab = 10;
	TSharedRef<SWidget> MakeQuickPage();
	TSharedRef<SWidget> MakeQuickRow(const FString& Key, bool bFavorite);
	static FText PageName(int32 Page);
	void SyncQuickPage();
	void SlotQuickRows(const TSharedPtr<class SVerticalBox>& List, const TMap<FString, TSharedPtr<SWidget>>& Rows, const TArray<FString>& Order, const FText& Empty);
	void StartQuickDrag(const FString& Key);
	void TickQuickDrag(float DeltaTime);
	void StopQuickDrag(bool bSave);
	TSharedPtr<class SVerticalBox> QuickFavList;
	TSharedPtr<class SVerticalBox> QuickUsedList;
	TSharedPtr<class SScrollBox> QuickScroll;
	TSharedPtr<class SScrollBox> SettingsScroll;
	TMap<FString, TSharedPtr<SWidget>> QuickFavRows;
	TMap<FString, TWeakPtr<class SBorder>> QuickFavRowBorders;
	TMap<FString, TSharedPtr<SWidget>> QuickUsedRows;
	TArray<FString> QuickFavShown;
	TArray<FString> QuickUsedShown;
	int32 QuickRevision = -1;
	bool bQuickUsedDirty = true;
	FString QuickDragKey;
	TArray<FString> QuickDragOrder;
	/** Active page (index 11, SPTMenu_Active.cpp, 2.0.1): every switch that is on, as cards "Page / Card"; opened by the
	    "N active" button at the top right, no sidebar button. MakeToggle notes each switch (NoteSwitch), the MakeGroup
	    around it gives it its card (ClaimSwitches). The count follows in RefreshStateVisuals, the page in OnSlatePreTick. */
	static constexpr int32 ActivePage = 11;
	struct FActiveSwitch
	{
		FString Key;
		FText Label;
		FText Tooltip;
		TFunction<bool()> Get;
		TFunction<void(bool)> Set;
		int32 Page = -1;
		int32 Card = INDEX_NONE;
		FText CardTitle;
		int32 Compat = INDEX_NONE; // EPTCompat, INDEX_NONE = not covered by the game update protection
		bool bShown = false;       // has a row on the page since it was opened
		TSharedPtr<SWidget> Row;   // made when first shown, then kept
	};
	struct FActiveCard
	{
		TSharedPtr<SWidget> Widget;
		TSharedPtr<class SVerticalBox> Rows;
	};
	TSharedRef<SWidget> NoteSwitch(TSharedRef<SWidget> Row, const FText& Label, TFunction<bool()> Getter, TFunction<void(bool)> Setter, const FText& Tooltip);
	void ClaimSwitches(SWidget& Content, const FText& CardTitle, int32 Card);
	bool IsSwitchActive(const FActiveSwitch& Switch) const;
	void UpdateActiveCount();
	TSharedRef<SWidget> MakeActiveButton();
	TSharedRef<SWidget> MakeActivePage();
	TSharedPtr<SWidget> MakeActiveExtra(const FString& Key);
	TSharedRef<SWidget> MakeActiveRow(const FActiveSwitch& Switch);
	FActiveCard MakeActiveCard(int32 Page, const FText& Title);
	void SyncActivePage();
	/** noted, not in a card yet (by the row's widget) */
	TMap<const SWidget*, FActiveSwitch> PendingSwitches;
	TArray<FActiveSwitch> ActiveSwitches;
	TMap<int32, FActiveCard> ActiveCards;
	int32 NextActiveCard = 0;
	int32 ActiveCount = -1;
	bool bActiveDirty = true;  // page opened: show what is on now
	bool bActiveGrown = false; // something was switched on that has no row yet
	/** page to go back to when the button is clicked again */
	int32 ActiveReturnTab = 0;
	TSharedPtr<class STextBlock> ActiveCountText;
	TSharedPtr<class SVerticalBox> ActiveColumns[2];
	TSharedPtr<class SScrollBox> ActiveScroll;
	TSharedPtr<SWidget> ActiveEmptyNote;
	/** side panels of a page also open next to the Active page */
	bool IsPanelPage(int32 Page) const { return ActiveTab == Page || ActiveTab == ActivePage; }
	/** Skins page (index 12, SPTMenu_Skins.cpp): skins of other mods; page and button are only there while one is installed */
	static constexpr int32 SkinsPage = 12;
	TSharedRef<SWidget> MakeSkinsPage();
	void FillSkinsPage();
	/** the list of skins changed: tiles and button follow */
	void RefreshSkinsPage();
	TSharedRef<SWidget> MakeSkinTile(const FPTSkin& Skin, bool bPreview);
	/** ring: its pictures have ten sectors, so Skins stands next to Iris below it */
	TSharedRef<SWidget> MakeSkinsButton();
	TSharedPtr<class SBox> SkinsBox;
	bool bHasSkins = false;
	/** example skins to look at the page without a skin mod: only filled by the dev tools (SPTMenu_Dev.cpp) */
	static TArray<FPTSkin> PreviewSkins;
	static FString PreviewSkinChosen;
	/** Iris page (index 9, SPTMenu_Iris.cpp): Iris in the game, player model, equipment, wings */
	TSharedRef<SWidget> MakeIrisPage();
	/** button of a choice row on the Iris page (player model, wings, place): text wraps instead of shrinking */
	TSharedRef<SWidget> MakeIrisChoiceButton(const FText& Label, const FText& Tip, TFunction<bool()> IsOn, TFunction<void()> OnClick);
	/** "Place on screen" + "Default place" under "In game" */
	TSharedRef<SWidget> MakeIrisPlaceRow();
	// developer / test tools: UI/SPTMenu_Dev.cpp registers them itself, so that file can be left out of a release
	friend struct FPTMenuDev;
	// the dev tools window: opened / closed by a double click on the player name (developer only), floats on its own, draggable
	TSharedRef<SWidget> MakeDevWindow();
	TSharedPtr<SBox> DevWindow;
	bool bDevWindowOpen = false;
	bool bDraggingDev = false;
	FVector2D DevOffset = FVector2D::ZeroVector;
	bool bDevPlaced = false;
	TSharedPtr<class SVerticalBox> InfList;
	/** machine type dropdown above the list (All + every type that has jobs) and the stop button of the chosen type.
	    The dropdown is built once; its options are only refilled in RebuildInfList. */
	struct FPTInfTypeOption
	{
		TWeakObjectPtr<UClass> Type;
		FText Label;
	};
	TArray<TSharedPtr<FPTInfTypeOption>> InfTypeOptions;
	TSharedPtr<SComboBox<TSharedPtr<FPTInfTypeOption>>> InfTypeCombo;
	TSharedPtr<class STextBlock> InfTypeComboText;
	TSharedPtr<class SBox> InfStopTypeBox;
	TSharedPtr<class SVerticalBox> InfFilterBox;
	/** chosen machine type, nullptr = all; a click only sets it, the list is rebuilt before the next frame */
	TWeakObjectPtr<UClass> InfListFilter;
	TArray<TSharedPtr<FSlateBrush>> InfListBrushes;
	int32 InfListRevision = -1;
	bool bTimeBarPanelOpen = false;
	/** creature filter (health bars): enemies or passive creatures */
	TSharedRef<SWidget> MakeCreatureFilterPanel(bool bPassive);
	void RebuildCreatureFilter(bool bPassive);
	TSharedRef<SWidget> MakeCreatureOptionButton(int32 Kind, bool bNames, const FText& Label);
	bool bCreatureFilterOpen[2] = { false, false };
	TSharedPtr<class SVerticalBox> CreatureFilterList[2];
	TArray<TSharedPtr<FSlateBrush>> CreatureBrushes[2];
	TSharedPtr<class SScrollBox> ResourceScroll;
	TSharedPtr<class SVerticalBox> ResourceFilterList;
	TArray<TSharedPtr<FSlateBrush>> ResourceBrushes;
	void RebuildTeleportList();
	/** one row of the list (star, name, coordinates, grip, Go, Delete); kept in TeleportRows */
	void MakeTeleportRow(const FPTTeleport& T);
	/** puts the kept rows into the list in this order (no row is rebuilt) */
	void SlotTeleportRows(const TArray<int32>& Order);
	TSharedPtr<class SVerticalBox> TeleportList;
	TSharedPtr<class SScrollBox> TeleportScroll;
	/** rows in the order they are shown, and the widgets that change without a rebuild */
	TArray<int32> TeleportShownOrder;
	TMap<int32, TSharedPtr<SWidget>> TeleportRows;
	TMap<int32, TWeakPtr<class SBorder>> TeleportRowBorders;
	/** drag by the grip: the rows move while dragging, the new order is saved on release */
	void StartTeleportDrag(int32 Id);
	void TickTeleportDrag(float DeltaTime);
	void StopTeleportDrag(bool bSave);
	int32 TeleportDragId = INDEX_NONE;
	TArray<int32> TeleportDragOrder;
	/** grip of the drag lists (3 x 3 dots): OnGrab runs on left mouse down, the drag is followed in OnSlatePreTick */
	TSharedRef<SWidget> MakeDragGrip(const FText& Tooltip, TFunction<void()> OnGrab);
	/** item favorites panel (Items page): list of the favorites, drag to change the order of the favorites bar.
	    Same idea as the teleport list: rows are kept and only re-slotted, all changes before the frame is drawn. */
	TSharedRef<SWidget> MakeFavoritesPanel();
	void MakeFavoriteRow(const FString& ClassName);
	void SlotFavoriteRows(const TArray<FString>& Order);
	void SyncFavoriteList();
	void StartFavoriteDrag(const FString& ClassName);
	void TickFavoriteDrag(float DeltaTime);
	void StopFavoriteDrag(bool bSave);
	bool bFavoritesPanelOpen = false;
	TSharedPtr<class SVerticalBox> FavoriteList;
	TSharedPtr<class SScrollBox> FavoriteScroll;
	TMap<FString, TSharedPtr<SWidget>> FavoriteRows;
	TMap<FString, TWeakPtr<class SBorder>> FavoriteRowBorders;
	TArray<FString> FavoriteShownOrder;
	int32 FavoriteListRevision = -1;
	FString FavoriteDragKey;
	TArray<FString> FavoriteDragOrder;
	TMap<int32, TWeakPtr<class SImage>> TeleportStars;
	TMap<int32, TWeakPtr<class SButton>> TeleportStarButtons;
	TMap<int32, TWeakPtr<class SEditableTextBox>> TeleportNameBoxes;
	int32 TeleportBuiltRevision = -1;
	FString NewTeleportName;
	TSharedPtr<class SEditableTextBox> NewTeleportBox;
	FText TeleportStatus;
	/** Players panel (Teleport page, multiplayer): block switch, accept / decline keys, other players with Go to / Bring.
	    The rows are rebuilt (in OnSlatePreTick) only when players come or go. */
	TSharedRef<SWidget> MakePlayersPanel();
	void SyncPlayerList();
	bool bPlayersPanelOpen = false;
	TSharedPtr<class SVerticalBox> PlayerList;
	TArray<TWeakObjectPtr<class APlayerState>> PlayerListShown;
	TArray<FString> PlayerListNames;
	double NextPlayerListCheck = 0.0;
	/** result of the last "Reload blueprints" click (Factory page, Building card) */
	FText BlueprintStatus;
	/** "Sorting from another world": the worlds with remembered categories, filled when the list opens */
	TArray<TSharedPtr<FPTSavedSorting>> SortingOptions;
	/** creature hostility dropdown (World page): 0 default, 1 passive, 2 retaliate */
	TArray<TSharedPtr<int32>> HostilityOptions;
	/** settings profiles (Settings page, Profiles card): dropdown entries = profile index */
	TArray<TSharedPtr<int32>> ProfileOptions;
	TSharedPtr<SComboBox<TSharedPtr<int32>>> ProfileCombo;
	TSharedPtr<class SEditableTextBox> ProfileNameBox;
	/** result of the last New / Rename / Delete click, shown under the buttons */
	FText ProfileStatus;
	bool bProfileStatusError = false;
	void RefreshProfileOptions();
	void SetProfileStatus(uint8 Result, const FText& OkText);
	TSharedRef<SWidget> MakeProfilesGroup();
	TSharedPtr<FPTSavedSorting> SortingChoice;
	TSharedPtr<SComboBox<TSharedPtr<FPTSavedSorting>>> SortingCombo;
	void RefreshSortingOptions();
	static FText SortingLabel(const TSharedPtr<FPTSavedSorting>& Option);
	int32 PendingDeleteTeleport = -1;
	double PendingDeleteTime = 0.0;
	/** Key binding row (Index = PTBind): click, then press the new key (Esc cancels) */
	TSharedRef<SWidget> MakeKeyRow(int32 Index, const FText& Label);

	/** the menu color as it is shown: in a menu theme made a bit lighter or darker until it can be read */
	FLinearColor GetAccent() const;
	/** the menu color the player picked (settings) */
	FLinearColor GetPickedAccent() const;
	APTSubsystem* Sub() const { return Subsystem.Get(); }

	TWeakObjectPtr<APTSubsystem> Subsystem;
	void SetActiveTab(int32 Index);

	TSharedPtr<SWidgetSwitcher> Pages;
	TSharedPtr<SWidget> Window;
	/** window layout: the purple and the red line, in their own box right below the window */
	TSharedPtr<SWidget> BelowWindow;
	TSharedRef<SWidget> MakeBelowWindow();
	bool IsOnWindow(const FVector2D& ScreenPosition) const;
	int32 ActiveTab = 0;
	/** page to go back to when the Iris button is clicked again on the Iris page (9) */
	int32 IrisReturnTab = 0;

	/** Menu animations (1.1.6): the page fades / slides in when the tab changes, sidebar icons light up and grow a little
	    on hover, the selected tab blends in. Driven from OnSlatePreTick only while something moves (bAnimating),
	    no bindings and nothing per frame when the menu is still. */
	struct FTabAnim
	{
		int32 Index = 0;
		TWeakPtr<SButton> Button;
		TWeakPtr<SBorder> Box;
		TWeakPtr<SImage> Image;
		TWeakPtr<class STextBlock> Name; // edge bar only
		TWeakPtr<SImage> Strip;          // edge bar only
		TWeakPtr<SWidget> OnArt;         // edge bar with a menu theme: picture of the open tab
		float Hover = 0.f;    // 0 = not hovered, 1 = hovered
		float Selected = 0.f; // 0 = other tab, 1 = this tab is open
	};
	TArray<FTabAnim> TabAnims;
	float PageFade = 1.f; // 0 = page just switched, 1 = fully shown
	bool bAnimating = false;
	void StartAnim() { bAnimating = true; }
	/** steps all running animations; clears bAnimating once everything has arrived */
	void TickAnim(float DeltaTime);
	void ApplyTabVisual(const FTabAnim& Tab) const;
	/** jumps every animation to its end (menu closed) */
	void FinishAnims();
	FVector2D WindowOffset = FVector2D::ZeroVector;
	bool bDragging = false;

	// items page
	FString ItemFilter;
	FText ItemStatus;
	FText ResearchStatus;
	TArray<TSharedPtr<FSlateBrush>> ItemBrushes;
	/** item grid: a tile view only makes the tiles that are on screen (not all ~200 at once) */
	TSharedRef<SWidget> MakeItemTile(int32 Index);
	TArray<TSharedPtr<int32>> ItemRows; // indices into the item list: favorites first, filtered by the search
	/** one entry per item, kept so the tile view reuses its tiles when the order changes (favorite, search) */
	TArray<TSharedPtr<int32>> ItemIndexPool;
	TSharedPtr<STileView<TSharedPtr<int32>>> ItemGrid;
	FString ItemGridFilter; // filter ItemRows was made with
	bool bItemGridDirty = false;
	int32 ItemGridFavoritesRevision = -1;
	/** list sizes when the menu was built (see IsStale) */
	int32 BuiltItemCount = -1;
	int32 BuiltSchematicCount = -1;
	/** Fills the item grid: favorites first (in the order they were marked), then the rest */
	void RebuildItemGrid();

	// research browser
	FString SchematicFilter;
	FString UnresearchFilter;
	TArray<TSharedPtr<FSlateBrush>> SchematicBrushes;
	/** bUnlockedList: right list (already researched, click = unresearch), else left list (click = unlock) */
	TSharedRef<SWidget> MakeResearchBrowser(bool bUnlockedList);
	/** research lists: list views only make the rows that are on screen (not ~2 x 400 rows at once) */
	TSharedRef<ITableRow> MakeSchematicRow(int32 Index, bool bUnlockedList, const TSharedRef<STableViewBase>& Owner);
	/** one entry per schematic, kept so the list views can reuse their rows; [0] left list, [1] researched list */
	TArray<TSharedPtr<int32>> SchematicIndexPool;
	TArray<TSharedPtr<int32>> SchematicRows[2];
	TSharedPtr<SListView<TSharedPtr<int32>>> SchematicView[2];
	/** filters and researched state the rows were made with */
	FString SchematicRowsFilter[2];
	int32 SchematicRowsRevision = -1;
	bool bSchematicRowsDirty = true;
	/** sorts the schematics into the two lists (search and researched state); only when something changed */
	void UpdateSchematicRows();
};
