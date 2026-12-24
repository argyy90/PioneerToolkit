#include "PTSettings.h"

#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "PTPlayerModel.h"
#include "PTIrisWings.h"
#include "PTPermissions.h"
#include "PTSafeFile.h"
#include "PTLog.h"

// the file was there but could not be read (another program had it open): this session works with the defaults
// and does not write them over the player's file
static bool GPTSettingsFileLocked = false;

static FLinearColor PT_ColorFromHex(const FString& Hex, const FLinearColor& Fallback)
{
	if (Hex.IsEmpty()) return Fallback;
	return FLinearColor::FromSRGBColor(FColor::FromHex(Hex));
}

float& FPTHoverpack::Get(EPTHoverValue Value)
{
	switch (Value)
	{
	case EPTHoverValue::Speed: return Speed;
	case EPTHoverValue::SprintSpeed: return SprintSpeed;
	case EPTHoverValue::Acceleration: return Acceleration;
	case EPTHoverValue::Friction: return Friction;
	case EPTHoverValue::VerticalFriction: return VerticalFriction;
	default: return SearchRadius;
	}
}

FPTHoverpack FPTHoverpack::Sanitized() const
{
	auto Clean = [](float V, float Min, float Max) { return FMath::IsFinite(V) && V >= 0.f ? FMath::Clamp(V, Min, Max) : -1.f; };
	FPTHoverpack Out;
	Out.Speed = Clean(Speed, 1.f, MaxSpeed);
	Out.SprintSpeed = Clean(SprintSpeed, 1.f, MaxSprintSpeed);
	Out.Acceleration = Clean(Acceleration, 1.f, MaxAcceleration);
	Out.Friction = Clean(Friction, 0.f, StopAtOnce);
	Out.VerticalFriction = Clean(VerticalFriction, 0.f, StopAtOnce);
	Out.SearchRadius = Clean(SearchRadius, 1.f, MaxRadius);
	return Out;
}

FText FPTFlyPreset::GetDisplayLabel() const
{
	// the label comes from the config file: only the names the toolkit gives by default are translated
	if (Label.Equals(TEXT("slow"), ESearchCase::IgnoreCase)) return NSLOCTEXT("PioneerToolkit", "FlyPresetSlow", "slow");
	if (Label.Equals(TEXT("medium"), ESearchCase::IgnoreCase)) return NSLOCTEXT("PioneerToolkit", "FlyPresetMedium", "medium");
	if (Label.Equals(TEXT("fast"), ESearchCase::IgnoreCase)) return NSLOCTEXT("PioneerToolkit", "FlyPresetFast", "fast");
	if (Label.Equals(TEXT("insane"), ESearchCase::IgnoreCase)) return NSLOCTEXT("PioneerToolkit", "FlyPresetInsane", "insane");
	return FText::AsCultureInvariant(Label);
}

static FString PT_ColorToHex(const FLinearColor& C)
{
	return C.ToFColor(true).ToHex();
}

bool PTColor::ParseHex(const FString& Text, FLinearColor& Out)
{
	FString Code = Text.TrimStartAndEnd();
	Code.RemoveFromStart(TEXT("#"));
	if (Code.Len() == 3) Code = FString::Printf(TEXT("%c%c%c%c%c%c"), Code[0], Code[0], Code[1], Code[1], Code[2], Code[2]);
	else if (Code.Len() == 8) Code.LeftInline(6);
	if (Code.Len() != 6) return false;
	for (const TCHAR Ch : Code)
	{
		if (!FChar::IsHexDigit(Ch)) return false;
	}
	FColor C = FColor::FromHex(Code);
	C.A = 255;
	Out = FLinearColor::FromSRGBColor(C);
	return true;
}

FString PTColor::ToHex(const FLinearColor& Color)
{
	const FColor C = Color.ToFColor(true);
	return FString::Printf(TEXT("#%02X%02X%02X"), C.R, C.G, C.B);
}

FVector3f PTColor::ToHsv(const FLinearColor& Color)
{
	const FColor C = Color.ToFColor(true);
	const FLinearColor Hsv = FLinearColor(C.R / 255.f, C.G / 255.f, C.B / 255.f).LinearRGBToHSV();
	return FVector3f(FMath::Clamp(Hsv.R / 360.f, 0.f, 1.f), FMath::Clamp(Hsv.G, 0.f, 1.f), FMath::Clamp(Hsv.B, 0.f, 1.f));
}

FLinearColor PTColor::FromHsv(const FVector3f& Hsv)
{
	float Hue = FMath::Clamp(Hsv.X, 0.f, 1.f);
	if (Hue >= 1.f) Hue = 0.f; // 360 degrees = 0 degrees
	const FLinearColor Rgb = FLinearColor(Hue * 360.f, FMath::Clamp(Hsv.Y, 0.f, 1.f), FMath::Clamp(Hsv.Z, 0.f, 1.f)).HSVToLinearRGB();
	auto To8 = [](float V) { return uint8(FMath::Clamp(FMath::RoundToInt(V * 255.f), 0, 255)); };
	return FLinearColor::FromSRGBColor(FColor(To8(Rgb.R), To8(Rgb.G), To8(Rgb.B), 255));
}

FString FPTSettings::GetFilePath()
{
	return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("PioneerToolkit.json"));
}

const TCHAR* FPTSettings::InspectPartKey(int32 Part)
{
	switch ((EPTInspectPart)Part)
	{
	case EPTInspectPart::Efficiency: return TEXT("inspectEfficiency");
	case EPTInspectPart::Clock: return TEXT("inspectClock");
	case EPTInspectPart::Boost: return TEXT("inspectBoost");
	case EPTInspectPart::Power: return TEXT("inspectPower");
	case EPTInspectPart::Input: return TEXT("inspectInput");
	case EPTInspectPart::Output: return TEXT("inspectOutput");
	default: return TEXT("inspectStatus");
	}
}

