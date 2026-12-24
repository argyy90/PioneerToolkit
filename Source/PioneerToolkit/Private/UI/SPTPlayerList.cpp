#include "UI/SPTPlayerList.h"
#include "UI/PTTheme.h"

#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SCanvas.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/Pawn.h"

#include "FGPlayerState.h"

#include "PTLog.h"
#include "PTPlayerList.h"
#include "PTSubsystem.h"
#include "UI/PTStyle.h"

#define LOCTEXT_NAMESPACE "PioneerToolkit"

using namespace PTStyle;

namespace
{
	constexpr double PlayerListRequestSeconds = 2.0;
	constexpr double PlayerListRefreshSeconds = 1.0;
	constexpr float PlayerRowHeight = 34.f;
	// column widths (header and rows)
	constexpr float ColState = 110.f;
	constexpr float ColHealth = 96.f;
	constexpr float ColDistance = 84.f;
	constexpr float ColPing = 64.f;
	constexpr float ColOnline = 76.f;
	constexpr float ColButton = 72.f;

	/** 2h 14m / 14m */
	FText PlayerListDuration(int32 Seconds)
	{
		Seconds = FMath::Max(0, Seconds);
		const int32 Hours = Seconds / 3600;
		const int32 Minutes = (Seconds / 60) % 60;
		return Hours > 0
			? FText::Format(LOCTEXT("PlayerListHoursMinutes", "{0}h {1}m"), FText::AsNumber(Hours), FText::AsNumber(Minutes))
			: FText::Format(LOCTEXT("PlayerListMinutes", "{0}m"), FText::AsNumber(Minutes));
	}

	/** 850 m / 12.4 km */
	FText PlayerListDistance(double Meters)
	{
		if (Meters < 1000.0) return FText::Format(LOCTEXT("PlayerListMeters", "{0} m"), FText::AsNumber(FMath::FloorToInt(Meters)));
		FNumberFormattingOptions Options;
		Options.MinimumFractionalDigits = 1;
		Options.MaximumFractionalDigits = 1;
		return FText::Format(LOCTEXT("PlayerListKilometers", "{0} km"), FText::AsNumber(Meters / 1000.0, &Options));
	}

	FText Dash()
	{
		return FText::FromString(TEXT("-"));
	}
}

