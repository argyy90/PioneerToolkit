// Key bindings: keys, mouse buttons and the wheel, alone or with Ctrl / Shift / Alt. Setting a key in the menu
// (key capture), which binding a press belongs to, the fly speed keys and the note when the game uses the key too.

#include "PTSubsystem.h"
#include "PTKeyCombo.h"
#include "PTLog.h"
#include "PTNodeUpgradeUI.h"
#include "PTPermissions.h"
#include "UI/SPTAdminPanel.h"
#include "UI/SPTNotices.h"
#include "UI/SPTSessionStats.h"

#include "FGPlayerInput.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputTriggers.h"

#define LOCTEXT_NAMESPACE "PioneerToolkit"

// ---------------------------------------------------------------- FPTKeyCombo

FPTKeyCombo::FPTKeyCombo(const FKey& InKey, const FModifierKeysState& Held)
	: Key(InKey), bCtrl(Held.IsControlDown()), bShift(Held.IsShiftDown()), bAlt(Held.IsAltDown())
{
}

FText FPTKeyCombo::ModifierPrefix(bool bCtrl, bool bShift, bool bAlt)
{
	FString Text;
	if (bCtrl) Text += LOCTEXT("ModCtrl", "Ctrl").ToString() + TEXT("+");
	if (bShift) Text += LOCTEXT("ModShift", "Shift").ToString() + TEXT("+");
	if (bAlt) Text += LOCTEXT("ModAlt", "Alt").ToString() + TEXT("+");
	return FText::FromString(Text);
}

FText FPTKeyCombo::GetDisplayName() const
{
	if (!Key.IsValid()) return FText::GetEmpty();
	// the engine's names ("Mouse Wheel Up", "Thumb Mouse Button") are too long for the buttons
	const FText Name = Key == EKeys::MouseScrollUp ? LOCTEXT("KeyWheelUp", "Wheel up")
		: Key == EKeys::MouseScrollDown ? LOCTEXT("KeyWheelDown", "Wheel down")
		: Key == EKeys::LeftMouseButton ? LOCTEXT("KeyMouseLeft", "Left click")
		: Key == EKeys::RightMouseButton ? LOCTEXT("KeyMouseRight", "Right click")
		: Key == EKeys::MiddleMouseButton ? LOCTEXT("KeyMouseMiddle", "Middle click")
		: Key == EKeys::ThumbMouseButton ? LOCTEXT("KeyMouse4", "Mouse 4")
		: Key == EKeys::ThumbMouseButton2 ? LOCTEXT("KeyMouse5", "Mouse 5")
		: Key.GetDisplayName();
	if (NumModifiers() == 0) return Name;
	return FText::FromString(ModifierPrefix(bCtrl, bShift, bAlt).ToString() + Name.ToString());
}

FString FPTKeyCombo::ToString() const
{
	if (!Key.IsValid()) return FString();
	return FString::Printf(TEXT("%s%s%s%s"), bCtrl ? TEXT("Ctrl+") : TEXT(""), bShift ? TEXT("Shift+") : TEXT(""), bAlt ? TEXT("Alt+") : TEXT(""), *Key.GetFName().ToString());
}

bool FPTKeyCombo::Parse(const FString& Text, FPTKeyCombo& Out)
{
	TArray<FString> Parts;
	Text.ParseIntoArray(Parts, TEXT("+"));
	if (Parts.Num() == 0) return false;
	FPTKeyCombo Combo(FKey(*Parts.Pop().TrimStartAndEnd()));
	if (!Combo.Key.IsValid()) return false;
	for (const FString& Part : Parts)
	{
		const FString Mod = Part.TrimStartAndEnd();
		if (Mod.Equals(TEXT("Ctrl"), ESearchCase::IgnoreCase)) Combo.bCtrl = true;
		else if (Mod.Equals(TEXT("Shift"), ESearchCase::IgnoreCase)) Combo.bShift = true;
		else if (Mod.Equals(TEXT("Alt"), ESearchCase::IgnoreCase)) Combo.bAlt = true;
		else return false;
	}
	Out = Combo;
	return true;
}