void FPTSettings::SetDefaults()
{
	FlyPresets.Reset();
	auto Add = [this](const TCHAR* Key, const TCHAR* Label, float Speed, const FLinearColor& Color)
	{
		FPTFlyPreset P;
		P.Key = Key; P.Label = Label; P.Speed = Speed; P.SprintMultiplier = 3.f; P.Color = Color;
		FlyPresets.Add(P);
	};
	Add(TEXT("s"),  TEXT("slow"),   10.f,   FLinearColor::White);
	Add(TEXT("m"),  TEXT("medium"), 40.f,   FLinearColor::FromSRGBColor(FColor(255, 140, 26)));
	Add(TEXT("f"),  TEXT("fast"),   100.f,  FLinearColor::FromSRGBColor(FColor(51, 153, 255)));
	Add(TEXT("vf"), TEXT("insane"), 1000.f, FLinearColor::FromSRGBColor(FColor(166, 77, 255)));
	ActiveFlyPreset = 1;
	MenuKey = EKeys::Insert;
	NodeUpgradeKey = EKeys::Y;
	ChatKey = EKeys::Enter;
	GameSpeedKey = FPTKeyCombo();
	GameSpeed = 2.f;
	bShowGameSpeedHud = true;
	ForcedWeather = 0;
	StopwatchKey = FPTKeyCombo();
	HealKey = FPTKeyCombo();
	FlyKey = FPTKeyCombo();
	HideHudKey = FPTKeyCombo();
	AdminPanelKey = FPTKeyCombo();
	StatsKey = FPTKeyCombo();
	AcceptTeleportKey = EKeys::PageUp;
	DeclineTeleportKey = EKeys::PageDown;
	for (FPTKeyCombo& Key : FlySpeedKeys) Key = FPTKeyCombo();
	FlyNextKey = FPTKeyCombo();
	FlyPreviousKey = FPTKeyCombo();
	bBlockTeleportRequests = true;
	StopwatchShowSeconds = 5.f;
	bStopwatchLocked = false;
	StopwatchPos = FVector2D(40.f, 140.f);
	bPerfBarOn = false;
	bFastBuildMenuSearch = true;
	bIrisUnlocked = false;
	bIrisInGame = true;
	IrisPlayerModel = -1;
	bIrisPioneerMask = false;
	bHideGasMask = false;
	bHideBackEquipment = false;
	bHideLegEquipment = false;
	IrisWings = 0;
	IrisPersonality = 0;
	ResetIrisMoments();
	bRoseOnStart = false;
	bChristmasOff = false;
	IrisPos = FVector2D(0.03, -1.0);
	bPerfBarLocked = false;
	PerfBarPos = FVector2D(40.f, 300.f);
	Accent = FLinearColor::FromSRGBColor(FColor(0, 210, 225));
	CustomColors.Reset();
	bShowFps = false;
	bShowFlyHud = true;
	bBlueprintTabButton = true;
	bFlyEnabled = false;
	bNoClip = false;
	LastTab = 0;
	MenuLayout = 0;
	bMenuEdgeRight = false;
	bMenuEdgeCollapsed = false;
	MenuTheme = 0;
	Language = TEXT("auto");
	bNoResearchTime = false;
	HardDriveTime = -1.f;
	bNoFog = false;
	bShowResourcesOnMap = false;
	HiddenResources.Reset();
	bResPurity[0] = bResPurity[1] = bResPurity[2] = true;
	bShowCollectibles = false;
	for (bool& b : bCollectibleShown) b = true;
	bNoCost = false;
	bNoPower = false;
	bNoFuel = false;
	bGod = false;
	bTimeOfDayPaused = false;
	AllNodesPurity = -1;
	NodePurityChoice = 2;
	bNodeUpgradeEnabled = true;
	bNoFallDamage = false;
	bNoAmmo = false;
	bSinkEverything = false;
	bDepotUploadFast = false;
	DepotUploadTier = 6;
	bBeltLengthUnlimited = false;
	for (bool& b : bLengthType) b = true;
	bStubbyLifts = false;
	bExtractorWorldGrid = false;
	bVehicleCurveFullSpeed = bVehicleSlopeFullSpeed = bTrainCurveFullSpeed = bTrainSlopeFullSpeed = false;
	bTrainStationsRun = false;
	bMassUpgradeTool = false;
	bTrashEverything = false;
	bNoRadiation = false;
	bHoverpack = false;
	Hoverpack = FPTHoverpack();
	bOneHitKill = false;
	bShowEnemyHealth = false;
	bShowTimeBar = false;
	bOwnNotices = false;
	NoticesPos = FVector2D(-1.0, -1.0);
	bInspect = false;
	bStats = true;
	for (bool& bPart : bInspectPart) bPart = true;
	InspectPos = FVector2D(-1.0, -1.0);
	InspectBgOpacity = 0.72f;
	bTimeBarPart[0] = bTimeBarPart[1] = bTimeBarPart[2] = true;
	bShowFriendlyHealth = false;
	HiddenCreatures.Reset();
	bCreatureNames[0] = bCreatureNames[1] = true;
	bCreatureNumbers[0] = bCreatureNumbers[1] = true;
	bOwnChat = false;
	bInfButtons = true;
	bUnlockButtons = true;
	ChatPosMode = 0;
	ChatPos = FVector2D(24.f, 400.f);
	bChatLocked = false;
	ChatWidth = 620.f;
	ChatHeight = 300.f;
	ChatFontSize = 11;
	ChatBgOpacity = 0.f;
	TimeBarBgOpacity = 0.45f;
	ChatFadeSeconds = 12.f;
	bChatTimestamps = true;
	bChatHideSystem = false;
	bChatSaveLog = false;
	FavoriteItems.Reset();
	bClearInventoryButton = true;
	bActivityLog = true;
	bActivityLogBuild = true;
	ActivityLogMax = 2000;
	bFavBarVisible = false;
	bFavBarLocked = false;
	bFavBarVertical = false;
	FavBarPos = FVector2D(40.f, 220.f);
	FavBarWidth = FavBarHeight = 1.f;
	FavoriteToggles.Reset();
	ToggleUsage.Reset();
	bToggleBarVisible = false;
	bToggleBarLocked = false;
	bToggleBarVertical = true;
	ToggleBarPos = FVector2D(40.f, 460.f);
	ToggleBarWidth = ToggleBarHeight = 1.f;
	ToggleBarMax = 6;
	ToggleBarSource = 0;
	bFlyBarVisible = false;
	bFlyBarLocked = false;
	bFlyBarVertical = false;
	FlyBarPos = FVector2D(40.f, 300.f);
	FlyBarWidth = FlyBarHeight = 1.f;
	bTpBarVisible = false;
	bTpBarLocked = false;
	bTpBarVertical = false;
	TpBarPos = FVector2D(40.f, 380.f);
	TpBarWidth = TpBarHeight = 1.f;
	GiveAmount = 100;
	WindowOffset = FVector2D::ZeroVector;
}

void FPTSettings::Load()
{
	SetDefaults();
	GPTSettingsFileLocked = false;
	bLoaded = true;

	FString Text;
	const PTSafeFile::EResult Loaded = PTSafeFile::LoadText(GetFilePath(), Text);
	if (Loaded == PTSafeFile::EResult::Missing)
	{
		Save(); // write defaults so the user can edit them
		return;
	}
	if (Loaded == PTSafeFile::EResult::Unreadable)
	{
		GPTSettingsFileLocked = true;
		UE_LOG(LogPioneerToolkit, Warning, TEXT("Settings: PioneerToolkit.json could not be read, defaults for now, changes are not saved until the next start"));
		return;
	}

	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		// the next Save writes the defaults: the player's file is copied first
		PTSafeFile::KeepBroken(GetFilePath());
		return;
	}
	FromJson(Root);
}

/** favorite / most used switches are stored by key: switches that were merged into another one */
static FString PT_CurrentToggleKey(const FString& Key)
{
	return Key == TEXT("HoverpackRange") || Key == TEXT("HoverpackNoDrift") ? FString(TEXT("Hoverpack")) : Key;
}