void SPTPlayerList::Construct(const FArguments& InArgs)
{
	Subsystem = InArgs._Subsystem;
	SetVisibility(EVisibility::Collapsed);
	Rows.Reserve(PTPlayerList::MaxRows);

	TSharedRef<SVerticalBox> RowBox = SNew(SVerticalBox);
	for (int32 i = 0; i < PTPlayerList::MaxRows; ++i)
	{
		RowBox->AddSlot().AutoHeight()[MakeRow(i)];
	}

	TSharedRef<SWidget> Window =
		SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(WindowOutline)).Padding(1.f)
		.OnMouseButtonDown_Lambda([](const FGeometry&, const FPointerEvent&) { return FReply::Handled(); })
		[
			SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(ContentBg)).Padding(0.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[MakeTopLine()]
				// title line (drag to move): name, number of players, close
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(FLinearColor::Transparent)).Padding(FMargin(16.f, 10.f, 12.f, 6.f))
					.Cursor(EMouseCursor::GrabHand)
					.OnMouseButtonDown_Lambda([this](const FGeometry&, const FPointerEvent& MouseEvent) { return StartDrag(MouseEvent); })
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
						[
							SNew(STextBlock).Font(Font(14, true)).ColorAndOpacity(FSlateColor(TextTitle)).Text(LOCTEXT("PlayerListTitle", "Players"))
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 14.f, 0.f)
						[
							SNew(STextBlock).Font(Font(14, true))
							.ColorAndOpacity_Lambda([this]() { return FSlateColor(Accent()); })
							.Text_Lambda([this]() { return FText::AsNumber(Rows.Num() + HiddenPlayers); })
						]
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
						[
							SNew(STextBlock).Font(Font(FontSize::Small)).ColorAndOpacity(FSlateColor(Warning)).AutoWrapText(true)
							.Text_Lambda([this]()
							{
								return bNoServerMod ? LOCTEXT("PlayerListNoServerMod", "The server does not have Pioneer Toolkit: only names, ping and colors") : FText::GetEmpty();
							})
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							MakeCloseButton([this]() { if (APTSubsystem* S = Subsystem.Get()) S->ClosePlayerList(); else Close(); }, LOCTEXT("AltClose", "Close"), FontSize::Title)
						]
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(16.f, 2.f, 16.f, Spacing::Block)[MakeHeaderLine()]
				+ SVerticalBox::Slot().FillHeight(1.f).Padding(16.f, 0.f, 16.f, 0.f)
				[
					SNew(SScrollBox)
					+ SScrollBox::Slot()
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()[RowBox]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, Spacing::Block, 0.f, 0.f)
						[
							SNew(STextBlock).Font(Font(FontSize::Small)).ColorAndOpacity(FSlateColor(TextMuted))
							.Visibility_Lambda([this]() { return Rows.Num() <= 1 || HiddenPlayers > 0 ? EVisibility::Visible : EVisibility::Collapsed; })
							.Text_Lambda([this]()
							{
								if (HiddenPlayers > 0) return FText::Format(LOCTEXT("PlayerListMore", "... and {0} more"), FText::AsNumber(HiddenPlayers));
								return LOCTEXT("TpNoPlayers", "No other players in this game.");
							})
						]
					]
				]
				// how the last "Go to" / "Bring" went (the same line as in the Players panel of the Teleport page)
				+ SVerticalBox::Slot().AutoHeight().Padding(16.f, Spacing::Block, 16.f, 12.f)
				[
					SNew(STextBlock).Font(Font(FontSize::Small)).ColorAndOpacity(FSlateColor(TextMuted)).AutoWrapText(true)
					.Text_Lambda([this]() { const APTSubsystem* S = Subsystem.Get(); return S ? S->GetPlayerTpStatus() : FText::GetEmpty(); })
				]
			]
		];

	ChildSlot
	[
		SNew(SCanvas)
		.Visibility(EVisibility::SelfHitTestInvisible)
		+ SCanvas::Slot()
		.Position(TAttribute<FVector2D>::CreateLambda([this]() { return AreaPos; }))
		.Size(TAttribute<FVector2D>::CreateLambda([this]() { return AreaSize; }))
		[
			Window
		]
	];
}

FLinearColor SPTPlayerList::Accent() const
{
	const APTSubsystem* S = Subsystem.Get();
	return PTTheme::Readable(S ? S->GetSettings().Accent : DefaultAccent);
}

TSharedRef<SWidget> SPTPlayerList::MakeHeaderLine()
{
	const auto Label = [](const FText& Text, EHorizontalAlignment Align)
	{
		return SNew(STextBlock).Font(Font(FontSize::Small, true)).ColorAndOpacity(FSlateColor(TextMuted)).Text(Text)
			.Justification(Align == HAlign_Right ? ETextJustify::Right : ETextJustify::Left);
	};
	return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(FLinearColor::Transparent)).Padding(FMargin(8.f, 0.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(20.f, 0.f, 8.f, 0.f)[Label(LOCTEXT("PlayerListColName", "Name"), HAlign_Left)]
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(ColState)[Label(LOCTEXT("PlayerListColState", "State"), HAlign_Left)]]
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(ColHealth)[Label(LOCTEXT("PlayerListColHealth", "Health"), HAlign_Left)]]
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(ColDistance)[Label(LOCTEXT("PlayerListColDistance", "Distance"), HAlign_Right)]]
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(ColPing)[Label(LOCTEXT("PlayerListColPing", "Ping"), HAlign_Right)]]
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(ColOnline)[Label(LOCTEXT("PlayerListColOnline", "Online"), HAlign_Right)]]
			+ SHorizontalBox::Slot().AutoWidth().Padding(12.f, 0.f, 0.f, 0.f)[SNew(SBox).WidthOverride(ColButton * 2.f + 6.f)]
		];
}