// ---------------------------------------------------------------- bindings

FPTKeyCombo* APTSubsystem::BindingSlot(int32 Index)
{
	switch (Index)
	{
	case PTBind::Menu: return &Settings.MenuKey;
	case PTBind::NodeUpgrade: return &Settings.NodeUpgradeKey;
	case PTBind::Chat: return &Settings.ChatKey;
	case PTBind::GameSpeed: return &Settings.GameSpeedKey;
	case PTBind::Stopwatch: return &Settings.StopwatchKey;
	case PTBind::Heal: return &Settings.HealKey;
	case PTBind::Fly: return &Settings.FlyKey;
	case PTBind::HideHud: return &Settings.HideHudKey;
	case PTBind::AdminPanel: return &Settings.AdminPanelKey;
	case PTBind::TpAccept: return &Settings.AcceptTeleportKey;
	case PTBind::TpDecline: return &Settings.DeclineTeleportKey;
	case PTBind::Stats: return &Settings.StatsKey;
	case PTBind::FlySpeed1:
	case PTBind::FlySpeed2:
	case PTBind::FlySpeed3:
	case PTBind::FlySpeed4: return &Settings.FlySpeedKeys[Index - PTBind::FlySpeed1];
	case PTBind::FlyNext: return &Settings.FlyNextKey;
	case PTBind::FlyPrevious: return &Settings.FlyPreviousKey;
	default: return nullptr;
	}
}

FPTKeyCombo APTSubsystem::GetBinding(int32 Index) const
{
	const FPTKeyCombo* Slot = const_cast<APTSubsystem*>(this)->BindingSlot(Index);
	return Slot ? *Slot : FPTKeyCombo();
}

FText APTSubsystem::GetBindingName(int32 Index) const
{
	switch (Index)
	{
	case PTBind::Menu: return LOCTEXT("BindMenu", "Open menu");
	case PTBind::NodeUpgrade: return LOCTEXT("BindNode", "Node Upgrade");
	case PTBind::Chat: return LOCTEXT("BindChat", "Open chat");
	case PTBind::GameSpeed: return LOCTEXT("BindSpeed", "Game speed");
	case PTBind::Stopwatch: return LOCTEXT("BindStopwatch", "Stopwatch");
	case PTBind::Heal: return LOCTEXT("BindHeal", "Heal me");
	case PTBind::Fly: return LOCTEXT("BindFly", "Fly on / off");
	case PTBind::HideHud: return LOCTEXT("BindHideHud", "Hide HUD");
	case PTBind::TpAccept: return LOCTEXT("BindTpAccept", "Accept teleport request");
	case PTBind::TpDecline: return LOCTEXT("BindTpDecline", "Decline teleport request");
	case PTBind::Stats: return LOCTEXT("BindStats", "Session statistics");
	case PTBind::FlyNext: return LOCTEXT("BindFlyNext", "Next fly speed");
	case PTBind::FlyPrevious: return LOCTEXT("BindFlyPrevious", "Previous fly speed");
	case PTBind::FlySpeed1:
	case PTBind::FlySpeed2:
	case PTBind::FlySpeed3:
	case PTBind::FlySpeed4:
	{
		const int32 Preset = Index - PTBind::FlySpeed1;
		return FText::Format(LOCTEXT("BindFlySpeed", "Fly speed: {0}"), Settings.FlyPresets.IsValidIndex(Preset) ? Settings.FlyPresets[Preset].GetDisplayLabel() : FText::AsNumber(Preset + 1));
	}
	default: return LOCTEXT("BindAdminPanel", "Player permissions");
	}
}