void FPTSettings::FromJson(const TSharedPtr<FJsonObject>& Root)
{
	if (!Root.IsValid()) return;
	const TArray<TSharedPtr<FJsonValue>>* Presets = nullptr;
	if (Root->TryGetArrayField(TEXT("flyPresets"), Presets) && Presets && Presets->Num() > 0)
	{
		FlyPresets.Reset();
		for (const TSharedPtr<FJsonValue>& V : *Presets)
		{
			const TSharedPtr<FJsonObject> O = V.IsValid() ? V->AsObject() : nullptr;
			if (!O.IsValid()) continue;
			FPTFlyPreset P;
			P.Key = O->GetStringField(TEXT("key"));
			P.Label = O->HasField(TEXT("label")) ? O->GetStringField(TEXT("label")) : P.Key;
			P.Speed = (float)O->GetNumberField(TEXT("speed"));
			P.SprintMultiplier = O->HasField(TEXT("sprintMultiplier")) ? (float)O->GetNumberField(TEXT("sprintMultiplier")) : 3.f;
			// capped: the menu can not go higher and the config file must not either
			P.Speed = FMath::Clamp(P.Speed, FPTFlyPreset::MinSpeed, FPTFlyPreset::MaxSpeed);
			P.SprintMultiplier = FMath::Clamp(P.SprintMultiplier, 1.f, FPTFlyPreset::MaxSprintMultiplier);
			P.Color = PT_ColorFromHex(O->HasField(TEXT("color")) ? O->GetStringField(TEXT("color")) : FString(), FLinearColor::White);
			FlyPresets.Add(P);
		}
	}

	int32 Active = ActiveFlyPreset;
	if (Root->TryGetNumberField(TEXT("activeFlyPreset"), Active))
	{
		ActiveFlyPreset = FMath::Clamp(Active, 0, FMath::Max(0, FlyPresets.Num() - 1));
	}

	// a key name ("F2", as before 2.0.1) or a combination ("Ctrl+Alt+MouseScrollUp")
	auto ReadKey = [&Root](const TCHAR* Field, FPTKeyCombo& Out)
	{
		FString KeyName;
		if (Root->TryGetStringField(Field, KeyName)) FPTKeyCombo::Parse(KeyName, Out);
	};
	ReadKey(TEXT("menuKey"), MenuKey);
	ReadKey(TEXT("nodeUpgradeKey"), NodeUpgradeKey);
	ReadKey(TEXT("chatKey"), ChatKey);
	ReadKey(TEXT("gameSpeedKey"), GameSpeedKey);
	ReadKey(TEXT("stopwatchKey"), StopwatchKey);
	ReadKey(TEXT("healKey"), HealKey);
	ReadKey(TEXT("flyKey"), FlyKey);
	ReadKey(TEXT("hideHudKey"), HideHudKey);
	ReadKey(TEXT("adminPanelKey"), AdminPanelKey);
	// keys with a default that may also be cleared: an empty string in the file = no key (the others fall back to the default)
	auto ReadKeyOrNone = [&Root](const TCHAR* Field, FPTKeyCombo& Out)
	{
		FString KeyName;
		if (!Root->TryGetStringField(Field, KeyName)) return; // older file: default
		if (KeyName.IsEmpty()) Out = FPTKeyCombo();
		else FPTKeyCombo::Parse(KeyName, Out);
	};
	ReadKeyOrNone(TEXT("acceptTeleportKey"), AcceptTeleportKey);
	ReadKeyOrNone(TEXT("declineTeleportKey"), DeclineTeleportKey);
	ReadKeyOrNone(TEXT("statsKey"), StatsKey); // 2.0.1, older files: no key
	for (int32 i = 0; i < PTBind::NumFlySpeeds; ++i) ReadKeyOrNone(*FString::Printf(TEXT("flySpeed%dKey"), i + 1), FlySpeedKeys[i]); // 2.0.1
	ReadKeyOrNone(TEXT("flyNextKey"), FlyNextKey);
	ReadKeyOrNone(TEXT("flyPreviousKey"), FlyPreviousKey);
	Root->TryGetBoolField(TEXT("blockTeleportRequests"), bBlockTeleportRequests);
	double SwShow = StopwatchShowSeconds;
	if (Root->TryGetNumberField(TEXT("stopwatchShowSeconds"), SwShow)) StopwatchShowSeconds = FMath::Clamp((float)SwShow, 1.f, 61.f);
	Root->TryGetBoolField(TEXT("stopwatchLocked"), bStopwatchLocked);
	double SwX = StopwatchPos.X, SwY = StopwatchPos.Y;
	if (Root->TryGetNumberField(TEXT("stopwatchX"), SwX) && Root->TryGetNumberField(TEXT("stopwatchY"), SwY)) StopwatchPos = FVector2D(SwX, SwY);
	Root->TryGetBoolField(TEXT("perfBarOn"), bPerfBarOn);
	// added in 1.1.7: older files do not have it, the default stays (on)
	Root->TryGetBoolField(TEXT("fastBuildMenuSearch"), bFastBuildMenuSearch);
	Root->TryGetBoolField(TEXT("irisUnlocked"), bIrisUnlocked);
	Root->TryGetBoolField(TEXT("irisInGame"), bIrisInGame);
	// added in 1.1.7: older files do not have them, the pioneer stays as it is
	int32 Model = IrisPlayerModel;
	if (Root->TryGetNumberField(TEXT("irisPlayerModel"), Model)) IrisPlayerModel = FMath::Clamp(Model, -1, PTPlayerModel::NumModels - 1);
	Root->TryGetBoolField(TEXT("irisPioneerMask"), bIrisPioneerMask);
	Root->TryGetBoolField(TEXT("hideGasMask"), bHideGasMask);
	Root->TryGetBoolField(TEXT("hideBackEquipment"), bHideBackEquipment);
	Root->TryGetBoolField(TEXT("hideLegEquipment"), bHideLegEquipment);
	// added in 2.0.0: older files do not have it, no wings
	int32 Wings = IrisWings;
	if (Root->TryGetNumberField(TEXT("irisWings"), Wings)) IrisWings = PTIrisWings::Clamp(Wings);
	int32 Personality = IrisPersonality; // 2.0.1: missing = friendly
	if (Root->TryGetNumberField(TEXT("irisPersonality"), Personality)) IrisPersonality = FMath::Clamp(Personality, 0, 3);
	// added in 2.0.0 ("Her moments" on the Iris page): older files do not have them, the defaults stay (her old values)
	auto ReadRange = [&Root](const TCHAR* Key, float& Value, float Max)
	{
		double V = Value;
		if (Root->TryGetNumberField(Key, V)) Value = FMath::Clamp(static_cast<float>(V), 0.f, Max);
	};
	ReadRange(TEXT("irisTipMinutes"), IrisTipMinutes, 240.f);
	ReadRange(TEXT("irisWalkMinutes"), IrisWalkMinutes, 240.f);
	ReadRange(TEXT("irisSceneGapMinutes"), IrisSceneGapMinutes, 60.f);
	ReadRange(TEXT("irisAwayMinutes"), IrisAwayMinutes, 60.f);
	ReadRange(TEXT("irisLongSessionHours"), IrisLongSessionHours, 12.f);
	ReadRange(TEXT("irisTripChance"), IrisTripChance, 100.f);
	ReadRange(TEXT("irisDoorChance"), IrisDoorChance, 100.f);
	Root->TryGetBoolField(TEXT("irisJoy"), bIrisJoy);
	Root->TryGetBoolField(TEXT("irisLateNight"), bIrisLateNight);
	Root->TryGetBoolField(TEXT("irisFallTrip"), bIrisFallTrip);
	Root->TryGetBoolField(TEXT("irisBigMoments"), bIrisBigMoments);
	Root->TryGetBoolField(TEXT("irisDeaths"), bIrisDeaths); // 2.0.1: missing = on
	Root->TryGetBoolField(TEXT("roseOnStart"), bRoseOnStart);
	// added in 1.1.7: older files do not have it, the Christmas look stays on
	Root->TryGetBoolField(TEXT("christmasOff"), bChristmasOff);
	double IrisX = IrisPos.X, IrisY = IrisPos.Y;
	if (Root->TryGetNumberField(TEXT("irisX"), IrisX) && Root->TryGetNumberField(TEXT("irisY"), IrisY))
	{
		IrisPos = FVector2D(FMath::Clamp(IrisX, 0.0, 1.0), IrisY < 0.0 ? -1.0 : FMath::Min(IrisY, 2000.0));
		// the first default place (bottom left, only in test builds) moves to the new default (top left)
		if (FMath::IsNearlyEqual(IrisX, 0.08) && FMath::IsNearlyEqual(IrisY, 6.0)) IrisPos = FVector2D(0.03, -1.0);
	}
	Root->TryGetBoolField(TEXT("perfBarLocked"), bPerfBarLocked);
	double PerfX = PerfBarPos.X, PerfY = PerfBarPos.Y;
	if (Root->TryGetNumberField(TEXT("perfBarX"), PerfX) && Root->TryGetNumberField(TEXT("perfBarY"), PerfY)) PerfBarPos = FVector2D(PerfX, PerfY);
	double Speed = GameSpeed;
	if (Root->TryGetNumberField(TEXT("gameSpeed"), Speed)) GameSpeed = FMath::Clamp((float)Speed, 1.f, 10.f);

	FString AccentHex;
	if (Root->TryGetStringField(TEXT("accent"), AccentHex))
	{
		// only a real color code: anything else keeps the default menu color
		FLinearColor Parsed;
		if (PTColor::ParseHex(AccentHex, Parsed)) Accent = Parsed;
	}
	const TArray<TSharedPtr<FJsonValue>>* SavedColors = nullptr;
	if (Root->TryGetArrayField(TEXT("customColors"), SavedColors) && SavedColors)
	{
		// saved colors from the file: only valid codes, no doubles, at most MaxCustomColors
		CustomColors.Reset();
		TSet<FString> Seen;
		for (const TSharedPtr<FJsonValue>& V : *SavedColors)
		{
			if (CustomColors.Num() >= MaxCustomColors) break;
			FString Code;
			FLinearColor Parsed;
			if (!V.IsValid() || !V->TryGetString(Code) || !PTColor::ParseHex(Code, Parsed)) continue;
			bool bAlready = false;
			Seen.Add(PTColor::ToHex(Parsed), &bAlready);
			if (!bAlready) CustomColors.Add(Parsed);
		}
	}

	Root->TryGetBoolField(TEXT("showFps"), bShowFps);
	Root->TryGetBoolField(TEXT("showFlyHud"), bShowFlyHud);
	Root->TryGetBoolField(TEXT("blueprintTabButton"), bBlueprintTabButton);
	Root->TryGetBoolField(TEXT("flyEnabled"), bFlyEnabled);
	Root->TryGetNumberField(TEXT("lastTab"), LastTab);
	// added in 2.0.2: older files do not have them, the menu stays a window
	Root->TryGetNumberField(TEXT("menuLayout"), MenuLayout);
	MenuLayout = FMath::Clamp(MenuLayout, 0, 2);
	Root->TryGetBoolField(TEXT("menuEdgeRight"), bMenuEdgeRight);
	Root->TryGetBoolField(TEXT("menuEdgeCollapsed"), bMenuEdgeCollapsed);
	Root->TryGetNumberField(TEXT("menuTheme"), MenuTheme);
	MenuTheme = FMath::Clamp(MenuTheme, 0, 5);
	Root->TryGetStringField(TEXT("language"), Language);
	Root->TryGetBoolField(TEXT("noResearchTime"), bNoResearchTime);
	double Hdd = HardDriveTime;
	if (Root->TryGetNumberField(TEXT("hardDriveTime"), Hdd)) HardDriveTime = (float)Hdd;
	Root->TryGetBoolField(TEXT("noFog"), bNoFog);
	Root->TryGetBoolField(TEXT("noCost"), bNoCost);
	Root->TryGetBoolField(TEXT("noPower"), bNoPower);
	Root->TryGetBoolField(TEXT("noFuel"), bNoFuel);
	Root->TryGetBoolField(TEXT("invincible"), bGod);
	Root->TryGetBoolField(TEXT("pauseTimeOfDay"), bTimeOfDayPaused);
	{
		// all nodes impure / normal / pure: one number; older files only have the "allNodesPure" switch
		double Purity = -1.0;
		bool bOldPure = false;
		if (Root->TryGetNumberField(TEXT("allNodesPurity"), Purity)) AllNodesPurity = (int32)Purity;
		else AllNodesPurity = Root->TryGetBoolField(TEXT("allNodesPure"), bOldPure) && bOldPure ? 2 : -1;
		if (AllNodesPurity < 0 || AllNodesPurity > 2) AllNodesPurity = -1; // broken value: off
		double Choice = 2.0;
		NodePurityChoice = Root->TryGetNumberField(TEXT("nodePurityChoice"), Choice) ? (int32)Choice : 2;
		if (AllNodesPurity >= 0) NodePurityChoice = AllNodesPurity; // the one that is on wins
		if (NodePurityChoice < 0 || NodePurityChoice > 2) NodePurityChoice = 2;
	}
	Root->TryGetBoolField(TEXT("nodeUpgradeEnabled"), bNodeUpgradeEnabled);
	Root->TryGetBoolField(TEXT("noFallDamage"), bNoFallDamage);
	Root->TryGetBoolField(TEXT("noAmmo"), bNoAmmo);
	Root->TryGetBoolField(TEXT("sinkEverything"), bSinkEverything);
	// added in 1.1.6: older files have neither, the defaults stay (off, Mk.6)
	Root->TryGetBoolField(TEXT("depotUploadFast"), bDepotUploadFast);
	{
		double Tier = 6.0;
		DepotUploadTier = Root->TryGetNumberField(TEXT("depotUploadTier"), Tier) ? FMath::Clamp((int32)Tier, 1, 6) : 6;
	}
	Root->TryGetBoolField(TEXT("beltLengthUnlimited"), bBeltLengthUnlimited);
	for (int32 i = 0; i < (int32)UE_ARRAY_COUNT(bLengthType); ++i) Root->TryGetBoolField(FString::Printf(TEXT("lengthType%d"), i), bLengthType[i]);
	// never "unlimited length" with nothing in it (e.g. all turned off by hand in the file): all on again
	bool bAnyLengthType = false;
	for (bool b : bLengthType) bAnyLengthType |= b;
	if (!bAnyLengthType) for (bool& b : bLengthType) b = true;
	Root->TryGetBoolField(TEXT("stubbyLifts"), bStubbyLifts);
	Root->TryGetBoolField(TEXT("extractorWorldGrid"), bExtractorWorldGrid); // missing (older files) = off
	Root->TryGetBoolField(TEXT("trainStationsRun"), bTrainStationsRun); // missing (older files) = off
	Root->TryGetBoolField(TEXT("vehicleCurveFullSpeed"), bVehicleCurveFullSpeed);
	Root->TryGetBoolField(TEXT("vehicleSlopeFullSpeed"), bVehicleSlopeFullSpeed);
	Root->TryGetBoolField(TEXT("trainCurveFullSpeed"), bTrainCurveFullSpeed);
	Root->TryGetBoolField(TEXT("trainSlopeFullSpeed"), bTrainSlopeFullSpeed);
	Root->TryGetBoolField(TEXT("massUpgradeTool"), bMassUpgradeTool);
	Root->TryGetBoolField(TEXT("trashEverything"), bTrashEverything);
	Root->TryGetBoolField(TEXT("noRadiation"), bNoRadiation);
	if (Root->TryGetBoolField(TEXT("hoverpack"), bHoverpack))
	{
		auto Read = [&Root](const TCHAR* Key, float& Value) { double V = Value; if (Root->TryGetNumberField(Key, V)) Value = (float)V; };
		Read(TEXT("hoverpackSpeed"), Hoverpack.Speed);
		Read(TEXT("hoverpackSprintSpeed"), Hoverpack.SprintSpeed);
		Read(TEXT("hoverpackAcceleration"), Hoverpack.Acceleration);
		Read(TEXT("hoverpackFriction"), Hoverpack.Friction);
		Read(TEXT("hoverpackVerticalFriction"), Hoverpack.VerticalFriction); // missing (older files) = the game's
		Read(TEXT("hoverpackSearchRadius"), Hoverpack.SearchRadius);
		Hoverpack = Hoverpack.Sanitized();
	}
	else
	{
		// files and profiles from before the one switch: two switches. What was on stays on, the other part stays the game's
		bool bOldRange = false, bOldNoDrift = false;
		const bool bHasRange = Root->TryGetBoolField(TEXT("hoverpackRange"), bOldRange);
		const bool bHasNoDrift = Root->TryGetBoolField(TEXT("hoverpackNoDrift"), bOldNoDrift);
		if (bHasRange || bHasNoDrift)
		{
			// both off = off, also when a profile is loaded over settings that have it on
			bHoverpack = bOldRange || bOldNoDrift;
			Hoverpack = FPTHoverpack();
			if (bHoverpack && !bOldRange) Hoverpack.SearchRadius = -1.f;
			if (bHoverpack && !bOldNoDrift) Hoverpack.Friction = -1.f;
		}
	}
	Root->TryGetBoolField(TEXT("oneHitKill"), bOneHitKill);
	Root->TryGetBoolField(TEXT("showEnemyHealth"), bShowEnemyHealth);
	Root->TryGetBoolField(TEXT("showTimeBar"), bShowTimeBar);
	Root->TryGetBoolField(TEXT("ownNotices"), bOwnNotices);
	double NoticesX = -1.0, NoticesY = -1.0;
	if (Root->TryGetNumberField(TEXT("noticesX"), NoticesX) && Root->TryGetNumberField(TEXT("noticesY"), NoticesY))
	{
		NoticesPos = NoticesX < 0.0 ? FVector2D(-1.0, -1.0) : FVector2D(FMath::Min(NoticesX, 8000.0), FMath::Clamp(NoticesY, 0.0, 8000.0));
	}
	Root->TryGetBoolField(TEXT("inspect"), bInspect);
	Root->TryGetBoolField(TEXT("stats"), bStats); // 2.0.1, older files: on
	for (int32 i = 0; i < (int32)EPTInspectPart::Count; ++i) Root->TryGetBoolField(InspectPartKey(i), bInspectPart[i]);
	double InspectNum = 0.0, InspectY = -1.0;
	if (Root->TryGetNumberField(TEXT("inspectX"), InspectNum) && Root->TryGetNumberField(TEXT("inspectY"), InspectY))
	{
		InspectPos = InspectNum < 0.0 ? FVector2D(-1.0, -1.0) : FVector2D(FMath::Min(InspectNum, 8000.0), FMath::Clamp(InspectY, 0.0, 8000.0));
	}
	if (Root->TryGetNumberField(TEXT("inspectBgOpacity"), InspectNum)) InspectBgOpacity = FMath::Clamp((float)InspectNum, 0.f, 1.f);
	for (int32 i = 0; i < 3; ++i) Root->TryGetBoolField(FString::Printf(TEXT("timeBarPart%d"), i), bTimeBarPart[i]);
	// never an empty time bar (e.g. all three turned off by hand in the file): show all again
	if (!bTimeBarPart[0] && !bTimeBarPart[1] && !bTimeBarPart[2]) bTimeBarPart[0] = bTimeBarPart[1] = bTimeBarPart[2] = true;
	Root->TryGetBoolField(TEXT("showFriendlyHealth"), bShowFriendlyHealth);
	for (int32 i = 0; i < 2; ++i)
	{
		Root->TryGetBoolField(FString::Printf(TEXT("creatureNames%d"), i), bCreatureNames[i]);
		Root->TryGetBoolField(FString::Printf(TEXT("creatureNumbers%d"), i), bCreatureNumbers[i]);
	}
	const TArray<TSharedPtr<FJsonValue>>* HiddenCreatureList = nullptr;
	if (Root->TryGetArrayField(TEXT("hiddenCreatures"), HiddenCreatureList) && HiddenCreatureList)
	{
		HiddenCreatures.Reset();
		for (const TSharedPtr<FJsonValue>& V : *HiddenCreatureList)
		{
			FString Name;
			if (V.IsValid() && V->TryGetString(Name) && !Name.IsEmpty()) HiddenCreatures.AddUnique(Name);
		}
	}
	Root->TryGetBoolField(TEXT("ownChat"), bOwnChat);
	Root->TryGetBoolField(TEXT("infButtons"), bInfButtons);
	Root->TryGetBoolField(TEXT("unlockButtons"), bUnlockButtons);
	// admin panel: { "fly": true, "noCost": false, ... }; a missing key (older file, new option) = allowed
	ClientDenied = 0;
	const TSharedPtr<FJsonObject>* Perms = nullptr;
	if (Root->TryGetObjectField(TEXT("clientPermissions"), Perms) && Perms && Perms->IsValid())
	{
		for (const PTPerm::FInfo& Info : PTPerm::All())
		{
			bool bAllowed = true;
			if ((*Perms)->TryGetBoolField(Info.Key, bAllowed) && !bAllowed) ClientDenied |= PTPerm::Bit(Info.Perm);
		}
	}
	Root->TryGetNumberField(TEXT("chatPosMode"), ChatPosMode);
	double ChatX = ChatPos.X, ChatY = ChatPos.Y;
	if (Root->TryGetNumberField(TEXT("chatX"), ChatX) && Root->TryGetNumberField(TEXT("chatY"), ChatY)) ChatPos = FVector2D(ChatX, ChatY);
	Root->TryGetBoolField(TEXT("chatLocked"), bChatLocked);
	double ChatNum = 0.0;
	if (Root->TryGetNumberField(TEXT("chatWidth"), ChatNum)) ChatWidth = FMath::Clamp((float)ChatNum, 300.f, 1200.f);
	if (Root->TryGetNumberField(TEXT("chatHeight"), ChatNum)) ChatHeight = FMath::Clamp((float)ChatNum, 100.f, 700.f);
	Root->TryGetNumberField(TEXT("chatFontSize"), ChatFontSize);
	ChatFontSize = FMath::Clamp(ChatFontSize, 8, 18);
	if (Root->TryGetNumberField(TEXT("chatBgOpacity"), ChatNum)) ChatBgOpacity = FMath::Clamp((float)ChatNum, 0.f, 0.95f);
	if (Root->TryGetNumberField(TEXT("timeBarBgOpacity"), ChatNum)) TimeBarBgOpacity = FMath::Clamp((float)ChatNum, 0.f, 1.f);
	if (Root->TryGetNumberField(TEXT("chatFadeSeconds"), ChatNum)) ChatFadeSeconds = FMath::Clamp((float)ChatNum, 3.f, 61.f);
	Root->TryGetBoolField(TEXT("chatTimestamps"), bChatTimestamps);
	Root->TryGetBoolField(TEXT("chatHideSystem"), bChatHideSystem);
	Root->TryGetBoolField(TEXT("chatSaveLog"), bChatSaveLog);
	Root->TryGetBoolField(TEXT("showResourcesOnMap"), bShowResourcesOnMap);
	Root->TryGetBoolField(TEXT("resImpure"), bResPurity[0]);
	Root->TryGetBoolField(TEXT("resNormal"), bResPurity[1]);
	Root->TryGetBoolField(TEXT("resPure"), bResPurity[2]);
	Root->TryGetBoolField(TEXT("showCollectibles"), bShowCollectibles);
	for (int32 i = 0; i < 6; ++i) Root->TryGetBoolField(FString::Printf(TEXT("collectible%d"), i), bCollectibleShown[i]);
	const TArray<TSharedPtr<FJsonValue>>* Hidden = nullptr;
	if (Root->TryGetArrayField(TEXT("hiddenResources"), Hidden) && Hidden)
	{
		HiddenResources.Reset();
		for (const TSharedPtr<FJsonValue>& V : *Hidden)
		{
			FString Name;
			if (V.IsValid() && V->TryGetString(Name) && !Name.IsEmpty()) HiddenResources.AddUnique(Name);
		}
	}
	Root->TryGetBoolField(TEXT("showGameSpeedHud"), bShowGameSpeedHud);
	Root->TryGetNumberField(TEXT("forcedWeather"), ForcedWeather);
	Root->TryGetBoolField(TEXT("clearInventoryButton"), bClearInventoryButton);
	Root->TryGetBoolField(TEXT("activityLog"), bActivityLog);
	Root->TryGetBoolField(TEXT("activityLogBuild"), bActivityLogBuild);
	Root->TryGetNumberField(TEXT("activityLogMax"), ActivityLogMax);
	ActivityLogMax = FMath::Clamp(ActivityLogMax, 100, 20000);
	Root->TryGetBoolField(TEXT("favBarVisible"), bFavBarVisible);
	Root->TryGetBoolField(TEXT("favBarLocked"), bFavBarLocked);
	Root->TryGetBoolField(TEXT("favBarVertical"), bFavBarVertical);
	double FavX = FavBarPos.X, FavY = FavBarPos.Y;
	if (Root->TryGetNumberField(TEXT("favBarX"), FavX) && Root->TryGetNumberField(TEXT("favBarY"), FavY)) FavBarPos = FVector2D(FavX, FavY);
	Root->TryGetBoolField(TEXT("flyBarVisible"), bFlyBarVisible);
	Root->TryGetBoolField(TEXT("flyBarLocked"), bFlyBarLocked);
	Root->TryGetBoolField(TEXT("flyBarVertical"), bFlyBarVertical);
	double FlyX = FlyBarPos.X, FlyY = FlyBarPos.Y;
	if (Root->TryGetNumberField(TEXT("flyBarX"), FlyX) && Root->TryGetNumberField(TEXT("flyBarY"), FlyY)) FlyBarPos = FVector2D(FlyX, FlyY);
	Root->TryGetBoolField(TEXT("tpBarVisible"), bTpBarVisible);
	Root->TryGetBoolField(TEXT("tpBarLocked"), bTpBarLocked);
	Root->TryGetBoolField(TEXT("tpBarVertical"), bTpBarVertical);
	{
		// button size of the on-screen bars
		const TPair<const TCHAR*, float*> BarSizes[] = {
			{ TEXT("favBarWidth"), &FavBarWidth }, { TEXT("favBarHeight"), &FavBarHeight },
			{ TEXT("flyBarWidth"), &FlyBarWidth }, { TEXT("flyBarHeight"), &FlyBarHeight },
			{ TEXT("tpBarWidth"), &TpBarWidth }, { TEXT("tpBarHeight"), &TpBarHeight } };
		for (const TPair<const TCHAR*, float*>& Size : BarSizes)
		{
			double Value = 1.0;
			if (Root->TryGetNumberField(Size.Key, Value)) *Size.Value = FMath::Clamp((float)Value, 0.5f, 2.f);
		}
	}
	double TpX = TpBarPos.X, TpY = TpBarPos.Y;
	if (Root->TryGetNumberField(TEXT("tpBarX"), TpX) && Root->TryGetNumberField(TEXT("tpBarY"), TpY)) TpBarPos = FVector2D(TpX, TpY);
	const TArray<TSharedPtr<FJsonValue>>* Favorites = nullptr;
	if (Root->TryGetArrayField(TEXT("favoriteItems"), Favorites) && Favorites)
	{
		FavoriteItems.Reset();
		for (const TSharedPtr<FJsonValue>& V : *Favorites)
		{
			FString Name;
			if (V.IsValid() && V->TryGetString(Name) && !Name.IsEmpty()) FavoriteItems.AddUnique(Name);
		}
	}
	Root->TryGetNumberField(TEXT("giveAmount"), GiveAmount);
	GiveAmount = FMath::Clamp(GiveAmount, 1, 100000);

	// favorite switches and quick bar (2.0.1): missing in older files = no favorites, bar off
	const TArray<TSharedPtr<FJsonValue>>* FavToggles = nullptr;
	if (Root->TryGetArrayField(TEXT("favoriteToggles"), FavToggles) && FavToggles)
	{
		FavoriteToggles.Reset();
		for (const TSharedPtr<FJsonValue>& V : *FavToggles)
		{
			FString Key;
			if (V.IsValid() && V->TryGetString(Key)) Key = PT_CurrentToggleKey(Key);
			if (!Key.IsEmpty() && FavoriteToggles.Num() < MaxFavoriteToggles) FavoriteToggles.AddUnique(Key);
		}
	}
	const TSharedPtr<FJsonObject>* Usage = nullptr;
	if (Root->TryGetObjectField(TEXT("toggleUsage"), Usage) && Usage && Usage->IsValid())
	{
		ToggleUsage.Reset();
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Field : (*Usage)->Values)
		{
			double Score = 0.0;
			if (!Field.Key.IsEmpty() && Field.Value.IsValid() && Field.Value->TryGetNumber(Score) && FMath::IsFinite(Score) && Score > 0.0)
			{
				float& Kept = ToggleUsage.FindOrAdd(PT_CurrentToggleKey(Field.Key), 0.f);
				Kept = FMath::Max(Kept, FMath::Min((float)Score, 1000.f));
			}
		}
	}
	Root->TryGetBoolField(TEXT("toggleBarVisible"), bToggleBarVisible);
	Root->TryGetBoolField(TEXT("toggleBarLocked"), bToggleBarLocked);
	Root->TryGetBoolField(TEXT("toggleBarVertical"), bToggleBarVertical);
	double TogX = ToggleBarPos.X, TogY = ToggleBarPos.Y;
	if (Root->TryGetNumberField(TEXT("toggleBarX"), TogX) && Root->TryGetNumberField(TEXT("toggleBarY"), TogY)) ToggleBarPos = FVector2D(TogX, TogY);
	double TogSize = 1.0;
	if (Root->TryGetNumberField(TEXT("toggleBarWidth"), TogSize)) ToggleBarWidth = FMath::Clamp((float)TogSize, 0.5f, 2.f);
	if (Root->TryGetNumberField(TEXT("toggleBarHeight"), TogSize)) ToggleBarHeight = FMath::Clamp((float)TogSize, 0.5f, 2.f);
	Root->TryGetNumberField(TEXT("toggleBarMax"), ToggleBarMax);
	ToggleBarMax = FMath::Clamp(ToggleBarMax, 1, 10);
	Root->TryGetNumberField(TEXT("toggleBarSource"), ToggleBarSource);
	ToggleBarSource = FMath::Clamp(ToggleBarSource, 0, 2);
}

