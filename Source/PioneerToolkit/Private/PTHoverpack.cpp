// "Hoverpack" (Player card): own speed, sprint speed, acceleration, friction and power search radius, one switch for all.
// Until 2.0.1 two switches: "Hoverpack range 500 m" and "stop without drifting" (moved over in FPTSettings::FromJson).

#include "PTSubsystem.h"
#include "PTCompat.h"
#include "PTGameAccess.h"
#include "PTLog.h"
#include "PTRemoteCallObject.h"

#include "EngineUtils.h"
#include "Equipment/FGHoverPack.h"
#include "FGCharacterMovementComponent.h"
#include "FGCharacterPlayer.h"
#include "FGPlayerController.h"

// How the game uses the fields (read from the dedicated server's DLL): sprinting multiplies speed and up / down
// acceleration, friction slows down all the time (top speed = acceleration / friction at most), the search radius is
// also how far away the connection may get. Sideways the game takes the pioneer's own acceleration, see
// FPTGameAccess::InstallHoverpackVelocityHook (it also does the friction up / down); "stops at once" is FPTGameAccess::InstallHoverpackNoDriftHook.
// All of it is set on the hoverpack actors, on the player's own game and on the server, so both move alike.

namespace
{
	/** a private float of the game's hoverpack by its name (nullptr: gone after a game update, then it is left alone) */
	const FFloatProperty* PT_HoverField(const TCHAR* Name)
	{
		return FindFProperty<FFloatProperty>(AFGHoverPack::StaticClass(), Name);
	}

	float PT_HoverRead(const FFloatProperty* Field, const UObject* Object, float Fallback)
	{
		return Field ? Field->GetPropertyValue_InContainer(Object) : Fallback;
	}

	void PT_HoverWrite(const FFloatProperty* Field, AFGHoverPack* Pack, float Value)
	{
		if (Field) Field->SetPropertyValue_InContainer(Pack, Value);
	}
}

uint8 APTSubsystem::HoverpackFlags() const
{
	if (!Settings.bHoverpack || PTCompat::IsOff(EPTCompat::Hoverpack)) return 0; // game update protection: the saved switch stays on
	return (uint8)(EPTPlayerFlag::Hoverpack | (Settings.Hoverpack.Friction >= FPTHoverpack::StopAtOnce ? EPTPlayerFlag::HoverpackNoDrift : 0));
}

void APTSubsystem::SetHoverpack(bool bEnable)
{
	if (bEnable && (BlockedByHost(EPTPerm::Hoverpack) || PTCompat::IsOff(EPTCompat::Hoverpack))) return;
	Settings.bHoverpack = bEnable;
	PTHeld::Set(Settings, &FPTSettings::bHoverpack, false); // the player's own choice from now on
	Settings.Save();
	// at once, not only at the next TickPlayerExtras (a joined client sends it to the server there)
	constexpr uint8 Both = EPTPlayerFlag::Hoverpack | EPTPlayerFlag::HoverpackNoDrift;
	UPTRemoteCallObject::LocalPlayerFlags = (uint8)((UPTRemoteCallObject::LocalPlayerFlags & ~Both) | HoverpackFlags());
	ApplyHoverpack();
	const FPTHoverpack& V = Settings.Hoverpack;
	UE_LOG(LogPioneerToolkit, Display, TEXT("Hoverpack: %s (speed %.1f, sprint %.1f, acceleration %.1f, friction %.1f / vertical %.1f, radius %.0f; -1 = game)"),
		bEnable ? TEXT("on") : TEXT("off"), V.Speed, V.SprintSpeed, V.Acceleration, V.Friction, V.VerticalFriction, V.SearchRadius);
}

float APTSubsystem::GetHoverpackValue(EPTHoverValue Value) const
{
	const FPTHoverpack& V = Settings.Hoverpack;
	const float Speed = V.Speed > 0.f ? V.Speed : HoverGameSpeed;
	switch (Value)
	{
	case EPTHoverValue::Speed: return Speed;
	case EPTHoverValue::SprintSpeed: return V.SprintSpeed > 0.f ? FMath::Max(V.SprintSpeed, Speed) : Speed * HoverGameSprint;
	case EPTHoverValue::Acceleration: return V.Acceleration > 0.f ? V.Acceleration : HoverGameAcceleration;
	case EPTHoverValue::Friction: return V.Friction >= 0.f ? V.Friction : HoverGameFriction;
	case EPTHoverValue::VerticalFriction: return V.VerticalFriction >= 0.f ? V.VerticalFriction : HoverGameFriction;
	default: return FMath::Max(V.SearchRadius, HoverGameRadius);
	}
}

void APTSubsystem::SetHoverpackValue(EPTHoverValue Value, float NewValue)
{
	FPTHoverpack New = Settings.Hoverpack;
	New.Get(Value) = NewValue;
	New = New.Sanitized();
	if (New == Settings.Hoverpack) return;
	Settings.Hoverpack = New;
	Settings.Save();
	ApplyHoverpack();
}