FText APTSubsystem::SetBinding(int32 Index, const FPTKeyCombo& Combo)
{
	FPTKeyCombo* Slot = BindingSlot(Index);
	if (!Slot) return FText::GetEmpty();
	if (Index > PTBind::Chat && Combo.NumModifiers() == 0 && (Combo.Key == EKeys::BackSpace || Combo.Key == EKeys::Delete))
	{
		*Slot = FPTKeyCombo(); // all but menu, Node Upgrade and chat may be empty
		Settings.Save();
		return FText::GetEmpty();
	}
	if (!Combo.IsValid() || Combo.Key == EKeys::Escape) return FText::GetEmpty();
	// key already used: menu, Node Upgrade and chat must always have a key, so it is refused with a note
	// (change that one first); any other action simply loses it. "4" and "Alt+4" are two different keys.
	for (int32 i = 0; i <= PTBind::Chat; ++i)
	{
		if (i != Index && *BindingSlot(i) == Combo)
		{
			return FText::Format(LOCTEXT("KeyTaken", "{0} is already used by \"{1}\". Give \"{1}\" another key first."),
				Combo.GetDisplayName(), GetBindingName(i));
		}
	}
	for (int32 i = 0; i < PTBind::Count; ++i)
	{
		if (i != Index && *BindingSlot(i) == Combo) *BindingSlot(i) = FPTKeyCombo();
	}
	*Slot = Combo;
	Settings.Save();
	NodeHintTimer = 0.f; // "Press [key]" line with the new key
	return GameUsesKeyText(Combo);
}

void APTSubsystem::ClearBindings(bool bOnlyFly)
{
	StopKeyCapture();
	KeyMessageIndex = -1;
	for (int32 i = PTBind::Chat + 1; i < PTBind::Count; ++i)
	{
		if (!bOnlyFly || i == PTBind::Fly || i >= PTBind::FlySpeed1) *BindingSlot(i) = FPTKeyCombo();
	}
	Settings.Save();
}

FText APTSubsystem::GameUsesKeyText(const FPTKeyCombo& Combo) const
{
	const APlayerController* PC = GetLocalPC();
	const UFGPlayerInput* Input = PC ? Cast<UFGPlayerInput>(PC->PlayerInput) : nullptr;
	if (!Input) return FText::GetEmpty();
	TArray<FString> Names;
	auto AddName = [&Names](const FEnhancedActionKeyMapping& Mapping)
	{
		const FString Name = Mapping.GetDisplayName().ToString();
		if (!Name.IsEmpty() && !Name.StartsWith(TEXT("<MISSING"))) Names.AddUnique(Name); // leftovers of the game without a name
	};
	// The game's fixed combinations first (Alt + wheel = next hotbar, Ctrl+C = copy): they hang on the actions IA_ChordCtrl /
	// Shift / Alt and are only in the active mappings, not in FindKeysMappedTo
	TArray<FEnhancedActionKeyMapping> Active;
	Input->Native_GetActionMappings(Active);
	for (const FEnhancedActionKeyMapping& Mapping : Active)
	{
		if (Mapping.Key != Combo.Key) continue;
		FPTKeyCombo Game(Mapping.Key);
		for (const UInputTrigger* Trigger : Mapping.Triggers)
		{
			const UInputTriggerChordAction* Chord = Cast<UInputTriggerChordAction>(Trigger);
			if (!Chord || !Chord->ChordAction || Chord->IsA<UInputTriggerChordBlocker>()) continue;
			const FString Action = Chord->ChordAction->GetName();
			Game.bCtrl |= Action.Contains(TEXT("Ctrl"));
			Game.bShift |= Action.Contains(TEXT("Shift"));
			Game.bAlt |= Action.Contains(TEXT("Alt"));
		}
		if (Game.NumModifiers() > 0 && Game.FitsInto(Combo)) AddName(Mapping);
	}
	// the game's plain "Wheel up" also reacts while Ctrl is held: look for the key with every part of our Ctrl / Shift / Alt
	for (int32 Mask = 0; Mask < 8; ++Mask)
	{
		if (((Mask & 1) && !Combo.bCtrl) || ((Mask & 2) && !Combo.bShift) || ((Mask & 4) && !Combo.bAlt)) continue;
		TArray<FKey> Mods;
		if (Mask & 1) Mods.Add(EKeys::LeftControl);
		if (Mask & 2) Mods.Add(EKeys::LeftShift);
		if (Mask & 4) Mods.Add(EKeys::LeftAlt);
		TMap<const UInputMappingContext*, TArray<FEnhancedActionKeyMapping>> Found;
		Input->FindKeysMappedTo(Combo.Key, Mods, Found);
		for (const auto& Context : Found)
		{
			for (const FEnhancedActionKeyMapping& Mapping : Context.Value) AddName(Mapping);
		}
	}
	if (Names.Num() == 0) return FText::GetEmpty();
	constexpr int32 MaxNames = 3;
	const int32 NumMore = Names.Num() - MaxNames;
	const bool bMore = NumMore > 0;
	if (bMore) Names.SetNum(MaxNames);
	return FText::Format(LOCTEXT("KeyGameUses", "Set. The game uses {0} too: {1}. Both can happen."), Combo.GetDisplayName(),
		FText::FromString(FString::Join(Names, TEXT(", ")) + (bMore ? FString::Printf(TEXT(" (+%d)"), NumMore) : FString())));
}

