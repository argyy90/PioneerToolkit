#pragma once

#include "CoreMinimal.h"
#include "PTWorldSettings.generated.h"

struct FPTSettings;

/**
 * Multiplayer: the toolkit settings that change the world for everyone (factory, build limits, vehicles).
 * The host's values travel to the clients in APTServerState. A joined client shows and uses the server's values,
 * while its own values stay in its PioneerToolkit.json (FPTSettings::OwnWorldValues).
 */
USTRUCT()
struct PIONEERTOOLKIT_API FPTWorldSettings
{
	GENERATED_BODY()

	UPROPERTY() bool bSinkEverything = false;
	UPROPERTY() bool bTrashEverything = false;
	UPROPERTY() bool bBeltLengthUnlimited = false;
	UPROPERTY() uint8 LengthTypes = 0x3F; // bit per kind, like FPTSettings::bLengthType
	UPROPERTY() bool bStubbyLifts = false;
	UPROPERTY() bool bDepotUploadFast = false;
	UPROPERTY() int32 DepotUploadTier = 6;
	UPROPERTY() uint8 VehicleFlags = 0; // bit 0..3: vehicle curve, vehicle slope, train curve, train slope
	UPROPERTY() int8 AllNodesPurity = -1; // all nodes impure / normal / pure: -1 off, else the purity
	UPROPERTY() bool bNodeUpgradeEnabled = true;
	UPROPERTY() bool bInfButtons = true; // fill / trash buttons
	UPROPERTY() bool bUnlockButtons = true; // unlock buttons in the MAM and the HUB
	UPROPERTY() bool bTrainStationsRun = false; // freight platforms do not stop while a train is loaded

	static FPTWorldSettings From(const FPTSettings& Settings);
	void To(FPTSettings& Settings) const;
	bool operator==(const FPTWorldSettings& O) const
	{
		return bSinkEverything == O.bSinkEverything && bTrashEverything == O.bTrashEverything && bBeltLengthUnlimited == O.bBeltLengthUnlimited
			&& LengthTypes == O.LengthTypes && bStubbyLifts == O.bStubbyLifts && bDepotUploadFast == O.bDepotUploadFast
			&& DepotUploadTier == O.DepotUploadTier && VehicleFlags == O.VehicleFlags && AllNodesPurity == O.AllNodesPurity
			&& bNodeUpgradeEnabled == O.bNodeUpgradeEnabled && bInfButtons == O.bInfButtons
			&& bUnlockButtons == O.bUnlockButtons && bTrainStationsRun == O.bTrainStationsRun;
	}
	bool operator!=(const FPTWorldSettings& O) const { return !(*this == O); }
};
