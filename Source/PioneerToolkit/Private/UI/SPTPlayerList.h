#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class APTSubsystem;
class APlayerState;

/**
 * "Players" (2.0.1, multiplayer): own window above the menu, opened by the "Players" button in the menu's title line.
 * The menu stays visible and keeps the keyboard; the window closes with the menu or its X and can be moved by its title.
 * One row per player (you first): color, name (Host / Admin), state, health, distance, ping, online time, "Go to" / "Bring".
 * Names, colors, ping and admin come from the player states (every client has them); location, health, state and online
 * time come from the server (PTPlayerList, asked every 2 s while the window is open).
 * The rows are built once (PTPlayerList::MaxRows) and only read their line from Rows.
 */
class SPTPlayerList : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPTPlayerList) {}
		SLATE_ARGUMENT(APTSubsystem*, Subsystem)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	/** keys that reach the window (its scroll box can take the focus): Esc / menu key close the menu like in the menu */
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

	void Open();
	void Close();
	bool IsOpen() const { return bOpen; }
	/** mouse capture is in this window (a button held): the menu must not take its input back */
	bool OwnsInput() const;

private:
	struct FRow
	{
		TWeakObjectPtr<APlayerState> Player;
		bool bMe = false;
		FLinearColor Color = FLinearColor::White;
		FText Name;
		FText Badge;
		FText State;
		FLinearColor StateColor = FLinearColor::White;
		/** -1 = not known */
		int32 HealthPct = -1;
		FText Distance;
		FText Ping;
		FLinearColor PingColor = FLinearColor::White;
		FText Online;
	};

	void Refresh();
	TSharedRef<SWidget> MakeRow(int32 Index);
	TSharedRef<SWidget> MakeHeaderLine();
	TSharedRef<SWidget> MakeRowButton(int32 Index, bool bBring);
	FLinearColor Accent() const;
	FReply StartDrag(const FPointerEvent& MouseEvent);

	TWeakObjectPtr<APTSubsystem> Subsystem;
	bool bOpen = false;
	/** joined client and the server does not have the toolkit */
	bool bNoServerMod = false;
	/** more players than rows */
	int32 HiddenPlayers = 0;
	TArray<FRow> Rows;
	double NextRequest = 0.0;
	double NextRefresh = 0.0;
	int32 SeenRevision = -1;

	FVector2D AreaPos = FVector2D::ZeroVector;
	FVector2D AreaSize = FVector2D(900.f, 300.f);
	bool bPlaced = false;
	bool bDragging = false;
	FVector2D DragStartCursor = FVector2D::ZeroVector;
	FVector2D DragStartPos = FVector2D::ZeroVector;
};