FPTWorldSettings FPTWorldSettings::From(const FPTSettings& S)
{
	FPTWorldSettings W;
	W.bSinkEverything = S.bSinkEverything;
	W.bTrashEverything = S.bTrashEverything;
	W.bBeltLengthUnlimited = S.bBeltLengthUnlimited;
	W.LengthTypes = 0;
	for (int32 i = 0; i < (int32)UE_ARRAY_COUNT(S.bLengthType); ++i) if (S.bLengthType[i]) W.LengthTypes |= (uint8)(1 << i);
	W.bStubbyLifts = S.bStubbyLifts;
	W.bDepotUploadFast = S.bDepotUploadFast;
	W.DepotUploadTier = S.DepotUploadTier;
	W.AllNodesPurity = (int8)FMath::Clamp(S.AllNodesPurity, -1, 2);
	W.bNodeUpgradeEnabled = S.bNodeUpgradeEnabled;
	W.bInfButtons = S.bInfButtons;
	W.bUnlockButtons = S.bUnlockButtons;
	W.bTrainStationsRun = S.bTrainStationsRun;
	W.VehicleFlags = (uint8)((S.bVehicleCurveFullSpeed ? 1 : 0) | (S.bVehicleSlopeFullSpeed ? 2 : 0) | (S.bTrainCurveFullSpeed ? 4 : 0) | (S.bTrainSlopeFullSpeed ? 8 : 0));
	return W;
}