void APTSubsystem::ResetHoverpackValues()
{
	Settings.Hoverpack = FPTHoverpack();
	Settings.Save();
	ApplyHoverpack();
}

float APTSubsystem::GetHoverpackReachableSpeed() const
{
	float Friction = GetHoverpackValue(EPTHoverValue::Friction);
	if (Friction >= FPTHoverpack::StopAtOnce) Friction = HoverGameFriction;
	const AFGCharacterPlayer* Player = GetPlayer();
	const UFGCharacterMovementComponent* Move = Player ? Player->GetFGMovementComponent() : nullptr;
	if (!Move || Friction < 0.01f) return MAX_flt;
	return Move->MaxAcceleration / 100.f * GetHoverpackValue(EPTHoverValue::Acceleration) / FMath::Max(HoverGameAcceleration, 0.01f) / Friction;
}

void APTSubsystem::SendHoverpack()
{
	if (!IsJoinedClient() || (SentHoverpack.IsSet() && SentHoverpack.GetValue() == Settings.Hoverpack)) return;
	// dragging a slider: a few times a second is enough
	const double Now = FPlatformTime::Seconds();
	if (SentHoverpack.IsSet() && Now - SentHoverpackTime < 0.2) return;
	UPTRemoteCallObject* Rco = GetServerRco();
	if (!Rco) return;
	const bool bFirst = !SentHoverpack.IsSet();
	const FPTHoverpack& V = Settings.Hoverpack;
	Rco->Server_SetHoverpack(V.Speed, V.SprintSpeed, V.Acceleration, V.Friction, V.VerticalFriction, V.SearchRadius);
	SentHoverpack = V;
	SentHoverpackTime = Now;
	if (bFirst) ApplyHoverpack(); // the server's toolkit is known now: speeds count from here on
}

void APTSubsystem::ApplyHoverpack()
{
	UWorld* World = GetWorld();
	if (!World) return;
	if (!bDedicatedServer) UPTRemoteCallObject::LocalHoverpack = Settings.Hoverpack;
	static const FFloatProperty* SpeedField = PT_HoverField(TEXT("mHoverSpeed"));
	static const FFloatProperty* SprintField = PT_HoverField(TEXT("mHoverSprintMultiplier"));
	static const FFloatProperty* AccelerationField = PT_HoverField(TEXT("mHoverAccelerationSpeed"));
	static const FFloatProperty* FrictionField = PT_HoverField(TEXT("mHoverFriction"));
	static const FFloatProperty* RadiusField = PT_HoverField(TEXT("mPowerConnectionSearchRadius"));

	const AFGCharacterPlayer* Me = bDedicatedServer ? nullptr : GetPlayer();
	for (TActorIterator<AFGHoverPack> It(World); It; ++It)
	{
		AFGHoverPack* Pack = *It;
		if (!IsValid(Pack)) continue;
		// the game's values of this hoverpack (another mod's can be faster or reach further)
		const UObject* Game = Pack->GetClass()->GetDefaultObject();
		float Speed = PT_HoverRead(SpeedField, Game, 820.f);
		float Sprint = PT_HoverRead(SprintField, Game, 1.9f);
		float Acceleration = PT_HoverRead(AccelerationField, Game, 2000.f);
		float Friction = PT_HoverRead(FrictionField, Game, 0.8f);
		float Radius = PT_HoverRead(RadiusField, Game, 6200.f);
		if (Me && Pack->GetInstigator() == Me)
		{
			HoverGameSpeed = Speed / 100.f;
			HoverGameSprint = Sprint;
			HoverGameAcceleration = Acceleration / 100.f;
			HoverGameFriction = Friction;
			HoverGameRadius = Radius / 100.f;
		}

		// each hoverpack by its own player's switch and values (multiplayer host: the clients' too)
		FPTHoverpack V;
		if (UPTRemoteCallObject::GetHoverpack(Pack, V))
		{
			if (V.SearchRadius > 0.f) Radius = FMath::Max(Radius, V.SearchRadius * 100.f);
			// a joined client whose server has no toolkit: the server would keep its speeds and pull us back
			if (Pack->HasAuthority() || GetServerRco())
			{
				if (V.Speed > 0.f) Speed = V.Speed * 100.f;
				if (V.SprintSpeed > 0.f) Sprint = FMath::Max(V.SprintSpeed * 100.f, Speed) / FMath::Max(Speed, 1.f);
				if (V.Acceleration > 0.f) Acceleration = V.Acceleration * 100.f;
				if (V.Friction >= 0.f && V.Friction < FPTHoverpack::StopAtOnce) Friction = V.Friction;
			}
		}
		PT_HoverWrite(SpeedField, Pack, Speed);
		PT_HoverWrite(SprintField, Pack, Sprint);
		PT_HoverWrite(AccelerationField, Pack, Acceleration);
		PT_HoverWrite(FrictionField, Pack, Friction);
		PT_HoverWrite(RadiusField, Pack, Radius);
	}
}
