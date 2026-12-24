#include "PTNodeUpgradeUI.h"
#include "UI/PTTheme.h"

#include "Blueprint/WidgetBlueprintGeneratedClass.h"
#include "Blueprint/WidgetTree.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/NativeWidgetHost.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/RichTextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"
#include "Interfaces/IPluginManager.h"
#include "FGCharacterPlayer.h"
#include "FGPlayerController.h"
#include "Resources/FGResourceDescriptor.h"
#include "UI/FGGameUI.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#include "PTLog.h"
#include "PTSubsystem.h"
#include "PTRemoteCallObject.h"
#include "UI/PTStyle.h"

#define LOCTEXT_NAMESPACE "PTNodeUpgrade"

using namespace PTStyle;

namespace
{
	TWeakObjectPtr<UPTNodeUpgradeWindow> NuGOpenWindow;
	double NuLastClose = -100.0;

	const FLinearColor NuBadColor = Hex(237, 91, 76); // = PTStyle::Danger (copied: no static init across files)
	const FLinearColor NuGoodColor = Hex(116, 214, 118); // = PTStyle::Good
	const FLinearColor NuMidColor = Hex(245, 190, 65);

	FLinearColor NuPurityColor(EResourcePurity P)
	{
		return P == RP_Inpure ? NuBadColor : P == RP_Normal ? NuMidColor : P == RP_Pure ? NuGoodColor : Fixed::TextNormal;
	}

	float NuMultiplier(EResourcePurity P)
	{
		return P == RP_Inpure ? 0.5f : P == RP_Pure ? 2.f : 1.f;
	}

	FString NuNum(float V)
	{
		return FMath::IsNearlyEqual(V, FMath::RoundToFloat(V)) ? FString::Printf(TEXT("%d"), FMath::RoundToInt(V)) : FString::Printf(TEXT("%.1f"), V);
	}

	/** card like the toolkit menu: outline, dark inside, title */
	TSharedRef<SWidget> NuCard(const FText& Title, TSharedRef<SWidget> Content)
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

	const FButtonStyle& NuWindowButton()
	{
		static const FButtonStyle Style = FButtonStyle(Fixed::DarkButton()).SetNormalPadding(FMargin(14.f, 6.f)).SetPressedPadding(FMargin(14.f, 7.f, 14.f, 5.f));
		return Style;
	}
}

// ---------------------------------------------------------------- window

UPTNodeUpgradeWindow::UPTNodeUpgradeWindow(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// behaves like a building window: cursor, keyboard, centered on screen
	mUseKeyboard = true;
	mUseMouse = true;
	mDesiredHorizontalAlignment = HAlign_Center;
	mDesiredVerticalAlignment = VAlign_Center;
	mDesiredAlignmentSize.SizeRule = ESlateSizeRule::Fill;
	mDesiredAlignmentSize.Value = 1.f;
	mSupportsStacking = false;
	mSupportsCaching = false;
}

UPTNodeUpgradeWindow* UPTNodeUpgradeWindow::Open(AFGPlayerController* PC, AFGCharacterPlayer* InCharacter, AFGResourceNode* InNode)
{
	if (!IsValid(PC) || !IsValid(InCharacter) || !IsValid(InNode)) return nullptr;
	CloseAny();
	UPTNodeUpgradeWindow* Window = CreateWidget<UPTNodeUpgradeWindow>(PC, UPTNodeUpgradeWindow::StaticClass());
	if (!Window) return nullptr;
	Window->Node = InNode;
	Window->Character = InCharacter;
	Window->PlayerController = PC;
	if (APTNodeUpgradeSubsystem* Sub = APTNodeUpgradeSubsystem::Get(PC))
	{
		TWeakObjectPtr<UPTNodeUpgradeWindow> Weak(Window);
		Window->ChangedHandle = Sub->OnChanged.AddLambda([Weak]() { if (Weak.IsValid() && !Weak->bClosing) Weak->Refresh(); });
	}
	Window->Refresh();
	if (UFGGameUI* GameUI = PC->GetGameUI())
	{
		GameUI->PushWidget(Window);
		Window->bPushed = true;
	}
	else
	{
		Window->AddToViewport(100);
	}
	UE_LOG(LogPioneerToolkit, Display, TEXT("Node upgrade window: %s, %s, %s"), *InNode->GetName(),
		Window->bPushed ? TEXT("in the game UI") : TEXT("on the viewport (no game UI)"), Window->IsInViewport() || Window->GetParent() ? TEXT("shown") : TEXT("not in a parent"));
	NuGOpenWindow = Window;
	return Window;
}

