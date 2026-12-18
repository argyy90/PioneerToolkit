// Iris as the player model (Iris side panel): the pioneer's third-person body becomes Iris (small or grown-up), the
// first-person arms get her sleeves and gloves, the game's helmet ("pioneer mask") and the head-slot equipment (gas mask)
// can be hidden. Only the look on this PC: nothing is replicated, other players see the normal pioneer.
#pragma once

#include "CoreMinimal.h"

class AFGCharacterPlayer;
class APTSubsystem;

namespace PTPlayerModel
{
	/** models in Content/PlayerModel: 0 = Iris small (chibi), 1 = Iris grown-up */
	constexpr int32 NumModels = 2;

	/** equipment slots whose item is not shown on the character (with or without Iris; only the look) */
	enum EHideSlot : uint8 { HideHead = 1, HideBack = 2, HideLegs = 4 };

	/** brings the local player to the wanted look. Model -1 = the normal pioneer; bPioneerMask = the game's helmet stays
	    on while an Iris model is on; HiddenSlots = EHideSlot bits (gas mask, jetpack / hoverpack, Blade Runners).
	    Cheap when nothing changed, called again after an equipment change or a respawn. */
	void Apply(AFGCharacterPlayer* Player, int32 Model, bool bPioneerMask, uint8 HiddenSlots);

	/** binds the game's equip / unequip events once per world: the look is applied again on the next frame */
	void Start(APTSubsystem* Sub);
	void Stop();
}