void FPTWorldSettings::To(FPTSettings& S) const
{
	S.bSinkEverything = bSinkEverything;
	S.bTrashEverything = bTrashEverything;
	S.bBeltLengthUnlimited = bBeltLengthUnlimited;
	for (int32 i = 0; i < (int32)UE_ARRAY_COUNT(S.bLengthType); ++i) S.bLengthType[i] = (LengthTypes & (1 << i)) != 0;
	S.bStubbyLifts = bStubbyLifts;
	S.bDepotUploadFast = bDepotUploadFast;
	S.DepotUploadTier = FMath::Clamp(DepotUploadTier, 1, 6);
	S.bVehicleCurveFullSpeed = (VehicleFlags & 1) != 0;
	S.bVehicleSlopeFullSpeed = (VehicleFlags & 2) != 0;
	S.bTrainCurveFullSpeed = (VehicleFlags & 4) != 0;
	S.bTrainSlopeFullSpeed = (VehicleFlags & 8) != 0;
	S.AllNodesPurity = FMath::Clamp((int32)AllNodesPurity, -1, 2);
	S.bNodeUpgradeEnabled = bNodeUpgradeEnabled;
	S.bInfButtons = bInfButtons;
	S.bUnlockButtons = bUnlockButtons;
	S.bTrainStationsRun = bTrainStationsRun;
}