TSharedRef<SWidget> SPTPlayerList::MakeRowButton(int32 Index, bool bBring)
{
	const FText Label = bBring ? LOCTEXT("TpPlayerBring", "Bring") : LOCTEXT("TpPlayerGo", "Go to");
	const FText Tip = bBring ? LOCTEXT("TpPlayerBringTip", "Ask this player to come to you (they accept or decline with a key)")
		: LOCTEXT("TpPlayerGoTip", "Teleport next to this player");
	return SNew(SBox).WidthOverride(ColButton).HeightOverride(24.f)
		.Visibility_Lambda([this, Index]() { return Rows.IsValidIndex(Index) && !Rows[Index].bMe ? EVisibility::Visible : EVisibility::Hidden; })
		[
			SNew(SButton)
			.ButtonStyle(&DarkButton())
			.IsFocusable(false)
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			.ContentPadding(FMargin(4.f, 0.f))
			.ToolTipText(Tip)
			.OnClicked_Lambda([this, Index, bBring]()
			{
				APTSubsystem* S = Subsystem.Get();
				APlayerState* Target = Rows.IsValidIndex(Index) ? Rows[Index].Player.Get() : nullptr;
				if (S && Target)
				{
					// result: status line under the list + toast
					if (bBring) S->BringPlayer(Target);
					else S->TeleportToPlayer(Target);
				}
				return FReply::Handled();
			})
			[
				SNew(STextBlock).Font(Font(FontSize::Small, true)).ColorAndOpacity(FSlateColor(TextNormal)).Text(Label).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
			]
		];
}