double UPTNodeUpgradeWindow::SecondsSinceClose()
{
	return FPlatformTime::Seconds() - NuLastClose;
}

bool UPTNodeUpgradeWindow::IsAnyOpen()
{
	return NuGOpenWindow.IsValid() && !NuGOpenWindow->bClosing;
}

void UPTNodeUpgradeWindow::CloseAny()
{
	if (NuGOpenWindow.IsValid()) NuGOpenWindow->Close();
}

void UPTNodeUpgradeWindow::Close()
{
	if (bClosing) return;
	bClosing = true;
	NuLastClose = FPlatformTime::Seconds();
	bool bRemoved = false;
	if (bPushed && PlayerController.IsValid())
	{
		if (UFGGameUI* GameUI = PlayerController->GetGameUI()) bRemoved = GameUI->PopWidget(this);
	}
	if (!bRemoved) RemoveFromParent();
	if (APTNodeUpgradeSubsystem* Sub = APTNodeUpgradeSubsystem::Get(this)) Sub->OnChanged.Remove(ChangedHandle);
	ChangedHandle.Reset();
	if (NuGOpenWindow.Get() == this) NuGOpenWindow.Reset();
}

void UPTNodeUpgradeWindow::OnEscapePressed_Implementation()
{
	Close();
}

void UPTNodeUpgradeWindow::NativeDestruct()
{
	// also when the game closes it by itself
	if (APTNodeUpgradeSubsystem* Sub = APTNodeUpgradeSubsystem::Get(this)) Sub->OnChanged.Remove(ChangedHandle);
	ChangedHandle.Reset();
	if (NuGOpenWindow.Get() == this) NuGOpenWindow.Reset();
	Super::NativeDestruct();
}

FReply UPTNodeUpgradeWindow::NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	// the game UI keeps the keyboard while the window is open: the node upgrade key closes it here
	const APTSubsystem* S = APTSubsystem::Get(this);
	if (!bClosing && S && !InKeyEvent.IsRepeat() && S->IsBindingFor(PTBind::NodeUpgrade, FPTKeyCombo(InKeyEvent.GetKey(), InKeyEvent.GetModifierKeys())))
	{
		Close();
		return FReply::Handled();
	}
	return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
}

TSharedRef<SWidget> UPTNodeUpgradeWindow::RebuildWidget()
{
	if (!WidgetTree) WidgetTree = NewObject<UWidgetTree>(this, TEXT("WidgetTree"), RF_Transient);
	if (!WidgetTree->RootWidget)
	{
		Host = WidgetTree->ConstructWidget<UNativeWidgetHost>(UNativeWidgetHost::StaticClass(), TEXT("PTNodeWindow"));
		Host->SetContent(BuildWindow());
		WidgetTree->RootWidget = Host;
		Refresh(); // the lists exist now
	}
	return Super::RebuildWidget();
}

FLinearColor UPTNodeUpgradeWindow::Accent() const
{
	const APTSubsystem* S = APTSubsystem::Get(this);
	return PTTheme::OnDark(S ? S->GetSettings().Accent : DefaultAccent);
}

const FSlateBrush* UPTNodeUpgradeWindow::ItemBrush(TSubclassOf<UFGItemDescriptor> Item, bool bBig)
{
	UTexture2D* Texture = Item ? (bBig ? UFGItemDescriptor::GetBigIcon(Item) : UFGItemDescriptor::GetSmallIcon(Item)) : nullptr;
	if (Texture) Textures.Add(Texture);
	TSharedPtr<FSlateBrush> Brush = MakeShared<FSlateBrush>();
	Brush->SetResourceObject(Texture);
	Brush->ImageSize = FVector2D(64.f, 64.f);
	LineBrushes.Add(Brush);
	return Brush.Get();
}