bool FPTSettings::* const PTHeld::Fields[PTHeld::Num] = { &FPTSettings::bGod, &FPTSettings::bNoFallDamage, &FPTSettings::bNoRadiation,
	&FPTSettings::bNoAmmo, &FPTSettings::bOneHitKill, &FPTSettings::bHoverpack, &FPTSettings::bMassUpgradeTool };

void PTHeld::Set(FPTSettings& Settings, bool FPTSettings::* Field, bool bHeld)
{
	for (int32 i = 0; i < Num; ++i)
	{
		if (Fields[i] != Field) continue;
		if (bHeld) Settings.HeldBack |= (uint8)(1 << i);
		else Settings.HeldBack &= (uint8)~(1 << i);
	}
}

FPTSettings FPTSettings::GetOwn() const
{
	FPTSettings Own = *this;
	if (OwnWorldValues.IsSet())
	{
		Own.OwnWorldValues.Reset();
		OwnWorldValues->To(Own);
	}
	for (int32 i = 0; i < PTHeld::Num; ++i) if (HeldBack & (1 << i)) Own.*PTHeld::Fields[i] = true;
	Own.HeldBack = 0;
	return Own;
}

// FBatchSave: Save() calls in between only mark the file as due
static int32 GPTSaveBatch = 0;
static bool GPTSaveDue = false;
static uint32 GPTSettingsRevision = 0;

uint32 FPTSettings::GetRevision()
{
	return GPTSettingsRevision;
}

FPTSettings::FBatchSave::FBatchSave(const FPTSettings& InSettings)
	: Settings(InSettings)
{
	++GPTSaveBatch;
}

FPTSettings::FBatchSave::~FBatchSave()
{
	if (--GPTSaveBatch > 0 || !GPTSaveDue) return;
	GPTSaveDue = false;
	Settings.Save();
}

void FPTSettings::Save() const
{
	++GPTSettingsRevision;
	if (!bLoaded)
	{
		UE_LOG(LogPioneerToolkit, Warning, TEXT("Settings: not saved, PioneerToolkit.json was not read yet"));
		return;
	}
	if (GPTSettingsFileLocked) return; // see Load: never write the defaults over the player's file
	if (GPTSaveBatch > 0) { GPTSaveDue = true; return; }
	// joined a multiplayer game: keep the player's own world settings in the file, not the server's, and the cheats the host blocks
	const TSharedRef<FJsonObject> Root = OwnWorldValues.IsSet() || HeldBack != 0 ? GetOwn().ToJson() : ToJson();
	FString Out;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Out);
	FJsonSerializer::Serialize(Root, Writer);
	PTSafeFile::SaveText(GetFilePath(), Out);
}