TSharedRef<SWidget> SPTPlayerList::MakeRow(int32 i)
{
	const auto RowOf = [this](int32 Index) -> const FRow* { return Rows.IsValidIndex(Index) ? &Rows[Index] : nullptr; };
	return SNew(SBox).HeightOverride(PlayerRowHeight)
		.Visibility_Lambda([this, i]() { return Rows.IsValidIndex(i) ? EVisibility::Visible : EVisibility::Collapsed; })
		[
			SNew(SBorder).BorderImage(RowBox()).Padding(FMargin(8.f, 0.f))
			.BorderBackgroundColor(FSlateColor(i % 2 == 0 ? ControlBg : FLinearColor::Transparent))
			[
				SNew(SHorizontalBox)
				// the player's color (their ping color on the map)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
				[
					SNew(SBox).WidthOverride(10.f).HeightOverride(10.f)
					[
						SNew(SBorder).BorderImage(White())
						.BorderBackgroundColor_Lambda([RowOf, i]() { const FRow* R = RowOf(i); return FSlateColor(R ? R->Color : FLinearColor::Transparent); })
					]
				]
				// name + Host / Admin
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(STextBlock).Font(Font(FontSize::Body, true)).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
						.ColorAndOpacity_Lambda([this, RowOf, i]() { const FRow* R = RowOf(i); return FSlateColor(R && R->bMe ? Accent() : TextTitle); })
						.Text_Lambda([RowOf, i]() { const FRow* R = RowOf(i); return R ? R->Name : FText::GetEmpty(); })
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
					[
						SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(GroupOutline)).Padding(FMargin(5.f, 1.f))
						.Visibility_Lambda([RowOf, i]() { const FRow* R = RowOf(i); return R && !R->Badge.IsEmpty() ? EVisibility::Visible : EVisibility::Collapsed; })
						[
							SNew(STextBlock).Font(Font(FontSize::Tiny, true)).ColorAndOpacity(FSlateColor(FicsitOrange))
							.Text_Lambda([RowOf, i]() { const FRow* R = RowOf(i); return R ? R->Badge : FText::GetEmpty(); })
						]
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SBox).WidthOverride(ColState)
					[
						SNew(STextBlock).Font(Font(FontSize::Small)).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
						.ColorAndOpacity_Lambda([RowOf, i]() { const FRow* R = RowOf(i); return FSlateColor(R ? R->StateColor : TextNormal); })
						.Text_Lambda([RowOf, i]() { const FRow* R = RowOf(i); return R ? R->State : FText::GetEmpty(); })
					]
				]
				// health bar (empty frame = not known)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SBox).WidthOverride(ColHealth)
					.ToolTipText_Lambda([RowOf, i]()
					{
						const FRow* R = RowOf(i);
						return R && R->HealthPct >= 0 ? FText::Format(LOCTEXT("PlayerListHealthTip", "{0} % health"), FText::AsNumber(R->HealthPct)) : FText::GetEmpty();
					})
					[
						SNew(SBox).WidthOverride(80.f).HeightOverride(8.f).HAlign(HAlign_Left)
						[
							SNew(SOverlay)
							+ SOverlay::Slot()
							[
								SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(GroupOutline))
							]
							+ SOverlay::Slot().HAlign(HAlign_Left)
							[
								SNew(SBox).HeightOverride(8.f)
								.WidthOverride_Lambda([RowOf, i]() { const FRow* R = RowOf(i); return R && R->HealthPct > 0 ? FOptionalSize(0.8f * R->HealthPct) : FOptionalSize(0.f); })
								[
									SNew(SBorder).BorderImage(White())
									.BorderBackgroundColor_Lambda([RowOf, i]()
									{
										const FRow* R = RowOf(i);
										const int32 Pct = R ? R->HealthPct : 0;
										return FSlateColor(Pct > 60 ? Good : (Pct > 25 ? Warning : Danger));
									})
								]
							]
						]
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SBox).WidthOverride(ColDistance)
					[
						SNew(STextBlock).Font(Font(FontSize::Small)).ColorAndOpacity(FSlateColor(TextNormal)).Justification(ETextJustify::Right)
						.Text_Lambda([RowOf, i]() { const FRow* R = RowOf(i); return R ? R->Distance : FText::GetEmpty(); })
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SBox).WidthOverride(ColPing)
					[
						SNew(STextBlock).Font(Font(FontSize::Small, true)).Justification(ETextJustify::Right)
						.ColorAndOpacity_Lambda([RowOf, i]() { const FRow* R = RowOf(i); return FSlateColor(R ? R->PingColor : TextNormal); })
						.Text_Lambda([RowOf, i]() { const FRow* R = RowOf(i); return R ? R->Ping : FText::GetEmpty(); })
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SBox).WidthOverride(ColOnline)
					[
						SNew(STextBlock).Font(Font(FontSize::Small)).ColorAndOpacity(FSlateColor(TextNormal)).Justification(ETextJustify::Right)
						.Text_Lambda([RowOf, i]() { const FRow* R = RowOf(i); return R ? R->Online : FText::GetEmpty(); })
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12.f, 0.f, 6.f, 0.f)[MakeRowButton(i, false)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[MakeRowButton(i, true)]
			]
		];
}

