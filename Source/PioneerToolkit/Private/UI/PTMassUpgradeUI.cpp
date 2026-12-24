#include "PTMassUpgradeUI.h"
#include "UI/PTTheme.h"

#include "Blueprint/WidgetTree.h"
#include "Buildables/FGBuildable.h"
#include "Components/NativeWidgetHost.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "FGCharacterPlayer.h"
#include "FGPlayerController.h"
#include "FGRecipe.h"
#include "Resources/FGItemDescriptor.h"
#include "UI/FGGameUI.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#include "PTLog.h"
#include "PTSubsystem.h"
#include "PTRemoteCallObject.h"
#include "EngineUtils.h"
#include "UI/PTStyle.h"

#define LOCTEXT_NAMESPACE "PTMassUpgrade"

using namespace PTStyle;

namespace
{
	TWeakObjectPtr<UPTMassUpgradeWindow> MwOpenWindow;
	/** where the window was dragged to (kept for the session) */
	FVector2D MwWindowOffset = FVector2D::ZeroVector;
	const FLinearColor MwBad = Hex(237, 91, 76); // = PTStyle::Danger (copied: no static init across files)
	const FLinearColor MwGood = Hex(116, 214, 118); // = PTStyle::Good

	TSharedRef<SWidget> MwCard(const FText& Title, TSharedRef<SWidget> Content)
	{
		return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(Fixed::GroupOutline)).Padding(1.f)
		[
			SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(Fixed::GroupBg)).Padding(FMargin(14.f, 8.f, 14.f, 12.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
				[
					SNew(STextBlock).Text(Title).Font(Font(10, true)).ColorAndOpacity(FSlateColor(Fixed::TextTitle))
				]
				+ SVerticalBox::Slot().AutoHeight()[Content]
			]
		];
	}

	const FButtonStyle& MwButtonStyle()
	{
		static const FButtonStyle Style = FButtonStyle(Fixed::DarkButton()).SetNormalPadding(FMargin(12.f, 5.f)).SetPressedPadding(FMargin(12.f, 6.f, 12.f, 4.f));
		return Style;
	}

	/** button with an outline that lights up in the accent color when selected */
	TSharedRef<SWidget> MwChoice(const FText& Label, TFunction<bool()> IsOn, TFunction<FLinearColor()> AccentColor, TFunction<void()> OnClick)
	{
		return SNew(SBorder).BorderImage(White()).Padding(1.f)
			.BorderBackgroundColor_Lambda([IsOn, AccentColor]() { return FSlateColor(IsOn() ? AccentColor() : Fixed::ControlOutline); })
			[
				SNew(SButton).ButtonStyle(&MwButtonStyle())
				.OnClicked_Lambda([OnClick]() { OnClick(); return FReply::Handled(); })
				[
					SNew(STextBlock).Text(Label).Font(Font(9, true))
					.ColorAndOpacity_Lambda([IsOn, AccentColor]() { return FSlateColor(IsOn() ? AccentColor() : Fixed::TextNormal); })
				]
			];
	}
}

UPTMassUpgradeWindow::UPTMassUpgradeWindow(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	mUseKeyboard = true;
	mUseMouse = true;
	mDesiredHorizontalAlignment = HAlign_Center;
	mDesiredVerticalAlignment = VAlign_Center;
	mDesiredAlignmentSize.SizeRule = ESlateSizeRule::Fill;
	mDesiredAlignmentSize.Value = 1.f;
	mSupportsStacking = false;
	mSupportsCaching = false;
}

UPTMassUpgradeWindow* UPTMassUpgradeWindow::Open(AFGPlayerController* PC, AFGCharacterPlayer* InCharacter, AFGBuildable* Start)
{
	if (!IsValid(PC) || !IsValid(InCharacter) || !IsValid(Start)) return nullptr;
	if (MwOpenWindow.IsValid()) MwOpenWindow->Close();
	UPTMassUpgradeWindow* Window = CreateWidget<UPTMassUpgradeWindow>(PC, UPTMassUpgradeWindow::StaticClass());
	if (!Window) return nullptr;
	Window->Character = InCharacter;
	Window->PlayerController = PC;
	PTMassUpgrade::Scan(Start, true, Window->Scan); // through splitters, mergers and storages by default
	if (UFGGameUI* GameUI = PC->GetGameUI())
	{
		GameUI->PushWidget(Window);
		Window->bPushed = true;
	}
	else
	{
		Window->AddToViewport(100);
	}
	MwOpenWindow = Window;
	UE_LOG(LogPioneerToolkit, Display, TEXT("Mass upgrade window: %s, %d parts in %d groups"), *Start->GetName(), Window->Scan.NumParts, Window->Scan.Groups.Num());
	return Window;
}

