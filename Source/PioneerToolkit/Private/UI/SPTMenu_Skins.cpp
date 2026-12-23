// Skins page (index 12): the skins of other mods (PTSkins.h) as tiles, one is chosen. The sidebar button is only there while
// at least one skin is installed. Part of SPTMenu: the window itself and the shared building blocks are in SPTMenu.cpp.
#include "UI/SPTMenuInternal.h"
#include "PTSkins.h"

#define LOCTEXT_NAMESPACE "PioneerToolkit"

using namespace PTStyle;
using namespace PTMenuUtil;

TArray<FPTSkin> SPTMenu::PreviewSkins;
FString SPTMenu::PreviewSkinChosen;

TSharedRef<SWidget> SPTMenu::MakeSkinsPage()
{
	SAssignNew(SkinsBox, SBox);
	FillSkinsPage();
	return SkinsBox.ToSharedRef();
}

void SPTMenu::RefreshSkinsPage()
{
	FillSkinsPage();
	if (ActiveTab == SkinsPage && !bHasSkins) SetActiveTab(0); // its button is gone
	RefreshStateVisuals();
}

void SPTMenu::FillSkinsPage()
{
	if (!SkinsBox.IsValid()) return;
	TArray<FPTSkin> Skins = PTSkins::GetInstalled();
	// examples from the dev tools: only without real skins, and a click on them changes nothing on the character
	const bool bPreview = Skins.IsEmpty() && !PreviewSkins.IsEmpty();
	if (bPreview) Skins = PreviewSkins;
	bHasSkins = !Skins.IsEmpty();
	if (!bHasSkins)
	{
		SkinsBox->SetContent(SNullWidget::NullWidget);
		return;
	}

	FPTSkin Pioneer;
	Pioneer.Name = LOCTEXT("IrisModelPioneer", "Pioneer");
	Pioneer.Description = LOCTEXT("IrisModelPioneerTip", "The normal pioneer of the game");
	Skins.Insert(Pioneer, 0);

	constexpr int32 PerRow = 4;
	TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
	for (int32 First = 0; First < Skins.Num(); First += PerRow)
	{
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		for (int32 i = 0; i < PerRow; ++i)
		{
			Row->AddSlot().FillWidth(1.f).Padding(i == 0 ? 0.f : 4.f, 0.f, i == PerRow - 1 ? 0.f : 4.f, 0.f)
			[
				Skins.IsValidIndex(First + i) ? MakeSkinTile(Skins[First + i], bPreview) : TSharedRef<SWidget>(SNew(SSpacer))
			];
		}
		Rows->AddSlot().AutoHeight().Padding(0.f, First == 0 ? 0.f : 8.f, 0.f, 0.f)[Row];
	}
	Rows->AddSlot().AutoHeight()[MakeInfo(LOCTEXT("SkinsInfo", "The skins you have installed as extra mods. Click one to play with it, Pioneer is the normal look of the game.\nOnly one look at a time: choosing a skin replaces an Iris model, and the other way round.\nYou can also change it in the locker.\nMultiplayer: players who have the same skin installed see it on you, if the host allows it (Admin Panel)."))];

	SkinsBox->SetContent(SNew(SScrollBox).ScrollBarThickness(FVector2D(4.f, 4.f))
		+ SScrollBox::Slot()
		[
			MakeGroup(LOCTEXT("TabSkins", "Skins"), Rows)
		]);
}

TSharedRef<SWidget> SPTMenu::MakeSkinTile(const FPTSkin& Skin, bool bPreview)
{
	TSharedPtr<SBorder> Box;
	TSharedPtr<STextBlock> Text;
	const FString Id = Skin.Id;
	// the brush belongs to the tile; the picture can come later (the lib takes a photo of models without one)
	const TSharedRef<FSlateBrush> Brush = MakeShared<FSlateBrush>();
	Brush->ImageSize = FVector2D(128.f, 128.f);
	Brush->DrawAs = ESlateBrushDrawType::Image;
	const TFunction<UTexture2D*()> Picture = Skin.Picture;
	auto HasPicture = [Brush, Picture]() -> bool
	{
		UTexture2D* Texture = Picture ? Picture() : nullptr;
		if (Brush->GetResourceObject() != Texture) Brush->SetResourceObject(Texture);
		return Texture != nullptr;
	};

	TSharedRef<SWidget> Tile = SAssignNew(Box, SBorder)
	.BorderImage(White())
	.Padding(1.f)
	[
		SNew(SButton)
		.ButtonStyle(&DarkButton())
		.HAlign(HAlign_Fill)
		.VAlign(VAlign_Fill)
		.ContentPadding(FMargin(4.f, 8.f))
		.ToolTipText(Skin.Description.IsEmpty() ? Skin.Name : Skin.Description)
		.OnClicked_Lambda([this, Id, bPreview]()
		{
			if (bPreview) PreviewSkinChosen = Id;
			else if (APTSubsystem* S = Sub()) PTSkins::Choose(S, Id);
			RefreshStateVisuals();
			return FReply::Handled();
		})
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[
				SNew(SBox).WidthOverride(128.f).HeightOverride(128.f)
				[
					SNew(SOverlay)
					+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
					[
						SNew(SImage).Image(Icon(Id.IsEmpty() ? TEXT("movement") : TEXT("skins"))).DesiredSizeOverride(FVector2D(56.f, 56.f))
						.ColorAndOpacity(FSlateColor(TextDim))
						.Visibility_Lambda([HasPicture]() { return HasPicture() ? EVisibility::Hidden : EVisibility::HitTestInvisible; })
					]
					+ SOverlay::Slot()
					[
						SNew(SImage).Image(&Brush.Get())
						.Visibility_Lambda([HasPicture]() { return HasPicture() ? EVisibility::HitTestInvisible : EVisibility::Hidden; })
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
			[
				// long names wrap to a second line, every tile has room for two
				SNew(SBox).HeightOverride(32.f).VAlign(VAlign_Center)
				[
					SAssignNew(Text, STextBlock).Text(Skin.Name).Font(Font(FontSize::Body, true))
					.Justification(ETextJustify::Center).AutoWrapText(true)
				]
			]
		]
	];
	AddAccentOnOff(Box, Text, [this, Id, bPreview]() { return (bPreview ? PreviewSkinChosen : PTSkins::GetChosen(Sub())) == Id; });
	return Tile;
}

#undef LOCTEXT_NAMESPACE