void SPTPlayerList::Refresh()
{
	Rows.Reset();
	HiddenPlayers = 0;
	APTSubsystem* S = Subsystem.Get();
	const UWorld* World = S ? S->GetWorld() : nullptr;
	const AGameStateBase* GS = World ? World->GetGameState() : nullptr;
	if (!GS) return;
	const APlayerController* PC = S->GetLocalPlayerController();
	const APlayerState* Mine = PC ? PC->PlayerState.Get() : nullptr;
	const APawn* MyPawn = PC ? PC->GetPawn() : nullptr;
	const TArray<FPTPlayerListEntry>& Entries = PTPlayerList::GetLatest();

	// you first, then the others in the game's order. A joined client can have player states that are no player
	// (no name, not in the server's list, seen in the 2-window test): with an answer of the server only its players count
	const bool bServerList = Entries.Num() > 0;
	TArray<APlayerState*> Players;
	for (APlayerState* PS : GS->PlayerArray)
	{
		if (!PS || PS->IsInactive() || PS->IsOnlyASpectator()) continue;
		if (PS != Mine && PS->GetPlayerName().IsEmpty()) continue;
		if (bServerList && PS != Mine && !Entries.ContainsByPredicate([PS](const FPTPlayerListEntry& E) { return E.Player == PS; })) continue;
		if (PS == Mine) Players.Insert(PS, 0);
		else Players.Add(PS);
	}
	FVector MyLocation = MyPawn ? MyPawn->GetActorLocation() : FVector::ZeroVector;
	bool bHaveMyLocation = MyPawn != nullptr;

	for (APlayerState* PS : Players)
	{
		if (Rows.Num() >= PTPlayerList::MaxRows) { ++HiddenPlayers; continue; }
		const FPTPlayerListEntry* Entry = Entries.FindByPredicate([PS](const FPTPlayerListEntry& E) { return E.Player == PS; });
		const AFGPlayerState* FGPS = Cast<AFGPlayerState>(PS);
		FRow& Row = Rows.AddDefaulted_GetRef();
		Row.Player = PS;
		Row.bMe = PS == Mine;
		Row.Color = FGPS ? FGPS->GetSlotData().PingColor : TextNormal;
		Row.Color.A = 1.f;
		Row.Name = Row.bMe ? FText::Format(LOCTEXT("PlayerListYou", "{0} (you)"), FText::FromString(PS->GetPlayerName())) : FText::FromString(PS->GetPlayerName());
		if (Entry && Entry->bHost) Row.Badge = LOCTEXT("PlayerListHost", "Host");
		else if (FGPS && FGPS->IsServerAdmin()) Row.Badge = LOCTEXT("PlayerListAdmin", "Admin");

		// state and health: only from the server
		Row.StateColor = TextNormal;
		if (!Entry)
		{
			Row.State = Dash();
			Row.StateColor = TextDim;
		}
		else
		{
			switch ((EPTPlayerListState)Entry->State)
			{
			case EPTPlayerListState::Dead: Row.State = LOCTEXT("PlayerListStateDead", "Dead"); Row.StateColor = Danger; break;
			case EPTPlayerListState::Vehicle: Row.State = LOCTEXT("PlayerListStateVehicle", "In a vehicle"); break;
			case EPTPlayerListState::Hypertube: Row.State = LOCTEXT("PlayerListStateHypertube", "In a hypertube"); break;
			case EPTPlayerListState::Flying: Row.State = LOCTEXT("PlayerListStateFlying", "Flying"); break;
			case EPTPlayerListState::Away: Row.State = LOCTEXT("PlayerListStateAway", "Respawning"); Row.StateColor = TextDim; break;
			default: Row.State = LOCTEXT("PlayerListStateOk", "Playing"); Row.StateColor = Good; break;
			}
			Row.HealthPct = Entry->State == (uint8)EPTPlayerListState::Away ? -1 : Entry->HealthPct;
		}

		// distance from you (your own location from your pawn, theirs from the server)
		if (Row.bMe) Row.Distance = Dash();
		else if (Entry && Entry->bHasLocation && bHaveMyLocation) Row.Distance = PlayerListDistance(FVector::Dist(MyLocation, FVector(Entry->Location)) / 100.0);
		else Row.Distance = Dash();

		// ping: the game keeps it on every player state (the host has none)
		const float PingMs = PS->GetPingInMilliseconds();
		if ((Entry && Entry->bHost) || PingMs <= 0.f)
		{
			Row.Ping = Dash();
			Row.PingColor = TextDim;
		}
		else
		{
			const int32 Ms = FMath::RoundToInt(PingMs);
			Row.Ping = FText::Format(LOCTEXT("PlayerListPingMs", "{0} ms"), FText::AsNumber(Ms));
			Row.PingColor = Ms < 80 ? Good : (Ms < 160 ? Warning : Danger);
		}

		Row.Online = Entry && Entry->OnlineSeconds >= 0 ? PlayerListDuration(Entry->OnlineSeconds) : Dash();
	}
}

void SPTPlayerList::Open()
{
	bOpen = true;
	NextRequest = 0.0;
	NextRefresh = 0.0;
	SeenRevision = -1;
	bNoServerMod = false;
	Refresh();
	SetVisibility(EVisibility::SelfHitTestInvisible); // only the window takes clicks
	UE_LOG(LogPioneerToolkit, Display, TEXT("Player list: opened"));
}