TSharedRef<FJsonObject> FPTSettings::ToJson() const
{
	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();

	TArray<TSharedPtr<FJsonValue>> Presets;
	for (const FPTFlyPreset& P : FlyPresets)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("key"), P.Key);
		O->SetStringField(TEXT("label"), P.Label);
		O->SetNumberField(TEXT("speed"), P.Speed);
		O->SetNumberField(TEXT("sprintMultiplier"), P.SprintMultiplier);
		O->SetStringField(TEXT("color"), PT_ColorToHex(P.Color));
		Presets.Add(MakeShared<FJsonValueObject>(O));
	}
	Root->SetArrayField(TEXT("flyPresets"), Presets);
	Root->SetNumberField(TEXT("activeFlyPreset"), ActiveFlyPreset);
	Root->SetStringField(TEXT("menuKey"), MenuKey.ToString());
	Root->SetStringField(TEXT("nodeUpgradeKey"), NodeUpgradeKey.ToString());
	Root->SetStringField(TEXT("chatKey"), ChatKey.ToString());
	Root->SetStringField(TEXT("gameSpeedKey"), GameSpeedKey.ToString());
	Root->SetNumberField(TEXT("gameSpeed"), GameSpeed);
	Root->SetStringField(TEXT("stopwatchKey"), StopwatchKey.ToString());
	Root->SetStringField(TEXT("healKey"), HealKey.ToString());
	Root->SetStringField(TEXT("flyKey"), FlyKey.ToString());
	Root->SetStringField(TEXT("hideHudKey"), HideHudKey.ToString());
	Root->SetStringField(TEXT("adminPanelKey"), AdminPanelKey.ToString());
	Root->SetStringField(TEXT("acceptTeleportKey"), AcceptTeleportKey.ToString());
	Root->SetStringField(TEXT("declineTeleportKey"), DeclineTeleportKey.ToString());
	Root->SetStringField(TEXT("statsKey"), StatsKey.ToString());
	for (int32 i = 0; i < PTBind::NumFlySpeeds; ++i) Root->SetStringField(FString::Printf(TEXT("flySpeed%dKey"), i + 1), FlySpeedKeys[i].ToString());
	Root->SetStringField(TEXT("flyNextKey"), FlyNextKey.ToString());
	Root->SetStringField(TEXT("flyPreviousKey"), FlyPreviousKey.ToString());
	Root->SetBoolField(TEXT("blockTeleportRequests"), bBlockTeleportRequests);
	Root->SetNumberField(TEXT("stopwatchShowSeconds"), StopwatchShowSeconds);
	Root->SetBoolField(TEXT("stopwatchLocked"), bStopwatchLocked);
	Root->SetNumberField(TEXT("stopwatchX"), StopwatchPos.X);
	Root->SetNumberField(TEXT("stopwatchY"), StopwatchPos.Y);
	Root->SetBoolField(TEXT("perfBarOn"), bPerfBarOn);
	Root->SetBoolField(TEXT("fastBuildMenuSearch"), bFastBuildMenuSearch);
	Root->SetBoolField(TEXT("irisUnlocked"), bIrisUnlocked);
	Root->SetBoolField(TEXT("irisInGame"), bIrisInGame);
	Root->SetNumberField(TEXT("irisPlayerModel"), IrisPlayerModel);
	Root->SetBoolField(TEXT("irisPioneerMask"), bIrisPioneerMask);
	Root->SetBoolField(TEXT("hideGasMask"), bHideGasMask);
	Root->SetBoolField(TEXT("hideBackEquipment"), bHideBackEquipment);
	Root->SetBoolField(TEXT("hideLegEquipment"), bHideLegEquipment);
	Root->SetNumberField(TEXT("irisWings"), IrisWings);
	Root->SetNumberField(TEXT("irisPersonality"), IrisPersonality);
	Root->SetNumberField(TEXT("irisTipMinutes"), IrisTipMinutes);
	Root->SetNumberField(TEXT("irisWalkMinutes"), IrisWalkMinutes);
	Root->SetNumberField(TEXT("irisSceneGapMinutes"), IrisSceneGapMinutes);
	Root->SetNumberField(TEXT("irisAwayMinutes"), IrisAwayMinutes);
	Root->SetNumberField(TEXT("irisLongSessionHours"), IrisLongSessionHours);
	Root->SetNumberField(TEXT("irisTripChance"), IrisTripChance);
	Root->SetNumberField(TEXT("irisDoorChance"), IrisDoorChance);
	Root->SetBoolField(TEXT("irisJoy"), bIrisJoy);
	Root->SetBoolField(TEXT("irisLateNight"), bIrisLateNight);
	Root->SetBoolField(TEXT("irisFallTrip"), bIrisFallTrip);
	Root->SetBoolField(TEXT("irisBigMoments"), bIrisBigMoments);
	Root->SetBoolField(TEXT("irisDeaths"), bIrisDeaths);
	Root->SetBoolField(TEXT("roseOnStart"), bRoseOnStart);
	Root->SetBoolField(TEXT("christmasOff"), bChristmasOff);
	Root->SetNumberField(TEXT("irisX"), IrisPos.X);
	Root->SetNumberField(TEXT("irisY"), IrisPos.Y);
	Root->SetBoolField(TEXT("perfBarLocked"), bPerfBarLocked);
	Root->SetNumberField(TEXT("perfBarX"), PerfBarPos.X);
	Root->SetNumberField(TEXT("perfBarY"), PerfBarPos.Y);
	Root->SetStringField(TEXT("accent"), PT_ColorToHex(Accent));
	TArray<TSharedPtr<FJsonValue>> SavedColors;
	for (const FLinearColor& C : CustomColors) SavedColors.Add(MakeShared<FJsonValueString>(PTColor::ToHex(C)));
	Root->SetArrayField(TEXT("customColors"), SavedColors);
	Root->SetBoolField(TEXT("showFps"), bShowFps);
	Root->SetBoolField(TEXT("showFlyHud"), bShowFlyHud);
	Root->SetBoolField(TEXT("blueprintTabButton"), bBlueprintTabButton);
	Root->SetBoolField(TEXT("flyEnabled"), bFlyEnabled);
	Root->SetNumberField(TEXT("lastTab"), LastTab);
	Root->SetNumberField(TEXT("menuLayout"), MenuLayout);
	Root->SetBoolField(TEXT("menuEdgeRight"), bMenuEdgeRight);
	Root->SetBoolField(TEXT("menuEdgeCollapsed"), bMenuEdgeCollapsed);
	Root->SetNumberField(TEXT("menuTheme"), MenuTheme);
	Root->SetStringField(TEXT("language"), Language);
	Root->SetBoolField(TEXT("noResearchTime"), bNoResearchTime);
	Root->SetNumberField(TEXT("hardDriveTime"), HardDriveTime);
	Root->SetBoolField(TEXT("noFog"), bNoFog);
	Root->SetBoolField(TEXT("noCost"), bNoCost);
	Root->SetBoolField(TEXT("noPower"), bNoPower);
	Root->SetBoolField(TEXT("noFuel"), bNoFuel);
	Root->SetBoolField(TEXT("invincible"), bGod);
	Root->SetBoolField(TEXT("pauseTimeOfDay"), bTimeOfDayPaused);
	Root->SetNumberField(TEXT("allNodesPurity"), AllNodesPurity);
	Root->SetBoolField(TEXT("allNodesPure"), AllNodesPurity == 2); // for older versions of the toolkit
	Root->SetNumberField(TEXT("nodePurityChoice"), NodePurityChoice);
	Root->SetBoolField(TEXT("nodeUpgradeEnabled"), bNodeUpgradeEnabled);
	Root->SetBoolField(TEXT("noFallDamage"), bNoFallDamage);
	Root->SetBoolField(TEXT("noAmmo"), bNoAmmo);
	Root->SetBoolField(TEXT("sinkEverything"), bSinkEverything);
	Root->SetBoolField(TEXT("depotUploadFast"), bDepotUploadFast);
	Root->SetNumberField(TEXT("depotUploadTier"), DepotUploadTier);
	Root->SetBoolField(TEXT("beltLengthUnlimited"), bBeltLengthUnlimited);
	for (int32 i = 0; i < (int32)UE_ARRAY_COUNT(bLengthType); ++i) Root->SetBoolField(FString::Printf(TEXT("lengthType%d"), i), bLengthType[i]);
	Root->SetBoolField(TEXT("stubbyLifts"), bStubbyLifts);
	Root->SetBoolField(TEXT("extractorWorldGrid"), bExtractorWorldGrid);
	Root->SetBoolField(TEXT("trainStationsRun"), bTrainStationsRun);
	Root->SetBoolField(TEXT("vehicleCurveFullSpeed"), bVehicleCurveFullSpeed);
	Root->SetBoolField(TEXT("vehicleSlopeFullSpeed"), bVehicleSlopeFullSpeed);
	Root->SetBoolField(TEXT("trainCurveFullSpeed"), bTrainCurveFullSpeed);
	Root->SetBoolField(TEXT("trainSlopeFullSpeed"), bTrainSlopeFullSpeed);
	Root->SetBoolField(TEXT("massUpgradeTool"), bMassUpgradeTool);
	Root->SetBoolField(TEXT("trashEverything"), bTrashEverything);
	Root->SetBoolField(TEXT("noRadiation"), bNoRadiation);
	Root->SetBoolField(TEXT("hoverpack"), bHoverpack);
	Root->SetNumberField(TEXT("hoverpackSpeed"), Hoverpack.Speed);
	Root->SetNumberField(TEXT("hoverpackSprintSpeed"), Hoverpack.SprintSpeed);
	Root->SetNumberField(TEXT("hoverpackAcceleration"), Hoverpack.Acceleration);
	Root->SetNumberField(TEXT("hoverpackFriction"), Hoverpack.Friction);
	Root->SetNumberField(TEXT("hoverpackVerticalFriction"), Hoverpack.VerticalFriction);
	Root->SetNumberField(TEXT("hoverpackSearchRadius"), Hoverpack.SearchRadius);
	Root->SetBoolField(TEXT("oneHitKill"), bOneHitKill);
	Root->SetBoolField(TEXT("showEnemyHealth"), bShowEnemyHealth);
	Root->SetBoolField(TEXT("showTimeBar"), bShowTimeBar);
	Root->SetBoolField(TEXT("ownNotices"), bOwnNotices);
	Root->SetNumberField(TEXT("noticesX"), NoticesPos.X);
	Root->SetNumberField(TEXT("noticesY"), NoticesPos.Y);
	Root->SetBoolField(TEXT("inspect"), bInspect);
	Root->SetBoolField(TEXT("stats"), bStats);
	for (int32 i = 0; i < (int32)EPTInspectPart::Count; ++i) Root->SetBoolField(InspectPartKey(i), bInspectPart[i]);
	Root->SetNumberField(TEXT("inspectX"), InspectPos.X);
	Root->SetNumberField(TEXT("inspectY"), InspectPos.Y);
	Root->SetNumberField(TEXT("inspectBgOpacity"), InspectBgOpacity);
	for (int32 i = 0; i < 3; ++i) Root->SetBoolField(FString::Printf(TEXT("timeBarPart%d"), i), bTimeBarPart[i]);
	Root->SetBoolField(TEXT("showFriendlyHealth"), bShowFriendlyHealth);
	for (int32 i = 0; i < 2; ++i)
	{
		Root->SetBoolField(FString::Printf(TEXT("creatureNames%d"), i), bCreatureNames[i]);
		Root->SetBoolField(FString::Printf(TEXT("creatureNumbers%d"), i), bCreatureNumbers[i]);
	}
	TArray<TSharedPtr<FJsonValue>> HiddenCreatureValues;
	for (const FString& Name : HiddenCreatures) HiddenCreatureValues.Add(MakeShared<FJsonValueString>(Name));
	Root->SetArrayField(TEXT("hiddenCreatures"), HiddenCreatureValues);
	Root->SetBoolField(TEXT("ownChat"), bOwnChat);
	Root->SetBoolField(TEXT("infButtons"), bInfButtons);
	Root->SetBoolField(TEXT("unlockButtons"), bUnlockButtons);
	{
		TSharedRef<FJsonObject> Perms = MakeShared<FJsonObject>();
		for (const PTPerm::FInfo& Info : PTPerm::All()) Perms->SetBoolField(Info.Key, (ClientDenied & PTPerm::Bit(Info.Perm)) == 0);
		Root->SetObjectField(TEXT("clientPermissions"), Perms);
	}
	Root->SetNumberField(TEXT("chatPosMode"), ChatPosMode);
	Root->SetNumberField(TEXT("chatX"), ChatPos.X);
	Root->SetNumberField(TEXT("chatY"), ChatPos.Y);
	Root->SetBoolField(TEXT("chatLocked"), bChatLocked);
	Root->SetNumberField(TEXT("chatWidth"), ChatWidth);
	Root->SetNumberField(TEXT("chatHeight"), ChatHeight);
	Root->SetNumberField(TEXT("chatFontSize"), ChatFontSize);
	Root->SetNumberField(TEXT("chatBgOpacity"), ChatBgOpacity);
	Root->SetNumberField(TEXT("timeBarBgOpacity"), TimeBarBgOpacity);
	Root->SetNumberField(TEXT("chatFadeSeconds"), ChatFadeSeconds);
	Root->SetBoolField(TEXT("chatTimestamps"), bChatTimestamps);
	Root->SetBoolField(TEXT("chatHideSystem"), bChatHideSystem);
	Root->SetBoolField(TEXT("chatSaveLog"), bChatSaveLog);
	Root->SetBoolField(TEXT("showResourcesOnMap"), bShowResourcesOnMap);
	TArray<TSharedPtr<FJsonValue>> Hidden;
	for (const FString& Name : HiddenResources) Hidden.Add(MakeShared<FJsonValueString>(Name));
	Root->SetArrayField(TEXT("hiddenResources"), Hidden);
	Root->SetBoolField(TEXT("resImpure"), bResPurity[0]);
	Root->SetBoolField(TEXT("resNormal"), bResPurity[1]);
	Root->SetBoolField(TEXT("resPure"), bResPurity[2]);
	Root->SetBoolField(TEXT("showCollectibles"), bShowCollectibles);
	for (int32 i = 0; i < 6; ++i) Root->SetBoolField(FString::Printf(TEXT("collectible%d"), i), bCollectibleShown[i]);
	Root->SetBoolField(TEXT("showGameSpeedHud"), bShowGameSpeedHud);
	Root->SetNumberField(TEXT("forcedWeather"), ForcedWeather);
	TArray<TSharedPtr<FJsonValue>> Favorites;
	for (const FString& Name : FavoriteItems) Favorites.Add(MakeShared<FJsonValueString>(Name));
	Root->SetArrayField(TEXT("favoriteItems"), Favorites);
	Root->SetBoolField(TEXT("clearInventoryButton"), bClearInventoryButton);
	Root->SetBoolField(TEXT("activityLog"), bActivityLog);
	Root->SetBoolField(TEXT("activityLogBuild"), bActivityLogBuild);
	Root->SetNumberField(TEXT("activityLogMax"), ActivityLogMax);
	TArray<TSharedPtr<FJsonValue>> FavToggleValues;
	for (const FString& Key : FavoriteToggles) FavToggleValues.Add(MakeShared<FJsonValueString>(Key));
	Root->SetArrayField(TEXT("favoriteToggles"), FavToggleValues);
	{
		TSharedRef<FJsonObject> Usage = MakeShared<FJsonObject>();
		for (const TPair<FString, float>& Pair : ToggleUsage) Usage->SetNumberField(Pair.Key, FMath::RoundToDouble(Pair.Value * 100.0) / 100.0);
		Root->SetObjectField(TEXT("toggleUsage"), Usage);
	}
	Root->SetBoolField(TEXT("toggleBarVisible"), bToggleBarVisible);
	Root->SetBoolField(TEXT("toggleBarLocked"), bToggleBarLocked);
	Root->SetBoolField(TEXT("toggleBarVertical"), bToggleBarVertical);
	Root->SetNumberField(TEXT("toggleBarX"), ToggleBarPos.X);
	Root->SetNumberField(TEXT("toggleBarY"), ToggleBarPos.Y);
	Root->SetNumberField(TEXT("toggleBarWidth"), ToggleBarWidth);
	Root->SetNumberField(TEXT("toggleBarHeight"), ToggleBarHeight);
	Root->SetNumberField(TEXT("toggleBarMax"), ToggleBarMax);
	Root->SetNumberField(TEXT("toggleBarSource"), ToggleBarSource);
	Root->SetBoolField(TEXT("favBarVisible"), bFavBarVisible);
	Root->SetBoolField(TEXT("favBarLocked"), bFavBarLocked);
	Root->SetBoolField(TEXT("favBarVertical"), bFavBarVertical);
	Root->SetNumberField(TEXT("favBarX"), FavBarPos.X);
	Root->SetNumberField(TEXT("favBarY"), FavBarPos.Y);
	Root->SetBoolField(TEXT("flyBarVisible"), bFlyBarVisible);
	Root->SetBoolField(TEXT("flyBarLocked"), bFlyBarLocked);
	Root->SetBoolField(TEXT("flyBarVertical"), bFlyBarVertical);
	Root->SetNumberField(TEXT("flyBarX"), FlyBarPos.X);
	Root->SetNumberField(TEXT("flyBarY"), FlyBarPos.Y);
	Root->SetBoolField(TEXT("tpBarVisible"), bTpBarVisible);
	Root->SetBoolField(TEXT("tpBarLocked"), bTpBarLocked);
	Root->SetBoolField(TEXT("tpBarVertical"), bTpBarVertical);
	Root->SetNumberField(TEXT("favBarWidth"), FavBarWidth);
	Root->SetNumberField(TEXT("favBarHeight"), FavBarHeight);
	Root->SetNumberField(TEXT("flyBarWidth"), FlyBarWidth);
	Root->SetNumberField(TEXT("flyBarHeight"), FlyBarHeight);
	Root->SetNumberField(TEXT("tpBarWidth"), TpBarWidth);
	Root->SetNumberField(TEXT("tpBarHeight"), TpBarHeight);
	Root->SetNumberField(TEXT("tpBarX"), TpBarPos.X);
	Root->SetNumberField(TEXT("tpBarY"), TpBarPos.Y);
	Root->SetNumberField(TEXT("giveAmount"), GiveAmount);
	return Root;
}

void FPTSettings::ResetIrisMoments()
{
	const FPTSettings Defaults;
	IrisTipMinutes = Defaults.IrisTipMinutes;
	IrisWalkMinutes = Defaults.IrisWalkMinutes;
	IrisSceneGapMinutes = Defaults.IrisSceneGapMinutes;
	IrisAwayMinutes = Defaults.IrisAwayMinutes;
	IrisLongSessionHours = Defaults.IrisLongSessionHours;
	IrisTripChance = Defaults.IrisTripChance;
	IrisDoorChance = Defaults.IrisDoorChance;
	bIrisJoy = Defaults.bIrisJoy;
	bIrisLateNight = Defaults.bIrisLateNight;
	bIrisFallTrip = Defaults.bIrisFallTrip;
	bIrisBigMoments = Defaults.bIrisBigMoments;
	bIrisDeaths = Defaults.bIrisDeaths;
}
