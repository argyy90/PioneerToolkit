// Iris as the player model (Iris side panel): the pioneer's third-person body becomes Iris (small or grown-up), the
// first-person arms get her sleeves and gloves, the game's helmet ("pioneer mask") and the head-slot equipment (gas mask)
// can be hidden. The local player is changed by Apply; in multiplayer every player's choice travels in APTServerState
// (Looks) and ApplyRemote shows it on the other players' characters (everyone has the mod, so everyone has the models).
#pragma once

#include "CoreMinimal.h"

class AFGCharacterPlayer;
class APTSubsystem;
class APTServerState;
class UWorld;

namespace PTPlayerModel
{
	/** models in Content/PlayerModel: 0 = Iris small (chibi), 1 = Iris grown-up, 2 = Exo, 3 = Scarlet (outfits of grown-up Iris).
	 *  Saved as irisPlayerModel and sent in multiplayer: only append new models, never reorder. */
	constexpr int32 NumModels = 5; // 4 = TEMPORARY test model (Moonlit Office V9), only in the dev window

	/** equipment slots whose item is not shown on the character (with or without Iris; only the look) */
	enum EHideSlot : uint8 { HideHead = 1, HideBack = 2, HideLegs = 4 };

	/** brings the local player to the wanted look. Model -1 = the normal pioneer; bPioneerMask = the game's helmet stays
	    on while an Iris model is on; HiddenSlots = EHideSlot bits (gas mask, jetpack / hoverpack, Blade Runners).
	    Cheap when nothing changed, called again after an equipment change or a respawn. */
	void Apply(AFGCharacterPlayer* Player, int32 Model, bool bPioneerMask, uint8 HiddenSlots, uint8 Wings);
	/** Iris wings on the local player only (0 off, 1 angel, 2 devil; PTIrisWings.h): a light re-check for camera changes */
	void SyncWings(AFGCharacterPlayer* Player, uint8 Wings, uint8 HiddenSlots);

	/** binds the game's equip / unequip events once per world: the look is applied again on the next frame */
	void Start(APTSubsystem* Sub);
	/** multiplayer: the other players' characters get the look they chose (State->Looks); call a few times per second */
	void ApplyRemote(UWorld* World, const APTServerState* State);
	void Stop();
	/** the skeletal mesh of an Iris model (0..NumModels-1), null when it is missing; the locker preview uses it (PTLocker.cpp) */
	class USkeletalMesh* LoadModelMesh(int32 Model);
}