bool APTSubsystem::IsBindingFor(int32 Index, const FPTKeyCombo& Pressed) const
{
	const FPTKeyCombo Own = GetBinding(Index);
	if (!Own.IsValid() || !Own.FitsInto(Pressed)) return false;
	// extra Ctrl / Shift / Alt is fine (sprinting with Shift held), unless another binding fits the press better
	for (int32 i = 0; i < PTBind::Count; ++i)
	{
		const FPTKeyCombo Other = GetBinding(i);
		if (i != Index && Other.IsValid() && Other.FitsInto(Pressed) && Own.FitsInto(Other) && Other.NumModifiers() > Own.NumModifiers()) return false;
	}
	return true;
}

FPTKeyCombo APTSubsystem::WithHeldModifiers(const APlayerController* PC, const FKey& Key)
{
	auto Down = [PC](const FKey& A, const FKey& B) { return PC->IsInputKeyDown(A) || PC->IsInputKeyDown(B); };
	return FPTKeyCombo(Key, Down(EKeys::LeftControl, EKeys::RightControl), Down(EKeys::LeftShift, EKeys::RightShift), Down(EKeys::LeftAlt, EKeys::RightAlt));
}

bool APTSubsystem::WasBindingPressed(int32 Index, const APlayerController* PC) const
{
	const FKey Key = GetBinding(Index).Key;
	if (!PC || !Key.IsValid() || CapturingBinding >= 0 || !PC->WasInputKeyJustPressed(Key)) return false;
	if (Key.IsMouseButton() && PC->ShouldShowMouseCursor()) return false; // a click or scroll in a window of the game
	return IsBindingFor(Index, WithHeldModifiers(PC, Key));
}

// ---------------------------------------------------------------- fly speed keys

bool APTSubsystem::TickFlySpeedKeys(const APlayerController* PC)
{
	int32 Preset = INDEX_NONE;
	for (int32 i = 0; i < PTBind::NumFlySpeeds && Preset == INDEX_NONE; ++i)
	{
		if (WasBindingPressed(PTBind::FlySpeed1 + i, PC)) Preset = i;
	}
	// next / previous stop at the ends
	if (Preset == INDEX_NONE && WasBindingPressed(PTBind::FlyNext, PC)) Preset = FMath::Min(Settings.ActiveFlyPreset + 1, Settings.FlyPresets.Num() - 1);
	if (Preset == INDEX_NONE && WasBindingPressed(PTBind::FlyPrevious, PC)) Preset = FMath::Max(Settings.ActiveFlyPreset - 1, 0);
	if (Preset == INDEX_NONE) return false;
	if (!Settings.FlyPresets.IsValidIndex(Preset) || BlockedByHost(EPTPerm::Fly)) return true;
	if (Preset != Settings.ActiveFlyPreset) SetFlyPresetIndex(Preset);
	if (!Settings.bShowFlyHud && Notices.IsValid())
	{
		// the fly indicator is hidden: say it shortly
		const FPTFlyPreset& P = Settings.FlyPresets[Preset];
		FPTNotice Notice;
		Notice.Key = TEXT("PTFlySpeed");
		Notice.Title = FText::Format(LOCTEXT("BindFlySpeed", "Fly speed: {0}"), P.GetDisplayLabel());
		Notice.Body = FText::Format(LOCTEXT("FlySpeedInfo", "{0} m/s  ·  sprint {1} m/s"),
			FText::AsNumber(FMath::RoundToInt(P.Speed)), FText::AsNumber(FMath::RoundToInt(P.Speed * P.SprintMultiplier)));
		Notice.Seconds = 2.f;
		Notices->Push(Notice);
	}
	return true;
}