void UPTNodeUpgradeWindow::ReceivePreview(AFGResourceNode* InNode, const FPTNodePreview& InPreview)
{
	UPTNodeUpgradeWindow* Window = NuGOpenWindow.Get();
	if (!Window || Window->bClosing || Window->Node.Get() != InNode) return;
	Window->Preview = InPreview;
	Window->ApplyPreview();
}

void UPTNodeUpgradeWindow::ReceiveResult(AFGResourceNode* InNode, EPTNodeResult Result, bool bUp, EResourcePurity NewPurity)
{
	UPTNodeUpgradeWindow* Window = NuGOpenWindow.Get();
	if (!Window || Window->bClosing || Window->Node.Get() != InNode) return;
	Window->Status = APTNodeUpgradeSubsystem::ResultText(Result, bUp, NewPurity);
	Window->bStatusError = Result != EPTNodeResult::Done;
}

void UPTNodeUpgradeWindow::Change(bool bUp)
{
	if (const APTSubsystem* PT = APTSubsystem::Get(this); PT && PT->IsJoinedClient())
	{
		// joined client: the server pays / refunds from our inventory and changes the node, then answers
		UPTRemoteCallObject* Rco = PT->GetServerRco();
		if (Rco && Node.IsValid()) Rco->Server_NodeChange(Node.Get(), bUp);
		return;
	}
	APTNodeUpgradeSubsystem* Sub = APTNodeUpgradeSubsystem::Get(this);
	AFGResourceNode* N = Node.Get();
	if (!Sub || !N || !Character.IsValid()) { Close(); return; }
	const EPTNodeResult Result = bUp ? Sub->Upgrade(N, Character.Get()) : Sub->Downgrade(N, Character.Get());
	// (joined client: see the top of Change, the server does it)
	Status = APTNodeUpgradeSubsystem::ResultText(Result, bUp, N->GetResourcePurity());
	bStatusError = Result != EPTNodeResult::Done;
	Refresh();
}

void UPTNodeUpgradeWindow::Refresh()
{
	AFGResourceNode* N = Node.Get();
	if (const APTSubsystem* PT = APTSubsystem::Get(this); PT && PT->IsJoinedClient())
	{
		// joined client: the node upgrade lives on the server; ask for the preview (ReceivePreview fills the window)
		if (UPTRemoteCallObject* Rco = PT->GetServerRco())
		{
			if (N) Rco->Server_NodePreview(N);
		}
		else
		{
			Status = APTSubsystem::NoServerModText();
			bStatusError = true;
		}
		ApplyPreview(); // keeps the last preview until the answer comes
		return;
	}
	APTNodeUpgradeSubsystem* Sub = APTNodeUpgradeSubsystem::Get(this);
	Preview = Sub && N ? Sub->MakePreview(N, Character.Get()) : FPTNodePreview();
	ApplyPreview();
}

