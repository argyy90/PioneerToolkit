#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "PTSettings.h"

class APTSubsystem;
class SBox;
struct FSlateBrush;

/**
 * Base of the on-screen bars (favorites, fly): position / visibility / lock / orientation come from the settings.
 * Unlocked: drag it by the colored grip. The drag follows the global cursor in Tick, so it also works while the
 * toolkit menu is open. Buttons are not focusable, so they never take the keyboard from the menu or a game window.
 */
class SPTFloatingBar : public SCompoundWidget
{
public:
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	/** Rebuild now if the content changed (called by the subsystem right after a change, before Slate lays out the
	    frame: a rebuild inside Tick happens while the frame is drawn and shows one frame of a half-built bar) */
	void SyncNow();

protected:
	struct FBarSettings
	{
		FVector2D FPTSettings::* Pos = nullptr;
		bool FPTSettings::* Visible = nullptr;
		bool FPTSettings::* Locked = nullptr;
		bool FPTSettings::* Vertical = nullptr;
		float FPTSettings::* Width = nullptr;
		float FPTSettings::* Height = nullptr;
	};

	void ConstructBar(APTSubsystem* InSubsystem, const FBarSettings& InBar);
	/** Fill the bar; Add() puts one widget in a row or column */
	virtual void BuildEntries(TFunctionRef<void(const TSharedRef<SWidget>&)> Add) = 0;
	/** True when the content changed and the bar must be rebuilt */
	virtual bool NeedsRebuild() const { return false; }
	virtual bool HasContent() const { return true; }
	/** Length of the grip along the bar's cross axis (match the buttons) */
	virtual float GripLength() const;
	void Rebuild();

	FPTSettings* GetSet() const;
	FLinearColor GetAccent() const;
	bool IsVertical() const;
	/** button size factors from the settings (1 = default) */
	float WidthScale() const;
	float HeightScale() const;
	void ShowResult(const FText& Text);

	TWeakObjectPtr<APTSubsystem> Subsystem;
	FBarSettings Bar;

private:
	TSharedRef<SWidget> MakeGrip();
	void StopDragging();

	TSharedPtr<SBox> Content;
	bool bBuilt = false;
	bool bBuiltVertical = false;
	bool bDragging = false;
	FVector2D DragStartCursor = FVector2D::ZeroVector;
	FVector2D DragStartPos = FVector2D::ZeroVector;
	FText LastResult;
	double LastResultTime = -100.0;
};

/** Favorite items: click = give the amount chosen in the menu */
class SPTFavBar : public SPTFloatingBar
{
public:
	SLATE_BEGIN_ARGS(SPTFavBar) {}
		SLATE_ARGUMENT(APTSubsystem*, Subsystem)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

protected:
	virtual void BuildEntries(TFunctionRef<void(const TSharedRef<SWidget>&)> Add) override;
	virtual bool NeedsRebuild() const override;
	virtual bool HasContent() const override;

private:
	/** one button per favorite, kept while it stays a favorite (adding / removing one builds nothing else) */
	struct FEntry
	{
		TSharedPtr<FSlateBrush> Brush;
		TSharedPtr<SWidget> Button;
	};
	TMap<FString, FEntry> Entries;
	int32 BuiltRevision = -1;
	int32 BuiltCount = -1;
};

/** Fly on/off and the speed presets */
class SPTFlyBar : public SPTFloatingBar
{
public:
	SLATE_BEGIN_ARGS(SPTFlyBar) {}
		SLATE_ARGUMENT(APTSubsystem*, Subsystem)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

protected:
	virtual void BuildEntries(TFunctionRef<void(const TSharedRef<SWidget>&)> Add) override;
	virtual bool NeedsRebuild() const override;

	virtual float GripLength() const override;

private:
	FVector2D FlyButtonSize() const;
	int32 BuiltPresetCount = -1;
};

/** Favorite teleport locations (and "Back") */
class SPTTeleportBar : public SPTFloatingBar
{
public:
	SLATE_BEGIN_ARGS(SPTTeleportBar) {}
		SLATE_ARGUMENT(APTSubsystem*, Subsystem)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

protected:
	virtual void BuildEntries(TFunctionRef<void(const TSharedRef<SWidget>&)> Add) override;
	virtual bool NeedsRebuild() const override;
	virtual bool HasContent() const override;
	virtual float GripLength() const override;

private:
	int32 BuiltRevision = -1;
};

/** Quick bar (2.0.1): favorite and / or most used menu switches, lit while on; click = on / off.
    What it shows comes from APTSubsystem::GetQuickBarToggles (checked when something changed and once a second for
    "most used"); switches that stay keep their button and their place, so nothing jumps away under the cursor. */
class SPTToggleBar : public SPTFloatingBar
{
public:
	SLATE_BEGIN_ARGS(SPTToggleBar) {}
		SLATE_ARGUMENT(APTSubsystem*, Subsystem)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

protected:
	virtual void BuildEntries(TFunctionRef<void(const TSharedRef<SWidget>&)> Add) override;
	virtual bool NeedsRebuild() const override;
	virtual bool HasContent() const override;
	virtual float GripLength() const override;

private:
	/** the switches to show now (Shown), worked out again only when needed */
	void UpdateShown() const;
	TSharedRef<SWidget> MakeEntry(const FString& Key);
	mutable TArray<FString> Shown;
	mutable int32 ShownRevision = -1;
	mutable double NextShownCheck = 0.0;
	TArray<FString> Built;
	TMap<FString, TSharedPtr<SWidget>> Buttons;
	bool bButtonsVertical = false;
};

/** Stopwatch: shown while running and for a while after stopping */
class SPTStopwatchBar : public SPTFloatingBar
{
public:
	SLATE_BEGIN_ARGS(SPTStopwatchBar) {}
		SLATE_ARGUMENT(APTSubsystem*, Subsystem)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	static FText FormatTime(double Seconds);

protected:
	virtual void BuildEntries(TFunctionRef<void(const TSharedRef<SWidget>&)> Add) override;
	virtual bool HasContent() const override;
};