// ---------------------------------------------------------------- setting a key in the menu

void APTSubsystem::ToggleKeyCapture(int32 Index)
{
	const bool bStart = CapturingBinding != Index;
	StopKeyCapture();
	if (bStart) CapturingBinding = Index;
}

void APTSubsystem::StopKeyCapture()
{
	CapturingBinding = -1;
	CaptureHeld.Reset();
	CaptureLoneModifier = FKey();
	CaptureLoneUpTime = 0.0;
}

void APTSubsystem::FinishKeyCapture(const FPTKeyCombo& Combo)
{
	const int32 Index = CapturingBinding;
	StopKeyCapture();
	KeyMessage = SetBinding(Index, Combo);
	KeyMessageIndex = KeyMessage.IsEmpty() ? -1 : Index;
	KeyMessageTime = FPlatformTime::Seconds();
}

FText APTSubsystem::GetKeyButtonText(int32 Index) const
{
	if (CapturingBinding == Index)
	{
		if (CaptureHeld.Num() == 0) return LOCTEXT("PressKey", "Press a key...");
		auto Held = [this](const FKey& A, const FKey& B) { return CaptureHeld.Contains(A) || CaptureHeld.Contains(B); };
		return FText::FromString(FPTKeyCombo::ModifierPrefix(Held(EKeys::LeftControl, EKeys::RightControl), Held(EKeys::LeftShift, EKeys::RightShift),
			Held(EKeys::LeftAlt, EKeys::RightAlt)).ToString() + TEXT("..."));
	}
	const FPTKeyCombo Combo = GetBinding(Index);
	return Combo.IsValid() ? Combo.GetDisplayName() : LOCTEXT("NoKey", "None");
}

FText APTSubsystem::GetKeyMessage(int32 Index) const
{
	return KeyMessageIndex == Index && FPlatformTime::Seconds() - KeyMessageTime < 8.0 ? KeyMessage : FText::GetEmpty();
}

void APTSubsystem::TickKeyCapture()
{
	if (CapturingBinding >= 0 && CaptureLoneUpTime > 0.0 && FPlatformTime::Seconds() - CaptureLoneUpTime > 0.08)
	{
		FinishKeyCapture(FPTKeyCombo(CaptureLoneModifier)); // Shift, Ctrl or Alt pressed and released: that key alone
	}
}

void APTSubsystem::HandleKeyReleased(const FKey& Key)
{
	if (CapturingBinding < 0 || CaptureHeld.Remove(Key) == 0 || CaptureHeld.Num() > 0) return;
	// Not at once: with Num Lock on, Windows reports Shift as released right before a number pad key
	if (CaptureLoneModifier.IsValid()) CaptureLoneUpTime = FPlatformTime::Seconds();
}

