#include "PTPauseMenuWatcher.h"

#include "PTSubsystem.h"

void UPTPauseMenuWatcher::NativeConstruct()
{
	Super::NativeConstruct();
	SetVisibility(ESlateVisibility::Collapsed); // takes no space in the menu
	if (APTSubsystem* S = APTSubsystem::Get(this)) S->SetPauseMenuOpen(true);
}

void UPTPauseMenuWatcher::NativeDestruct()
{
	if (APTSubsystem* S = APTSubsystem::Get(this)) S->SetPauseMenuOpen(false);
	Super::NativeDestruct();
}