void SPTPlayerList::Close()
{
	if (!bOpen) return;
	bOpen = false;
	bDragging = false;
	SetVisibility(EVisibility::Collapsed);
	Rows.Reset();
	HiddenPlayers = 0;
}

bool SPTPlayerList::OwnsInput() const
{
	if (!bOpen || !FSlateApplication::IsInitialized()) return false;
	if (HasAnyUserFocusOrFocusedDescendants()) return true;
	const TSharedPtr<FSlateUser> User = FSlateApplication::Get().GetCursorUser();
	int32 Guard = 0;
	for (TSharedPtr<SWidget> W = User.IsValid() ? User->GetCursorCaptor() : nullptr; W.IsValid() && Guard++ < 64; W = W->GetParentWidget())
	{
		if (W.Get() == this) return true;
	}
	return false;
}

FReply SPTPlayerList::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	APTSubsystem* S = Subsystem.Get();
	const FKey Key = InKeyEvent.GetKey();
	if (S && !InKeyEvent.IsRepeat() && (Key == EKeys::Escape || S->IsBindingFor(PTBind::Menu, FPTKeyCombo(Key, InKeyEvent.GetModifierKeys()))))
	{
		S->RequestCloseMenu(); // the window closes with the menu
	}
	return FReply::Handled();
}

FReply SPTPlayerList::StartDrag(const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Handled();
	bDragging = true;
	DragStartCursor = FVector2D(MouseEvent.GetScreenSpacePosition());
	DragStartPos = AreaPos;
	return FReply::Handled();
}

void SPTPlayerList::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	if (!bOpen) return;
	APTSubsystem* S = Subsystem.Get();
	if (!S || !S->IsMenuOpen()) { if (S) S->ClosePlayerList(); else Close(); return; } // closes with the toolkit menu

	// server numbers every 2 s (host: built now; joined client: the answer comes later), the rows every second
	// (ping, your own position) and when an answer arrived
	const double Now = FPlatformTime::Seconds();
	if (Now >= NextRequest)
	{
		NextRequest = Now + PlayerListRequestSeconds;
		bNoServerMod = !S->RequestPlayerList();
	}
	if (Now >= NextRefresh || PTPlayerList::GetRevision() != SeenRevision)
	{
		NextRefresh = Now + PlayerListRefreshSeconds;
		SeenRevision = PTPlayerList::GetRevision();
		Refresh();
	}

	// height follows the number of rows; centered until the player moves it by its title line
	const FVector2D Screen = AllottedGeometry.GetLocalSize();
	const int32 NumRows = FMath::Max(1, Rows.Num());
	const float Wanted = 150.f + NumRows * PlayerRowHeight + (Rows.Num() <= 1 || HiddenPlayers > 0 ? 24.f : 0.f);
	AreaSize = FVector2D(FMath::Min(940.f, Screen.X * 0.95f), FMath::Min(Wanted, Screen.Y * 0.9f));
	if (bDragging && FSlateApplication::IsInitialized())
	{
		FSlateApplication& App = FSlateApplication::Get();
		if (!App.GetPressedMouseButtons().Contains(EKeys::LeftMouseButton)) bDragging = false;
		else
		{
			const float Scale = FMath::Max(AllottedGeometry.Scale, 0.01f);
			AreaPos = DragStartPos + (FVector2D(App.GetCursorPos()) - DragStartCursor) / Scale;
			bPlaced = true;
		}
	}
	if (!bPlaced) AreaPos = FVector2D(FMath::RoundToFloat((Screen.X - AreaSize.X) * 0.5f), FMath::RoundToFloat((Screen.Y - AreaSize.Y) * 0.5f));
	AreaPos.X = FMath::Clamp(AreaPos.X, 80.f - AreaSize.X, FMath::Max(0.f, Screen.X - 80.f));
	AreaPos.Y = FMath::Clamp(AreaPos.Y, 0.f, FMath::Max(0.f, Screen.Y - 60.f));
}

#undef LOCTEXT_NAMESPACE