bool APTSubsystem::HandleKeyInput(const FPTKeyCombo& Pressed, bool bRepeat)
{
	const bool bPointer = Pressed.Key.IsMouseButton();
	if (CapturingBinding >= 0 && !bMenuOpen) StopKeyCapture();
	if (CapturingBinding >= 0)
	{
		if (Pressed.Key == EKeys::Escape)
		{
			StopKeyCapture();
			return true;
		}
		// a plain click still works the menu (another row, the same button again = cancel)
		if (Pressed.NumModifiers() == 0 && (Pressed.Key == EKeys::LeftMouseButton || Pressed.Key == EKeys::RightMouseButton)) return false;
		if (Pressed.Key.IsModifierKey())
		{
			if (bRepeat || CaptureHeld.Contains(Pressed.Key)) return true;
			CaptureLoneModifier = CaptureHeld.Num() == 0 ? Pressed.Key : FKey();
			CaptureLoneUpTime = 0.0;
			CaptureHeld.Add(Pressed.Key);
			return true;
		}
		if (!bRepeat) FinishKeyCapture(Pressed);
		return true;
	}
	if (bRepeat) return false;
	if (bPointer)
	{
		// a mouse button or the wheel closes the window it opened (keys reach the windows by themselves)
		if (UPTNodeUpgradeWindow::IsAnyOpen() && IsBindingFor(PTBind::NodeUpgrade, Pressed))
		{
			UPTNodeUpgradeWindow::CloseAny();
			return true;
		}
		if (bMenuOpen && AdminPanel.IsValid() && AdminPanel->IsOpen() && IsBindingFor(PTBind::AdminPanel, Pressed))
		{
			CloseAdminPanel();
			return true;
		}
		if (bMenuOpen && SessionStats.IsValid() && SessionStats->IsOpen() && IsBindingFor(PTBind::Stats, Pressed))
		{
			CloseSessionStats();
			return true;
		}
		if (bMenuOpen && IsBindingFor(PTBind::Menu, Pressed))
		{
			RequestCloseMenu();
			return true;
		}
	}
	return IsBindingFor(PTBind::Chat, Pressed) && TryOpenChatFromKey(); // opens our chat instead of the game's one
}

namespace
{
	/** Sees keys, mouse buttons and the wheel before the game and the menu do */
	class FPTKeyInputProcessor : public IInputProcessor
	{
	public:
		explicit FPTKeyInputProcessor(APTSubsystem* InOwner) : Owner(InOwner) {}

		virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override
		{
			if (APTSubsystem* S = Owner.Get()) S->TickKeyCapture();
		}
		virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& Event) override
		{
			return Pressed(Event.GetKey(), Event);
		}
		virtual bool HandleKeyUpEvent(FSlateApplication& SlateApp, const FKeyEvent& Event) override
		{
			if (APTSubsystem* S = Owner.Get()) S->HandleKeyReleased(Event.GetKey());
			return false;
		}
		virtual bool HandleMouseButtonDownEvent(FSlateApplication& SlateApp, const FPointerEvent& Event) override
		{
			return Pressed(Event.GetEffectingButton(), Event);
		}
		virtual bool HandleMouseButtonDoubleClickEvent(FSlateApplication& SlateApp, const FPointerEvent& Event) override
		{
			return Pressed(Event.GetEffectingButton(), Event); // the second of two fast clicks
		}
		virtual bool HandleMouseWheelOrGestureEvent(FSlateApplication& SlateApp, const FPointerEvent& Event, const FPointerEvent* GestureEvent) override
		{
			if (Event.GetWheelDelta() == 0.f) return false;
			return Pressed(Event.GetWheelDelta() < 0.f ? EKeys::MouseScrollDown : EKeys::MouseScrollUp, Event);
		}
		virtual const TCHAR* GetDebugName() const override { return TEXT("PioneerToolkitKeys"); }

	private:
		bool Pressed(const FKey& Key, const FInputEvent& Event) const
		{
			APTSubsystem* S = Owner.Get();
			return S && S->HandleKeyInput(FPTKeyCombo(Key, Event.GetModifierKeys()), Event.IsRepeat());
		}
		TWeakObjectPtr<APTSubsystem> Owner;
	};
}

void APTSubsystem::StartKeyInput()
{
	if (KeyInputProcessor.IsValid() || !FSlateApplication::IsInitialized()) return;
	KeyInputProcessor = MakeShared<FPTKeyInputProcessor>(this);
	FSlateApplication::Get().RegisterInputPreProcessor(KeyInputProcessor);
}

void APTSubsystem::StopKeyInput()
{
	StopKeyCapture();
	if (KeyInputProcessor.IsValid() && FSlateApplication::IsInitialized()) FSlateApplication::Get().UnregisterInputPreProcessor(KeyInputProcessor);
	KeyInputProcessor.Reset();
}

#undef LOCTEXT_NAMESPACE