bool UPTMassUpgradeWindow::IsAnyOpen()
{
	return MwOpenWindow.IsValid() && !MwOpenWindow->bClosing;
}

void UPTMassUpgradeWindow::Close()
{
	if (bClosing) return;
	bClosing = true;
	bool bRemoved = false;
	if (bPushed && PlayerController.IsValid())
	{
		if (UFGGameUI* GameUI = PlayerController->GetGameUI()) bRemoved = GameUI->PopWidget(this);
	}
	if (!bRemoved) RemoveFromParent();
	if (MwOpenWindow.Get() == this) MwOpenWindow.Reset();
}

void UPTMassUpgradeWindow::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (bDragging && FSlateApplication::IsInitialized())
	{
		FSlateApplication& App = FSlateApplication::Get();
		if (!App.GetPressedMouseButtons().Contains(EKeys::LeftMouseButton)) bDragging = false;
		else MwWindowOffset = DragStartOffset + (FVector2D(App.GetCursorPos()) - DragStartCursor) / FMath::Max(MyGeometry.Scale, 0.01f);
	}
	if (RescanAt > 0.0 && FPlatformTime::Seconds() >= RescanAt) { RescanAt = 0.0; bRescanPending = true; }
	// rebuilt here, never inside the click of a button that is part of what gets rebuilt
	if (bRescanPending) { bRescanPending = false; bRefreshPending = false; Rescan(); }
	else if (bRefreshPending) { bRefreshPending = false; Refresh(); }
}

void UPTMassUpgradeWindow::OnEscapePressed_Implementation()
{
	Close();
}

void UPTMassUpgradeWindow::NativeDestruct()
{
	if (MwOpenWindow.Get() == this) MwOpenWindow.Reset();
	Super::NativeDestruct();
}

TSharedRef<SWidget> UPTMassUpgradeWindow::RebuildWidget()
{
	if (!WidgetTree) WidgetTree = NewObject<UWidgetTree>(this, TEXT("WidgetTree"), RF_Transient);
	if (!WidgetTree->RootWidget)
	{
		Host = WidgetTree->ConstructWidget<UNativeWidgetHost>(UNativeWidgetHost::StaticClass(), TEXT("PTMassWindow"));
		Host->SetContent(BuildWindow());
		WidgetTree->RootWidget = Host;
		Refresh();
	}
	return Super::RebuildWidget();
}

FLinearColor UPTMassUpgradeWindow::Accent() const
{
	const APTSubsystem* S = APTSubsystem::Get(this);
	return PTTheme::OnDark(S ? S->GetSettings().Accent : DefaultAccent);
}

const FSlateBrush* UPTMassUpgradeWindow::ItemBrush(TSubclassOf<UFGItemDescriptor> Item)
{
	UTexture2D* Texture = Item ? UFGItemDescriptor::GetSmallIcon(Item) : nullptr;
	if (Texture) Textures.Add(Texture);
	TSharedPtr<FSlateBrush> Brush = MakeShared<FSlateBrush>();
	Brush->SetResourceObject(Texture);
	Brush->ImageSize = FVector2D(64.f, 64.f);
	Brushes.Add(Brush);
	return Brush.Get();
}

void UPTMassUpgradeWindow::Rescan()
{
	// the clicked part may have been replaced by the upgrade: start from any part that still exists
	AFGBuildable* Start = Scan.Start.Get();
	for (int32 g = 0; !Start && g < Scan.Groups.Num(); ++g)
	{
		for (const TWeakObjectPtr<AFGBuildable>& P : Scan.Groups[g].Parts) if (P.IsValid()) { Start = P.Get(); break; }
	}
	if (!Start && !LastStartLocation.IsZero() && GetWorld())
	{
		// joined client: every part was replaced by the server; find a new one where the first part was
		float Best = 200.f * 200.f;
		for (TActorIterator<AFGBuildable> It(GetWorld()); It; ++It)
		{
			const float Dist = FVector::DistSquared(It->GetActorLocation(), LastStartLocation);
			if (Dist < Best && PTMassUpgrade::IsSupported(*It)) { Best = Dist; Start = *It; }
		}
	}
	if (Start) LastStartLocation = Start->GetActorLocation();
	if (Start) PTMassUpgrade::Scan(Start, Scan.bCross, Scan);
	Refresh();
}