void UPTNodeUpgradeWindow::ApplyPreview()
{
	AFGResourceNode* N = Node.Get();
	if (Preview.bLocked)
	{
		// all nodes impure / normal / pure is on: say why nothing can be changed
		Status = APTNodeUpgradeSubsystem::ResultText(EPTNodeResult::Locked, true, Preview.LockedPurity);
		bStatusError = true;
	}

	Textures.Reset();
	LineBrushes.Reset();
	// resource icon
	const TSubclassOf<UFGResourceDescriptor> Resource = N ? N->GetResourceClass() : nullptr;
	UTexture2D* ResourceTexture = Resource ? UFGItemDescriptor::GetBigIcon(Resource) : nullptr;
	if (ResourceTexture) Textures.Add(ResourceTexture);
	if (ResourceBrush.IsValid()) ResourceBrush->SetResourceObject(ResourceTexture);

	if (!CostList.IsValid() || !RefundList.IsValid()) return;
	CostList->ClearChildren();
	RefundList->ClearChildren();
	if (!Preview.bValid) return;
	if (Preview.bCanUpgrade)
	{
		if (Preview.bFreeBackUp)
		{
			CostList->AddSlot().AutoHeight()
			[
				SNew(STextBlock).Text(LOCTEXT("FreeBack", "Free: back up to this node's own purity")).Font(Font(10)).ColorAndOpacity(FSlateColor(NuGoodColor)).AutoWrapText(true)
			];
		}
		else if (Preview.bHasCost)
		{
			for (const FPTNodePreview::FLine& L : Preview.Cost) AddCostLine(L.Item, L.Need, L.Have);
		}
		else
		{
			CostList->AddSlot().AutoHeight()
			[
				SNew(STextBlock).Text(APTNodeUpgradeSubsystem::ResultText(EPTNodeResult::NoCost, true, RP_MAX))
				.Font(Font(10)).ColorAndOpacity(FSlateColor(NuBadColor)).AutoWrapText(true)
			];
			if (!Preview.NoCostReason.IsEmpty())
			{
				// technical detail for bug reports (English on purpose, a screenshot shows the cause and the mod version)
				FString Version = TEXT("?");
				if (const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("PioneerToolkit"))) Version = Plugin->GetDescriptor().VersionName;
				CostList->AddSlot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
				[
					SNew(STextBlock).Text(FText::Format(LOCTEXT("NoCostReason", "Reason: {0}"), FText::FromString(FString::Printf(TEXT("%s [v%s]"), *Preview.NoCostReason, *Version))))
					.Font(Font(9)).ColorAndOpacity(FSlateColor(Fixed::TextDim)).AutoWrapText(true)
				];
			}
		}
	}
	if (Preview.bCanDowngrade)
	{
		for (const FPTNodeItem& I : Preview.Refund) AddRefundLine(I.Item, I.Amount);
		if (Preview.Refund.Num() == 0)
		{
			RefundList->AddSlot().AutoHeight()
			[
				SNew(STextBlock).Text(LOCTEXT("NoRefund", "Nothing back: this step was not paid for (the node goes below its own purity or was free)"))
				.Font(Font(9)).ColorAndOpacity(FSlateColor(Fixed::TextDim)).AutoWrapText(true)
			];
		}
	}
}

void UPTNodeUpgradeWindow::AddCostLine(TSubclassOf<UFGItemDescriptor> Item, int32 Need, int32 Have)
{
	const bool bMissing = Have < Need;
	TSharedRef<SVerticalBox> Texts = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(STextBlock).Text(UFGItemDescriptor::GetItemName(Item)).Font(Font(10, true)).ColorAndOpacity(FSlateColor(Fixed::TextTitle))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(STextBlock).Text(FText::Format(LOCTEXT("HaveNeed", "{0} / {1}"), FText::AsNumber(Have), FText::AsNumber(Need)))
			.Font(Font(9)).ColorAndOpacity(FSlateColor(bMissing ? NuBadColor : NuGoodColor))
		];
	if (bMissing)
	{
		Texts->AddSlot().AutoHeight()
		[
			SNew(STextBlock).Text(FText::Format(LOCTEXT("Missing", "Missing: {0}"), FText::AsNumber(Need - Have))).Font(Font(9)).ColorAndOpacity(FSlateColor(NuBadColor))
		];
	}
	CostList->AddSlot().AutoHeight().Padding(0.f, 3.f)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 12.f, 0.f)
		[
			SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(bMissing ? NuBadColor * 0.6f : Fixed::ControlOutline)).Padding(1.f)
			[
				SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(Fixed::ControlBg)).Padding(3.f)
				[
					SNew(SImage).Image(ItemBrush(Item, false)).DesiredSizeOverride(FVector2D(40.f, 40.f))
				]
			]
		]
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Texts]
	];
}

