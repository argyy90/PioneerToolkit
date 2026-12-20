// Locker ("Customize Pioneer"): the "Player model" section and the model on the locker's preview pioneer.
// The window part is UPTLockerWatcher (PTLockerWatcher.h); everything lives in PTLocker.cpp.
#pragma once

#include "CoreMinimal.h"

class AActor;
class UTexture2D;
class UWorld;

namespace PTLocker
{
	/** the locker's preview pioneer shows Model (-1 = the game's pioneer) and Wings (0 = off, PTIrisWings.h);
	    bPioneerMask keeps its helmet.
	    Cheap when nothing changed: called every frame while the locker window is open. */
	void SyncPreview(AActor* Locker, int32 Model, bool bPioneerMask, int32 Wings);
	/** the preview pioneer gets its own mesh, materials, helmet and trinket back (window closed) */
	void RestorePreview();

	/** pictures of the models for the section: taken once per world, the first time the locker opens */
	void RequestIcons(UWorld* World);
	/** the picture of an Iris model (0..NumModels-1), null while it is still being taken or when it failed */
	UTexture2D* GetIcon(int32 Model);
	/** the picture of a wing style (1..NumStyles-1), null while it is still being taken, when it failed, or for "off" */
	UTexture2D* GetWingIcon(int32 Style);

	/** the game's interact windows open / close (hook in FPTGameAccess::InstallLockerWindowHook): the locker window
	    gets a UPTLockerWatcher while it is open, all other windows are left alone */
	void OnWindowConstructed(class UUserWidget* Widget);
	void OnWindowDestructed(class UUserWidget* Widget);
	/** the open window's watcher ends (without touching the preview) */
	void StopWindow();

	/** the world ends: forget everything (the components go with it) */
	void Stop();
}