void UPTMassUpgradeWindow::ReceiveResult(const FText& Line, bool bError)
{
	UPTMassUpgradeWindow* Window = MwOpenWindow.Get();
	if (!Window || Window->bClosing) return;
	Window->Status = Line;
	Window->bStatusError = bError;
	Window->bRefreshPending = true;
	Window->RescanAt = FPlatformTime::Seconds() + 0.8;
}

TSharedRef<SWidget> UPTMassUpgradeWindow::MakeCheck(const FText& Label, TFunction<bool()> Get, TFunction<void()> Toggle)
{
	TWeakObjectPtr<UPTMassUpgradeWindow> Self(this);
	return SNew(SButton).ButtonStyle(&FlatButton())
		.OnClicked_Lambda([Toggle]() { Toggle(); return FReply::Handled(); })
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
			[
				SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(Fixed::ControlOutline)).Padding(1.f)
				[
					SNew(SBorder).BorderImage(White()).Padding(0.f)
					.BorderBackgroundColor_Lambda([Self, Get]() { return FSlateColor(Get() && Self.IsValid() ? Self->Accent() : Fixed::ControlBg); })
					[
						SNew(SBox).WidthOverride(12.f).HeightOverride(12.f)
					]
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(STextBlock).Text(Label).Font(Font(10)).ColorAndOpacity(FSlateColor(Fixed::TextNormal))
			]
		];
}