void UPTNodeUpgradeWindow::AddRefundLine(TSubclassOf<UFGItemDescriptor> Item, int32 Amount)
{
	RefundList->AddSlot().AutoHeight().Padding(0.f, 2.f)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 12.f, 0.f)
		[
			SNew(SImage).Image(ItemBrush(Item, false)).DesiredSizeOverride(FVector2D(32.f, 32.f))
		]
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
		[
			SNew(STextBlock).Text(UFGItemDescriptor::GetItemName(Item)).Font(Font(10, true)).ColorAndOpacity(FSlateColor(Fixed::TextTitle))
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(STextBlock).Text(FText::Format(LOCTEXT("RefundAmount", "+{0}"), FText::AsNumber(Amount))).Font(Font(10, true)).ColorAndOpacity(FSlateColor(NuGoodColor))
		]
	];
}

TSharedRef<SWidget> UPTNodeUpgradeWindow::BuildWindow()
{
	TWeakObjectPtr<UPTNodeUpgradeWindow> Self(this);
	auto Valid = [Self]() { return Self.IsValid() && Self->Preview.bValid; };
	auto CanUp = [Self]() { return Self.IsValid() && Self->Preview.bValid && Self->Preview.bCanUpgrade; };
	auto CanDown = [Self]() { return Self.IsValid() && Self->Preview.bValid && Self->Preview.bCanDowngrade; };
	auto AccentNow = [Self]() { return Self.IsValid() ? Self->Accent() : DefaultAccent; };

	ResourceBrush = MakeShared<FSlateBrush>();
	ResourceBrush->ImageSize = FVector2D(56.f, 56.f);
	SAssignNew(CostList, SVerticalBox);
	SAssignNew(RefundList, SVerticalBox);

	// thin multicolor line on top, like the toolkit menu
	TSharedRef<SWidget> TopLine = MakeTopLine();

	auto VisibleIf = [](TFunction<bool()> F) { return TAttribute<EVisibility>::CreateLambda([F]() { return F() ? EVisibility::Visible : EVisibility::Collapsed; }); };

	TSharedRef<SWidget> PurityCard = NuCard(LOCTEXT("CurrentPurity", "Current purity"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(STextBlock).Font(Font(FontSize::Display, true))
				.Text_Lambda([Self, Valid]() { return Valid() ? APTNodeUpgradeSubsystem::PurityName(Self->Preview.Purity) : FText::GetEmpty(); })
				.ColorAndOpacity_Lambda([Self]() { return FSlateColor(NuPurityColor(Self.IsValid() ? Self->Preview.Purity : RP_MAX)); })
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(12.f, 0.f)
			[
				SNew(STextBlock).Text(FText::FromString(TEXT("->"))).Font(Font(FontSize::Display, true)).ColorAndOpacity(FSlateColor(Fixed::TextDim)).Visibility(VisibleIf(CanUp))
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(STextBlock).Font(Font(FontSize::Display, true)).Visibility(VisibleIf(CanUp))
				.Text_Lambda([Self]() { return Self.IsValid() ? APTNodeUpgradeSubsystem::PurityName(Self->Preview.UpPurity) : FText::GetEmpty(); })
				.ColorAndOpacity_Lambda([Self]() { return FSlateColor(NuPurityColor(Self.IsValid() ? Self->Preview.UpPurity : RP_MAX)); })
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
		[
			SNew(STextBlock).Font(Font(9)).ColorAndOpacity(FSlateColor(Fixed::TextDim)).AutoWrapText(true)
			.Text_Lambda([Self, Valid, CanUp]()
			{
				if (!Valid() || Self->Preview.bLocked) return FText::GetEmpty();
				if (!CanUp()) return LOCTEXT("MaxPurity", "This node is already at maximum purity");
				return FText::Format(NSLOCTEXT("PioneerToolkit", "T_ExtractionRate", "Extraction rate ×{0} → ×{1}"),
					FText::FromString(NuNum(NuMultiplier(Self->Preview.Purity))), FText::FromString(NuNum(NuMultiplier(Self->Preview.UpPurity))));
			})
		]);

	TSharedRef<SWidget> CostCard = SNew(SBox).Visibility(VisibleIf(CanUp))
	[
		NuCard(LOCTEXT("Cost", "Cost"), CostList.ToSharedRef())
	];

	TSharedRef<SWidget> RefundCard = SNew(SBox).Visibility(VisibleIf(CanDown))
	[
		NuCard(LOCTEXT("Refund", "Refund"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)
			[
				SNew(STextBlock).Font(Font(9)).ColorAndOpacity(FSlateColor(Fixed::TextDim))
				.Text_Lambda([Self]() { return Self.IsValid() ? FText::Format(LOCTEXT("RefundIf", "Refund if downgraded to {0}"), APTNodeUpgradeSubsystem::PurityName(Self->Preview.DownPurity)) : FText::GetEmpty(); })
			]
			+ SVerticalBox::Slot().AutoHeight()[RefundList.ToSharedRef()])
	];

	auto Button = [](const FText& Label, TFunction<FLinearColor()> Color, TFunction<void()> OnClick, TAttribute<EVisibility> Vis, TAttribute<bool> bOn)
	{
		return SNew(SButton).ButtonStyle(&NuWindowButton()).Visibility(Vis).IsEnabled(bOn)
			.OnClicked_Lambda([OnClick]() { OnClick(); return FReply::Handled(); })
			[
				SNew(STextBlock).Text(Label).Font(Font(10, true)).ColorAndOpacity_Lambda([Color]() { return FSlateColor(Color()); })
			];
	};

	TSharedRef<SWidget> Buttons = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)
		[
			Button(LOCTEXT("Upgrade", "Upgrade"), AccentNow, [Self]() { if (Self.IsValid()) Self->Change(true); }, VisibleIf(CanUp),
				TAttribute<bool>::CreateLambda([Self]() { return Self.IsValid() && (Self->Preview.bHasCost || Self->Preview.bFreeBackUp); }))
		]
		+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)
		[
			Button(LOCTEXT("Downgrade", "Downgrade"), []() { return Fixed::TextNormal; }, [Self]() { if (Self.IsValid()) Self->Change(false); }, VisibleIf(CanDown), true)
		]
		+ SHorizontalBox::Slot().FillWidth(1.f)[SNew(SBox)]
		+ SHorizontalBox::Slot().AutoWidth()
		[
			Button(LOCTEXT("Close", "Close"), []() { return Fixed::TextNormal; }, [Self]() { if (Self.IsValid()) Self->Close(); }, EVisibility::Visible, true)
		];

	return SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
	[
		SNew(SBox).WidthOverride(540.f)
		[
			SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(FLinearColor::Black)).Padding(1.f)
			[
				SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(Fixed::WindowBg)).Padding(0.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[TopLine]
					// title
					+ SVerticalBox::Slot().AutoHeight().Padding(18.f, 10.f, 8.f, 4.f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
						[
							SNew(STextBlock).Text(LOCTEXT("Title", "Resource node upgrade")).Font(Font(12, true)).ColorAndOpacity(FSlateColor(Fixed::TextTitle))
						]
						+ SHorizontalBox::Slot().AutoWidth()
						[
							SNew(SBox).MinDesiredWidth(22.f).HeightOverride(22.f).VAlign(VAlign_Center)
							[
								Fixed::MakeCloseButton([Self]() { if (Self.IsValid()) Self->Close(); }, NSLOCTEXT("PioneerToolkit", "ResFilterClose", "Close"), FontSize::Title)
							]
						]
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(Fixed::ContentBg)).Padding(FMargin(18.f, 14.f, 18.f, 16.f))
						[
							SNew(SVerticalBox)
							// resource
							+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 12.f, 0.f)
								[
									SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FSlateColor(Fixed::ControlBg)).Padding(4.f)
									[
										SNew(SImage).Image(ResourceBrush.Get()).DesiredSizeOverride(FVector2D(56.f, 56.f))
									]
								]
								+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
								[
									SNew(STextBlock).Font(Font(FontSize::Display, true)).ColorAndOpacity(FSlateColor(Fixed::TextTitle))
									.Text_Lambda([Self]() { const AFGResourceNode* N = Self.IsValid() ? Self->Node.Get() : nullptr; return N ? N->GetResourceName() : FText::GetEmpty(); })
								]
							]
							+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)[PurityCard]
							+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)[CostCard]
							+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)[RefundCard]
							// result of the last click
							+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
							[
								SNew(STextBlock).Font(Font(10, true)).AutoWrapText(true)
								.Text_Lambda([Self, Valid]()
								{
									if (!Self.IsValid()) return FText::GetEmpty();
									if (Self->Status.IsEmpty() && !Valid()) return APTNodeUpgradeSubsystem::ResultText(EPTNodeResult::NoNode, true, RP_MAX);
									return Self->Status;
								})
								.ColorAndOpacity_Lambda([Self, AccentNow]() { return FSlateColor(Self.IsValid() && Self->bStatusError ? NuBadColor : AccentNow()); })
							]
							+ SVerticalBox::Slot().AutoHeight()[Buttons]
						]
					]
				]
			]
		]
	];
}

