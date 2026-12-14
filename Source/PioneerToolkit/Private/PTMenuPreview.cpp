// Editor only: shows the toolkit menu in its own window, without the game, to check layout and text lengths.
// Console (Output Log, "Cmd"):  PioneerToolkit.PreviewMenu [language]   e.g.  PioneerToolkit.PreviewMenu de
// Lists that need a running game (items, research, teleports, resources) stay empty.

#if WITH_EDITOR

#include "CoreMinimal.h"
#include "HAL/IConsoleManager.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/SWindow.h"
#include "Widgets/Layout/SBorder.h"
#include "PTLocalization.h"
#include "PTLog.h"
#include "UI/PTStyle.h"
#include "UI/SPTMenu.h"

namespace
{
	TWeakPtr<SWindow> GPreviewWindow;

	void OpenMenuPreview(const TArray<FString>& Args)
	{
		if (!FSlateApplication::IsInitialized()) return;
		const FString Language = Args.Num() > 0 ? Args[0] : FString(TEXT("auto"));
		const FString Used = PTLoc::Apply(Language);

		if (const TSharedPtr<SWindow> Old = GPreviewWindow.Pin()) Old->RequestDestroyWindow();

		const TSharedRef<SWindow> Window = SNew(SWindow)
			.Title(FText::FromString(FString::Printf(TEXT("Pioneer Toolkit - menu preview (%s)"), *Used)))
			.ClientSize(FVector2D(1600.f, 900.f))
			.SupportsMaximize(true)
			[
				// game-like dark background; the menu centers itself like in the game
				SNew(SBorder).BorderImage(PTStyle::White()).BorderBackgroundColor(FSlateColor(PTStyle::Hex(40, 48, 56))).Padding(0.f)
				[
					SNew(SPTMenu).Subsystem(nullptr)
				]
			];
		FSlateApplication::Get().AddWindow(Window);
		GPreviewWindow = Window;
		UE_LOG(LogPioneerToolkit, Display, TEXT("Menu preview opened (language %s)"), *Used);
	}

	FAutoConsoleCommand GPreviewCommand(
		TEXT("PioneerToolkit.PreviewMenu"),
		TEXT("Shows the Pioneer Toolkit menu in a window (editor only). Optional: language code (de, en, ... or auto)."),
		FConsoleCommandWithArgsDelegate::CreateStatic(&OpenMenuPreview));
}

#endif