TSharedRef<SWidget> UPTMassUpgradeWindow::MakeGroupCard(int32 Index)
{
	TWeakObjectPtr<UPTMassUpgradeWindow> Self(this);
	const FPTMassGroup& G = Scan.Groups[Index];

	// what is there now: "Conveyor Belt Mk.2 x20, Conveyor Belt Mk.3 x14"
	TMap<FString, int32> Counts;
	TArray<FString> Order;
	for (const TWeakObjectPtr<AFGBuildable>& P : G.Parts)
	{
		if (!P.IsValid()) continue;
		const FString Name = PTMassUpgrade::PartName(P.Get()).ToString();
		if (!Counts.Contains(Name)) Order.Add(Name);
		++Counts.FindOrAdd(Name);
	}
	Order.Sort();
	TArray<FString> Parts;
	for (const FString& Name : Order) Parts.Add(FString::Printf(TEXT("%s ×%d"), *Name, Counts[Name]));

	auto AccentFn = [Self]() { return Self.IsValid() ? Self->Accent() : DefaultAccent; };
	TSharedRef<SWrapBox> Choices = SNew(SWrapBox).PreferredSize(600.f).InnerSlotPadding(FVector2D(6.f, 6.f)); // fixed width: no wrong layout in the first frame
	Choices->AddSlot()
	[
		MwChoice(LOCTEXT("Keep", "Keep"),
			[Self, Index]() { return Self.IsValid() && Self->Scan.Groups.IsValidIndex(Index) && Self->Scan.Groups[Index].Target == INDEX_NONE; },
			AccentFn, [Self, Index]() { if (Self.IsValid() && Self->Scan.Groups.IsValidIndex(Index)) { Self->Scan.Groups[Index].Target = INDEX_NONE; Self->Status = FText::GetEmpty(); Self->bRefreshPending = true; } })
	];
	for (int32 t = 0; t < G.Targets.Num(); ++t)
	{
		Choices->AddSlot()
		[
			MwChoice(PTMassUpgrade::TargetName(G.Targets[t]),
				[Self, Index, t]() { return Self.IsValid() && Self->Scan.Groups.IsValidIndex(Index) && Self->Scan.Groups[Index].Target == t; },
				AccentFn, [Self, Index, t]() { if (Self.IsValid() && Self->Scan.Groups.IsValidIndex(Index)) { Self->Scan.Groups[Index].Target = t; Self->Status = FText::GetEmpty(); Self->bRefreshPending = true; } })
		];
	}

	return MwCard(FText::Format(LOCTEXT("GroupTitle", "{0} ({1})"), G.Label, FText::AsNumber(G.Parts.Num())),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
		[
			MakeCheck(LOCTEXT("Include", "Include"),
				[Self, Index]() { return Self.IsValid() && Self->Scan.Groups.IsValidIndex(Index) && Self->Scan.Groups[Index].bInclude; },
				[Self, Index]() { if (Self.IsValid() && Self->Scan.Groups.IsValidIndex(Index)) { Self->Scan.Groups[Index].bInclude = !Self->Scan.Groups[Index].bInclude; Self->bRefreshPending = true; } })
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
		[
			SNew(STextBlock).Text(FText::FromString(FString::Join(Parts, TEXT(",  ")))).Font(Font(9)).ColorAndOpacity(FSlateColor(Fixed::TextDim)).AutoWrapText(true)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)
		[
			SNew(STextBlock).Text(LOCTEXT("ChangeTo", "Change to")).Font(Font(10)).ColorAndOpacity(FSlateColor(Fixed::TextNormal))
		]
		+ SVerticalBox::Slot().AutoHeight()[Choices]);
}

TSharedRef<SWidget> UPTMassUpgradeWindow::MakeCostCard()
{
	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	AFGCharacterPlayer* Player = Character.Get();
	if (Cost.NumChanges == 0)
	{
		List->AddSlot().AutoHeight()
		[
			SNew(STextBlock).Text(LOCTEXT("PickTier", "Pick a new tier above to see what it costs.")).Font(Font(10)).ColorAndOpacity(FSlateColor(Fixed::TextDim)).AutoWrapText(true)
		];
	}
	else if (Cost.bFree)
	{
		List->AddSlot().AutoHeight()
		[
			SNew(STextBlock).Text(FText::Format(LOCTEXT("FreeChanges", "{0} parts change. No cost is on: free, nothing is given back."), FText::AsNumber(Cost.NumChanges)))
			.Font(Font(10)).ColorAndOpacity(FSlateColor(MwGood)).AutoWrapText(true)
		];
	}
	else
	{
		List->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
		[
			SNew(STextBlock).Text(FText::Format(LOCTEXT("Changes", "{0} parts change. Items are taken from your inventory and the dimensional depot."), FText::AsNumber(Cost.NumChanges)))
			.Font(Font(9)).ColorAndOpacity(FSlateColor(Fixed::TextDim)).AutoWrapText(true)
		];
		TArray<TPair<TSubclassOf<UFGItemDescriptor>, int32>> Lines;
		for (const TPair<TSubclassOf<UFGItemDescriptor>, int32>& P : Cost.Net) Lines.Add(P);
		Lines.Sort([](const TPair<TSubclassOf<UFGItemDescriptor>, int32>& A, const TPair<TSubclassOf<UFGItemDescriptor>, int32>& B) { return A.Value > B.Value; });
		for (const TPair<TSubclassOf<UFGItemDescriptor>, int32>& P : Lines)
		{
			const bool bPay = P.Value > 0;
			const int32 Have = bPay ? PTMassUpgrade::CountItems(Player, P.Key) : 0;
			const bool bMissing = bPay && Have < P.Value;
			const FText Amount = bPay
				? FText::Format(LOCTEXT("HaveNeed", "{0} / {1}"), FText::AsNumber(Have), FText::AsNumber(P.Value))
				: FText::Format(LOCTEXT("Back", "+{0} back"), FText::AsNumber(-P.Value));
			List->AddSlot().AutoHeight().Padding(0.f, 2.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
				[
					SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(bMissing ? MwBad * 0.6f : Fixed::ControlOutline)).Padding(1.f)
					[
						SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(Fixed::ControlBg)).Padding(2.f)
						[
							SNew(SImage).Image(ItemBrush(P.Key)).DesiredSizeOverride(FVector2D(32.f, 32.f))
						]
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text(UFGItemDescriptor::GetItemName(P.Key)).Font(Font(10, true)).ColorAndOpacity(FSlateColor(Fixed::TextTitle))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text(Amount).Font(Font(10, true)).ColorAndOpacity(FSlateColor(bPay ? (bMissing ? MwBad : Fixed::TextNormal) : MwGood))
				]
			];
		}
	}
	return MwCard(LOCTEXT("CostTitle", "Cost and refund"), List);
}