// ---------------------------------------------------------------- look-at hint line

namespace
{
	FText& NuHintKey()
	{
		static FText Key;
		return Key;
	}

	TArray<TWeakObjectPtr<UPTNodeHintRow>>& NuHintRows()
	{
		static TArray<TWeakObjectPtr<UPTNodeHintRow>> Rows;
		return Rows;
	}

	/** copy of one widget of the game's prompt (design-time version: the live one may be faded out) */
	template <typename T>
	T* NuClonePiece(UWidgetTree* Into, const UWidgetTree* From, const TCHAR* Name, const UPanelSlot** OutSlot = nullptr)
	{
		T* Source = From ? Cast<T>(From->FindWidget(FName(Name))) : nullptr;
		if (!Source) return nullptr;
		if (OutSlot) *OutSlot = Source->Slot;
		T* Copy = NewObject<T>(Into, Source->GetClass(), NAME_None, RF_Transient, Source);
		Copy->Slot = nullptr;
		return Copy;
	}

	void NuSameLayout(const UPanelSlot* From, UPanelSlot* To)
	{
		if (const UHorizontalBoxSlot* A = Cast<UHorizontalBoxSlot>(From))
		{
			if (UHorizontalBoxSlot* B = Cast<UHorizontalBoxSlot>(To))
			{
				B->SetPadding(A->GetPadding());
				B->SetSize(A->GetSize());
				B->SetHorizontalAlignment(A->GetHorizontalAlignment());
				B->SetVerticalAlignment(A->GetVerticalAlignment());
			}
		}
		else if (const UOverlaySlot* C = Cast<UOverlaySlot>(From))
		{
			if (UOverlaySlot* D = Cast<UOverlaySlot>(To))
			{
				D->SetPadding(C->GetPadding());
				D->SetHorizontalAlignment(C->GetHorizontalAlignment());
				D->SetVerticalAlignment(C->GetVerticalAlignment());
			}
		}
	}

