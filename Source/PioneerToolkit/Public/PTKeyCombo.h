#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"

class FModifierKeysState;

/** A key, mouse button or wheel direction, alone or together with Ctrl / Shift / Alt (left or right does not matter). */
struct FPTKeyCombo
{
	FKey Key;
	bool bCtrl = false;
	bool bShift = false;
	bool bAlt = false;

	FPTKeyCombo() = default;
	FPTKeyCombo(const FKey& InKey, bool bInCtrl = false, bool bInShift = false, bool bInAlt = false)
		: Key(InKey), bCtrl(bInCtrl), bShift(bInShift), bAlt(bInAlt) {}
	FPTKeyCombo(const FKey& InKey, const FModifierKeysState& Held);

	bool IsValid() const { return Key.IsValid(); }
	int32 NumModifiers() const { return (bCtrl ? 1 : 0) + (bShift ? 1 : 0) + (bAlt ? 1 : 0); }
	/** every Ctrl / Shift / Alt of this one is also part of Held (Held may have more) */
	bool FitsInto(const FPTKeyCombo& Held) const
	{
		return Key == Held.Key && (!bCtrl || Held.bCtrl) && (!bShift || Held.bShift) && (!bAlt || Held.bAlt);
	}
	bool operator==(const FPTKeyCombo& O) const { return Key == O.Key && bCtrl == O.bCtrl && bShift == O.bShift && bAlt == O.bAlt; }
	bool operator!=(const FPTKeyCombo& O) const { return !(*this == O); }

	/** short, for buttons: "Ctrl+Alt+Wheel up"; empty without a key */
	FText GetDisplayName() const;
	/** "Ctrl+Alt+" */
	static FText ModifierPrefix(bool bCtrl, bool bShift, bool bAlt);
	/** settings file: "Ctrl+Alt+MouseScrollUp"; a key alone is just its name, as before 2.0.1; no key = empty */
	FString ToString() const;
	/** false (Out untouched) if the text is no known key */
	static bool Parse(const FString& Text, FPTKeyCombo& Out);
};

/** Index of each key binding (APTSubsystem::GetBinding / SetBinding, SPTMenu::MakeKeyRow) */
namespace PTBind
{
	enum : int32
	{
		Menu, NodeUpgrade, Chat, // always have a key
		GameSpeed, Stopwatch, Heal, Fly, HideHud, AdminPanel, TpAccept, TpDecline, Stats, // may be empty
		FlySpeed1, FlySpeed2, FlySpeed3, FlySpeed4, FlyNext, FlyPrevious,
		Count
	};
	constexpr int32 NumFlySpeeds = 4;
}