void UPTMassUpgradeWindow::Refresh()
{
	Cost = PTMassUpgrade::ComputeCost(Scan, Character.Get());
	if (!BodyHolder.IsValid()) return;
	// built aside and measured first, then swapped in: no frame with an unmeasured layout (flicker)
	TSharedRef<SVerticalBox> Body = SNew(SVerticalBox);
	Brushes.Reset();
	Textures.Reset();
	TWeakObjectPtr<UPTMassUpgradeWindow> Self(this);

	const FText What = Scan.Network == 0 ? LOCTEXT("NetBelts", "belts, lifts, splitters and mergers")
		: Scan.Network == 1 ? LOCTEXT("NetPipes", "pipes, pumps and valves") : LOCTEXT("NetPower", "power poles");
	Body->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
	[
		SNew(STextBlock).Font(Font(10)).ColorAndOpacity(FSlateColor(Fixed::TextNormal)).AutoWrapText(true)
		.Text(FText::Format(Scan.bLimitReached ? LOCTEXT("SummaryLimit", "{0} connected parts ({1}). Stopped at the limit, click again further along for the rest.") : LOCTEXT("Summary", "{0} connected parts ({1})."),
			FText::AsNumber(Scan.NumParts), What))
	];
	if (Scan.Network != 2)
	{
		Body->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
		[
			MakeCheck(Scan.Network == 0 ? LOCTEXT("CrossBelts", "Continue through splitters, mergers and storages")
				: LOCTEXT("CrossPipes", "Continue through junctions and fluid buffers"),
				[Self]() { return Self.IsValid() && Self->Scan.bCross; },
				[Self]() { if (Self.IsValid()) { Self->Scan.bCross = !Self->Scan.bCross; Self->bRescanPending = true; } })
		];
	}
	if (Scan.Groups.Num() == 0)
	{
		Body->AddSlot().AutoHeight()
		[
			SNew(STextBlock).Text(LOCTEXT("NoGroups", "Nothing here that can change tier.")).Font(Font(10)).ColorAndOpacity(FSlateColor(Fixed::TextDim))
		];
	}
	for (int32 i = 0; i < Scan.Groups.Num(); ++i)
	{
		Body->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)[MakeGroupCard(i)];
	}
	Body->AddSlot().AutoHeight()[MakeCostCard()];
	const float Scale = BodyHolder->GetTickSpaceGeometry().Scale;
	Body->SlatePrepass(Scale > 0.f ? Scale : 1.f);
	BodyHolder->SetContent(Body);
}