	void NuSetPart(URichTextBlock* Text, const FText& Value)
	{
		if (!Text) return;
		Text->SetText(Value);
		Text->SetVisibility(Value.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}
}

void UPTNodeHintRow::SetKey(const FText& KeyName)
{
	if (NuHintKey().EqualTo(KeyName)) return;
	NuHintKey() = KeyName;
	NuHintRows().RemoveAll([](const TWeakObjectPtr<UPTNodeHintRow>& R) { return !R.IsValid(); });
	for (const TWeakObjectPtr<UPTNodeHintRow>& R : NuHintRows()) R->Show();
}

TSharedRef<SWidget> UPTNodeHintRow::RebuildWidget()
{
	Build();
	return Super::RebuildWidget();
}

void UPTNodeHintRow::NativeConstruct()
{
	Super::NativeConstruct();
	NuHintRows().AddUnique(this);
	Show();
}

void UPTNodeHintRow::NativeDestruct()
{
	NuHintRows().Remove(this);
	Super::NativeDestruct();
}

void UPTNodeHintRow::Build()
{
	if (!WidgetTree) WidgetTree = NewObject<UWidgetTree>(this, TEXT("WidgetTree"), RF_Transient);
	if (WidgetTree->RootWidget) return;

	// the prompt widget we were put into; its class holds the design-time widgets
	const UUserWidget* Prompt = GetTypedOuter<UUserWidget>();
	const UWidgetBlueprintGeneratedClass* PromptClass = Prompt ? Cast<UWidgetBlueprintGeneratedClass>(Prompt->GetClass()) : nullptr;
	const UWidgetTree* Source = PromptClass ? PromptClass->GetWidgetTreeArchetype() : nullptr;
	if (!Source)
	{
		UE_LOG(LogPioneerToolkit, Warning, TEXT("Node upgrade hint: not inside the game's prompt, no hint line"));
		return;
	}

	const UPanelSlot* BgSlot = nullptr;
	const UPanelSlot* BeforeSlot = nullptr;
	const UPanelSlot* KeyBgSlot = nullptr;
	const UPanelSlot* KeySlot = nullptr;
	const UPanelSlot* AfterSlot = nullptr;
	UImage* Bg = NuClonePiece<UImage>(WidgetTree, Source, TEXT("BG"), &BgSlot);
	TextBefore = NuClonePiece<URichTextBlock>(WidgetTree, Source, TEXT("mInteractionText_Left"), &BeforeSlot);
	UImage* KeyBg = NuClonePiece<UImage>(WidgetTree, Source, TEXT("mKeyBackground"), &KeyBgSlot);
	TextKey = NuClonePiece<URichTextBlock>(WidgetTree, Source, TEXT("mKeyText"), &KeySlot);
	TextAfter = NuClonePiece<URichTextBlock>(WidgetTree, Source, TEXT("mInteractionText_Right"), &AfterSlot);
	if (!TextBefore || !KeyBg || !TextKey || !TextAfter)
	{
		UE_LOG(LogPioneerToolkit, Warning, TEXT("Node upgrade hint: the game's prompt looks different, no hint line"));
		TextBefore = TextKey = TextAfter = nullptr;
		return;
	}
	const UWidget* GameRow = Source->FindWidget(FName(TEXT("HorizontalBox_0")));
	const UWidget* GameKeyBox = Source->FindWidget(FName(TEXT("mKeyContainer")));

	UVerticalBox* Root = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("PTHintRoot"));
	WidgetTree->RootWidget = Root;
	UOverlay* Line = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("PTHintLine"));
	if (UVerticalBoxSlot* S = Root->AddChildToVerticalBox(Line)) S->SetPadding(FMargin(0.f, 4.f, 0.f, 0.f));
	if (Bg) NuSameLayout(BgSlot, Line->AddChild(Bg));
	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("PTHintRow"));
	NuSameLayout(GameRow ? GameRow->Slot : nullptr, Line->AddChild(Row));
	NuSameLayout(BeforeSlot, Row->AddChild(TextBefore));
	UOverlay* KeyBox = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("PTHintKey"));
	NuSameLayout(GameKeyBox ? GameKeyBox->Slot : nullptr, Row->AddChild(KeyBox));
	NuSameLayout(KeyBgSlot, KeyBox->AddChild(KeyBg));
	NuSameLayout(KeySlot, KeyBox->AddChild(TextKey));
	NuSameLayout(AfterSlot, Row->AddChild(TextAfter));
}

void UPTNodeHintRow::Show()
{
	const FText& Key = NuHintKey();
	if (Key.IsEmpty() || !TextKey)
	{
		SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	NuSetPart(TextBefore, LOCTEXT("HintBefore", "Press"));
	NuSetPart(TextKey, FText::Format(INVTEXT("<Key>{0}</>"), Key));
	NuSetPart(TextAfter, LOCTEXT("HintAfter", "to upgrade this node"));
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

#undef LOCTEXT_NAMESPACE
