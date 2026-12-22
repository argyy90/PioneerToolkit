#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class APTSubsystem;

/** Always-on overlay: fly indicator (left, middle) and FPS counter (top right). */
class SPTHud : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPTHud) {}
		SLATE_ARGUMENT(APTSubsystem*, Subsystem)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual ~SPTHud() override;

	/** a click at this screen position (from the menu, which lies above the HUD): opens / closes the playtime popup
	    when it is on the time bar */
	bool HandleClickAt(const FVector2D& ScreenPos);
	/** opens / closes the playtime popup under the time bar */
	void TogglePlaytime();
	/** highlighted toast (toolkit look, title in the menu color) at the place of the time bar, under it when it is shown; also with the time bar
	    switched off (Lunar New Year, PTGreetings.cpp). Shown again while it is open: its time starts over */
	void ShowGreeting(const FText& Title, const FText& Body);

private:
	TSharedRef<SWidget> MakeTimeItem(const FText& Label, TFunction<FText()> Value);
	/** wraps one value of the time bar (0 session, 1 in-game, 2 local): shown only when turned on */
	TSharedRef<SWidget> MakeTimePart(int32 Part, TSharedRef<SWidget> Item);
	/** the playtime popup (1.1.6): a small toast under the time bar */
	TSharedRef<SWidget> MakePlaytimeToast();
	TSharedRef<SWidget> MakeToastRow(const FText& Label, TFunction<FText()> Value);

	/** fades / slides in and out from FSlateApplication::OnPreTick, registered only while the popup is shown or moving
	    (nothing runs while it is closed) */
	void OnSlatePreTick(float DeltaTime);
	void ApplyToastVisual();
	TSharedRef<SWidget> MakeGreetingToast();
	void ApplyGreetingVisual();
	void SetPreTick(bool bOn);

	TSharedPtr<SWidget> BarPart;
	/** background of the time bar and the popup: black, darkness from the time bar background slider */
	FSlateColor BarBackground() const;
	TSharedPtr<SWidget> Toast;
	bool bToastOpen = false;
	float ToastAnim = 0.f;        // 0 = hidden, 1 = fully shown
	double ToastCloseAt = 0.0;    // FPlatformTime seconds when it closes by itself
	TSharedPtr<SWidget> Greeting;
	TSharedPtr<class STextBlock> GreetingTitle, GreetingBody;
	bool bGreetingOpen = false;
	float GreetingAnim = 0.f;
	double GreetingCloseAt = 0.0;
	FDelegateHandle PreTickHandle;
	/** read once when the popup opens (counting buildings is not for every frame) */
	FText StatPhase, StatMilestones, StatBuildings;
	/** "This session: +312 built, +48,000 sink points" (2.0.1, read when the popup opens) */
	FText StatSession;
	bool bSteamKnown = false;

	TWeakObjectPtr<APTSubsystem> Subsystem;
};