TSharedRef<SWidget> UPTMassUpgradeWindow::BuildWindow()
{
	TWeakObjectPtr<UPTMassUpgradeWindow> Self(this);
	auto AccentNow = [Self]() { return Self.IsValid() ? Self->Accent() : DefaultAccent; };
	SAssignNew(BodyHolder, SBox);

	TSharedRef<SWidget> TopLine = MakeTopLine();

	auto Button = [](const FText& Label, TFunction<FLinearColor()> Color, TFunction<void()> OnClick, TAttribute<bool> bOn)
	{
		return SNew(SButton).ButtonStyle(&MwButtonStyle()).IsEnabled(bOn)
			.OnClicked_Lambda([OnClick]() { OnClick(); return FReply::Handled(); })
			[
				SNew(STextBlock).Text(Label).Font(Font(10, true)).ColorAndOpacity_Lambda([Color]() { return FSlateColor(Color()); })
			];
	};

	TSharedRef<SWidget> Buttons = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)
		[
			Button(LOCTEXT("Upgrade", "Upgrade"), AccentNow, [Self]()
			{
				if (!Self.IsValid() || !Self->Character.IsValid()) return;
				if (const APTSubsystem* PT = APTSubsystem::Get(Self.Get()); PT && PT->IsJoinedClient())
				{
					// joined client: the server changes the parts and pays from our inventory, then answers (ReceiveResult)
					UPTRemoteCallObject* Rco = PT->GetServerRco();
					AFGBuildable* Start = Self->Scan.Start.Get();
					for (int32 g = 0; !Start && g < Self->Scan.Groups.Num(); ++g)
					{
						for (const TWeakObjectPtr<AFGBuildable>& P : Self->Scan.Groups[g].Parts) if (P.IsValid()) { Start = P.Get(); break; }
					}
					if (!Rco) { Self->Status = APTSubsystem::NoServerModText(); Self->bStatusError = true; return; }
					if (!Start) { Self->Status = NSLOCTEXT("PioneerToolkit", "T_Not_available", "Not available"); Self->bStatusError = true; return; }
					TArray<FString> Keys;
					TArray<TSubclassOf<UFGRecipe>> Recipes;
					for (const FPTMassGroup& G : Self->Scan.Groups)
					{
						if (!G.bInclude || !G.Targets.IsValidIndex(G.Target)) continue;
						Keys.Add(G.Key);
						Recipes.Add(G.Targets[G.Target]);
					}
					Self->LastStartLocation = Start->GetActorLocation();
					Rco->Server_MassUpgrade(Start, Self->Scan.bCross, Keys, Recipes);
					return;
				}
				bool bError = false;
				Self->Status = PTMassUpgrade::Execute(Self->Scan, Self->Character.Get(), bError);
				Self->bStatusError = bError;
				Self->bRescanPending = true;
			}, TAttribute<bool>::CreateLambda([Self]() { return Self.IsValid() && Self->Cost.NumChanges > 0; }))
		]
		+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)
		[
			Button(LOCTEXT("ToDo", "Add to to-do list"), []() { return Fixed::TextNormal; }, [Self]()
			{
				if (!Self.IsValid()) return;
				PTMassUpgrade::AddToShoppingList(Self->Scan, Self->Character.Get());
				Self->Status = LOCTEXT("Listed", "Added to the to-do list");
				Self->bStatusError = false;
			}, TAttribute<bool>::CreateLambda([Self]() { return Self.IsValid() && Self->Cost.NumChanges > 0 && !Self->Cost.bFree; }))
		]
		+ SHorizontalBox::Slot().FillWidth(1.f)[SNew(SBox)]
		+ SHorizontalBox::Slot().AutoWidth()
		[
			Button(LOCTEXT("Close", "Close"), []() { return Fixed::TextNormal; }, [Self]() { if (Self.IsValid()) Self->Close(); }, true)
		];

	return SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
	[
		SNew(SBox).WidthOverride(700.f).MaxDesiredHeight(860.f)
		.RenderTransform_Lambda([]() { return TOptional<FSlateRenderTransform>(FSlateRenderTransform(MwWindowOffset)); })
		[
			SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(FLinearColor::Black)).Padding(1.f)
			[
				SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(Fixed::WindowBg)).Padding(0.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[TopLine]
					+ SVerticalBox::Slot().AutoHeight()
					[
						// title bar: drag the window by it
						SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(FLinearColor::Transparent)).Padding(FMargin(18.f, 10.f, 8.f, 4.f))
						.Cursor(EMouseCursor::GrabHand)
						.OnMouseButtonDown_Lambda([Self](const FGeometry&, const FPointerEvent& Event)
						{
							if (!Self.IsValid() || Event.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
							Self->bDragging = true;
							Self->DragStartCursor = FVector2D(Event.GetScreenSpacePosition());
							Self->DragStartOffset = MwWindowOffset;
							return FReply::Handled();
						})
						[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
						[
							SNew(STextBlock).Text(LOCTEXT("Title", "Mass upgrade")).Font(Font(12, true)).ColorAndOpacity(FSlateColor(Fixed::TextTitle))
						]
						+ SHorizontalBox::Slot().AutoWidth()
						[
							SNew(SBox).MinDesiredWidth(22.f).HeightOverride(22.f).VAlign(VAlign_Center)
							[
								Fixed::MakeCloseButton([Self]() { if (Self.IsValid()) Self->Close(); }, NSLOCTEXT("PioneerToolkit", "ResFilterClose", "Close"), FontSize::Title)
							]
						]
						]
					]
					+ SVerticalBox::Slot().FillHeight(1.f)
					[
						SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(Fixed::ContentBg)).Padding(FMargin(18.f, 14.f, 18.f, 16.f))
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().FillHeight(1.f)
							[
								SNew(SScrollBox)
								+ SScrollBox::Slot()[BodyHolder.ToSharedRef()]
							]
							+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f)
							[
								SNew(STextBlock).Font(Font(10, true)).AutoWrapText(true)
								.Text_Lambda([Self]() { return Self.IsValid() ? Self->Status : FText::GetEmpty(); })
								.ColorAndOpacity_Lambda([Self, AccentNow]() { return FSlateColor(Self.IsValid() && Self->bStatusError ? MwBad : AccentNow()); })
							]
							+ SVerticalBox::Slot().AutoHeight()[Buttons]
						]
					]
				]
			]
		]
	];
}

#undef LOCTEXT_NAMESPACE
