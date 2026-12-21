// Photo mode and screenshots: the toolkit's widgets on screen (time bar, bars, FPS, stopwatch, chat, Iris...) are hidden
// while the game is in photo mode or hides its own HUD. Driven by the game's events, nothing is checked every frame.

#include "PTSubsystem.h"
#include "PTCompat.h"
#include "PTLog.h"

#include "FGHUD.h"
#include "FGPhotoModeComponent.h"
#include "FGPlayerController.h"

void APTSubsystem::TickPhotoMode(float RealDelta)
{
	// photo mode button in the menu: the menu closes first, then the game's own photo mode starts (as with its key)
	if (bPhotoModePending)
	{
		bPhotoModePending = false;
		if (bMenuOpen) CloseMenu();
		if (AFGPlayerController* PC = Cast<AFGPlayerController>(GetLocalPC()))
		{
			// protected UFUNCTION of the game: the same toggle the photo mode key uses
			if (UFunction* Toggle = PC->FindFunction(TEXT("TogglePhotoMode"))) PC->ProcessEvent(Toggle, nullptr);
			else UE_LOG(LogPioneerToolkit, Error, TEXT("Photo mode: TogglePhotoMode not found"));
		}
	}

	// listen to the game's photo mode and HUD events once they exist (the photo mode belongs to the player state,
	// which can come a moment after the world started); a cheap check once per second until both are bound
	if ((BoundPhotoMode.IsValid() && BoundHud.IsValid()) || PTCompat::IsOff(EPTCompat::PhotoMode)) return;
	PhotoBindTimer -= RealDelta;
	if (PhotoBindTimer > 0.f) return;
	PhotoBindTimer = 1.f;
	APlayerController* PC = GetLocalPC();
	if (!PC) return;
	if (!BoundPhotoMode.IsValid())
	{
		if (UFGPhotoModeComponent* PhotoMode = UFGPhotoModeComponent::GetUFGPhotoModeComponent(PC))
		{
			PhotoMode->mOnPhotoModeToggled.AddUniqueDynamic(this, &APTSubsystem::OnPhotoModeToggled);
			BoundPhotoMode = PhotoMode;
		}
	}
	if (!BoundHud.IsValid())
	{
		if (AFGHUD* GameHud = Cast<AFGHUD>(PC->GetHUD()))
		{
			GameHud->mOnPumpiModeChanged.AddUniqueDynamic(this, &APTSubsystem::OnGameHudHiddenChanged);
			GameHud->mOnPartialPumpiModeChanged.AddUniqueDynamic(this, &APTSubsystem::OnGameHudHiddenChanged);
			BoundHud = GameHud;
		}
	}
	UpdateOverlayVisibility();
}

void APTSubsystem::OnPhotoModeToggled(bool bOn)
{
	UpdateOverlayVisibility();
}

void APTSubsystem::OnGameHudHiddenChanged(bool bHudHidden)
{
	// the game hides its whole HUD (cinematics, console "PumpiMode"): ours goes with it
	UpdateOverlayVisibility();
}

void APTSubsystem::SetHideHudForShots(bool bHide)
{
	bHideHudForShots = bHide;
	APlayerController* PC = GetLocalPC();
	if (AFGHUD* GameHud = PC ? Cast<AFGHUD>(PC->GetHUD()) : nullptr)
	{
		// only the look of the game's HUD (its visibility and the crosshair). Not the game's "pumpi" modes: those are
		// for cinematics and block the player's input (keys and clicks no longer worked, the HUD could not come back)
		GameHud->SetHUDVisibility(!bHide);
		GameHud->SetForceHideCrossHair(bHide);
	}
	UpdateOverlayVisibility();
}

void APTSubsystem::UpdateOverlayVisibility()
{
	const UFGPhotoModeComponent* PhotoMode = BoundPhotoMode.Get();
	const AFGHUD* GameHud = BoundHud.Get();
	const bool bHide = bHideHudForShots
		|| (PhotoMode && PhotoMode->GetIsPhotoModeOn())
		|| (GameHud && (GameHud->GetPumpiMode() || GameHud->GetPartialPumpiMode()));
	if (bHide == bOverlaysHidden) return;
	bOverlaysHidden = bHide;
	UE_LOG(LogPioneerToolkit, Display, TEXT("Toolkit widgets on screen %s"), bHide ? TEXT("hidden (photo mode / HUD hidden)") : TEXT("shown again"));
	for (auto It = OverlayZOrder.CreateIterator(); It; ++It)
	{
		const TSharedPtr<SWidget> Container = It->Key.Pin();
		if (!Container.IsValid()) { It.RemoveCurrent(); continue; }
		if (bHide)
		{
			OverlayVisBeforeHide.Add(It->Key, Container->GetVisibility());
			Container->SetVisibility(EVisibility::Collapsed);
		}
		else
		{
			// back to its own visibility: "Visible" would make full-screen layers (Iris, bars) catch every click
			const EVisibility* Before = OverlayVisBeforeHide.Find(It->Key);
			Container->SetVisibility(Before ? *Before : EVisibility::SelfHitTestInvisible);
		}
	}
	if (!bHide)
	{
		OverlayVisBeforeHide.Reset();
		ShowErrorReport(); // an error that came during photo mode / hidden HUD
	}
}
