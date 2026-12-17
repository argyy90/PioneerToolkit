// "Own notifications" (Display page): the game's messages at the top left (power out, unlocks, ... and the autosave
// countdown) are shown as toolkit toasts (SPTNotices) instead of the game's boxes.
//
// The game puts every top-left notification into one panel of its UI (BP_GameUI.mHUDNotificationContainer). That panel
// is made invisible (opacity 0, still laid out and ticked, so the game's own timers and animations run and remove the
// boxes as usual), and each new box in it is read once: title, text, icon, duration. Which messages go through there is
// not documented anywhere, so nothing is picked by name: whatever arrives is shown, and written to the log.
// Autosave is a widget of its own (mAutosaveNotificationWidget), driven by two game state events: the widget is made
// invisible the same way, and the toast follows those events.
// Only the local screen changes: nothing is sent, multiplayer is the same as without it. A missing panel (a game update
// renamed it) leaves the game's messages as they are.
#include "PTSubsystem.h"
#include "PTLog.h"
#include "UI/SPTNotices.h"

#include "FGGameState.h"
#include "FGPlayerController.h"
#include "UI/FGGameUI.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Image.h"
#include "Components/PanelWidget.h"
#include "Components/RichTextBlock.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"

#define LOCTEXT_NAMESPACE "PioneerToolkit"

namespace
{
	const FName NoticeContainerName(TEXT("mHUDNotificationContainer"));
	const FName AutosaveWidgetName(TEXT("mAutosaveNotificationWidget"));
	constexpr float NoticePollEvery = 0.2f; // s: a look at the game's panel (a few pointer checks)
	constexpr int32 NoticeTextTries = 5;   // polls to wait for the texts of a new box

	/** rich text tags (<img .../>, <Bold>...</>) out, so the toast shows plain text */
	FString StripTags(const FString& In)
	{
		FString Out;
		Out.Reserve(In.Len());
		bool bInTag = false;
		for (const TCHAR C : In)
		{
			if (C == TEXT('<')) { bInTag = true; continue; }
			if (C == TEXT('>') && bInTag) { bInTag = false; continue; }
			if (!bInTag) Out.AppendChar(C);
		}
		return Out.TrimStartAndEnd();
	}

	FText CleanText(const FText& In)
	{
		const FString& S = In.ToString();
		return S.Contains(TEXT("<")) ? FText::FromString(StripTags(S)) : In;
	}

	FText WidgetText(const UObject* Obj)
	{
		if (const UTextBlock* Text = Cast<UTextBlock>(Obj)) return Text->GetText();
		if (const URichTextBlock* Rich = Cast<URichTextBlock>(Obj)) return Rich->GetText();
		return FText::GetEmpty();
	}

	/** a text variable of the box (FText, string, or a text widget) */
	FText ReadText(UObject* Obj, FName Name)
	{
		const FProperty* Prop = Obj ? FindFProperty<FProperty>(Obj->GetClass(), Name) : nullptr;
		if (const FTextProperty* TextProp = CastField<FTextProperty>(Prop)) return TextProp->GetPropertyValue_InContainer(Obj);
		if (const FStrProperty* StrProp = CastField<FStrProperty>(Prop)) return FText::FromString(StrProp->GetPropertyValue_InContainer(Obj));
		if (const FObjectPropertyBase* ObjProp = CastField<FObjectPropertyBase>(Prop)) return WidgetText(ObjProp->GetObjectPropertyValue_InContainer(Obj));
		return FText::GetEmpty();
	}

	UObject* ReadObject(UObject* Obj, FName Name)
	{
		const FObjectPropertyBase* Prop = Obj ? FindFProperty<FObjectPropertyBase>(Obj->GetClass(), Name) : nullptr;
		return Prop ? Prop->GetObjectPropertyValue_InContainer(Obj) : nullptr;
	}

	/** the icon of the box: its icon image widget, else a texture variable */
	bool ReadIcon(UUserWidget* Box, FSlateBrush& OutBrush)
	{
		UObject* IconObj = ReadObject(Box, TEXT("mIconObject"));
		if (const UImage* Image = Cast<UImage>(IconObj))
		{
			if (Image->GetBrush().GetResourceObject()) { OutBrush = Image->GetBrush(); return true; }
		}
		if (UTexture2D* Texture = Cast<UTexture2D>(IconObj))
		{
			OutBrush.SetResourceObject(Texture);
			return true;
		}
		for (TFieldIterator<FObjectPropertyBase> It(Box->GetClass()); It; ++It)
		{
			if (UTexture2D* Texture = Cast<UTexture2D>(It->GetObjectPropertyValue_InContainer(Box)))
			{
				OutBrush.SetResourceObject(Texture);
				return true;
			}
		}
		return false;
	}

	/** title, text, icon and duration of one of the game's boxes; false while it has no text yet */
	bool ReadNotice(UWidget* Child, FPTNotice& Out)
	{
		UUserWidget* Box = Cast<UUserWidget>(Child);
		if (!Box) return false;
		Out.Title = CleanText(ReadText(Box, TEXT("mTitle")));
		Out.Body = CleanText(ReadText(Box, TEXT("mDescription")));
		if (Out.Title.IsEmpty()) Out.Title = CleanText(ReadText(Box, TEXT("mTitleObject")));
		if (Out.Body.IsEmpty()) Out.Body = CleanText(ReadText(Box, TEXT("mDescriptionObject")));
		// unknown kind of box: the texts of its text widgets, in order (first = title)
		if (Out.Title.IsEmpty() && Out.Body.IsEmpty() && Box->WidgetTree)
		{
			TArray<FString> Lines;
			Box->WidgetTree->ForEachWidget([&Lines](UWidget* W)
			{
				const FString S = StripTags(WidgetText(W).ToString());
				if (!S.IsEmpty()) Lines.Add(S);
			});
			if (Lines.Num() > 0)
			{
				Out.Title = FText::FromString(Lines[0]);
				Lines.RemoveAt(0);
				Out.Body = FText::FromString(FString::Join(Lines, TEXT("\n")));
			}
		}
		if (Out.Title.IsEmpty() && Out.Body.IsEmpty()) return false;
		if (Out.Title.IsEmpty()) { Out.Title = Out.Body; Out.Body = FText::GetEmpty(); }

		if (const FNumericProperty* Duration = FindFProperty<FNumericProperty>(Box->GetClass(), TEXT("mDuration")))
		{
			const double Seconds = Duration->IsFloatingPoint()
				? Duration->GetFloatingPointPropertyValue(Duration->ContainerPtrToValuePtr<void>(Box))
				: (double)Duration->GetSignedIntPropertyValue(Duration->ContainerPtrToValuePtr<void>(Box));
			if (Seconds >= 1.0 && Seconds <= 30.0) Out.Seconds = (float)Seconds;
		}
		ReadIcon(Box, Out.Icon);
		return true;
	}

	void SetGameWidgetHidden(UWidget* Widget, bool bHidden)
	{
		if (!Widget) return;
		const float Want = bHidden ? 0.f : 1.f;
		if (Widget->GetRenderOpacity() != Want) Widget->SetRenderOpacity(Want);
	}
}

void APTSubsystem::SetOwnNotices(bool bOn)
{
	Settings.bOwnNotices = bOn;
	Settings.Save();
	if (!bOn) StopNotices();
	else NoticeTimer = 0.f;
}

void APTSubsystem::StopNotices()
{
	SetGameWidgetHidden(NoticeContainer.Get(), false);
	SetGameWidgetHidden(NoticeAutosaveWidget.Get(), false);
	NoticeContainer.Reset();
	NoticeAutosaveWidget.Reset();
	NoticeGameUI.Reset();
	NoticeSeen.Reset();
	NoticeTries.Reset();
	if (AFGGameState* GS = NoticeGameState.Get())
	{
		GS->mOnAutoSaveTimeNotification.RemoveDynamic(this, &APTSubsystem::OnNoticeAutosaveTime);
		GS->mOnAutoSaveFinished.RemoveDynamic(this, &APTSubsystem::OnNoticeAutosaveFinished);
	}
	NoticeGameState.Reset();
	NoticeAutosaveAt = 0.0;
	if (Notices.IsValid()) Notices->ClearAll();
}

void APTSubsystem::TickNotices(float RealDelta)
{
	if (!Settings.bOwnNotices || !Notices.IsValid()) return;
	NoticeTimer -= RealDelta;
	if (NoticeTimer > 0.f) return;
	NoticeTimer = NoticePollEvery;

	if (NoticeAutosaveAt > 0.0) ShowAutosaveCountdown(); // only pushes when the shown second changes

	UWorld* World = GetWorld();
	// autosave: the game state tells when it comes and when it is done (also on a joined client)
	AFGGameState* GS = World ? World->GetGameState<AFGGameState>() : nullptr;
	if (GS && NoticeGameState.Get() != GS)
	{
		GS->mOnAutoSaveTimeNotification.AddUniqueDynamic(this, &APTSubsystem::OnNoticeAutosaveTime);
		GS->mOnAutoSaveFinished.AddUniqueDynamic(this, &APTSubsystem::OnNoticeAutosaveFinished);
		NoticeGameState = GS;
	}

	const AFGPlayerController* PC = Cast<AFGPlayerController>(GetLocalPC());
	UFGGameUI* GameUI = PC ? PC->GetGameUI() : nullptr;
	if (!GameUI) return;
	if (NoticeGameUI.Get() != GameUI)
	{
		// a new game UI (first time, after respawn): find its panel again
		NoticeGameUI = GameUI;
		NoticeSeen.Reset();
		NoticeTries.Reset();
		UWidget* Found = GameUI->WidgetTree ? GameUI->WidgetTree->FindWidget(NoticeContainerName) : nullptr;
		if (!Found) Found = Cast<UWidget>(ReadObject(GameUI, NoticeContainerName));
		NoticeContainer = Cast<UPanelWidget>(Found);
		UE_LOG(LogPioneerToolkit, Display, TEXT("Own notifications: game notification panel %s"), NoticeContainer.IsValid() ? TEXT("found") : TEXT("NOT found, the game shows its own"));
	}

	// the autosave box is made when it is needed: looked for on every poll
	if (UWidget* Autosave = Cast<UWidget>(ReadObject(GameUI, AutosaveWidgetName)))
	{
		NoticeAutosaveWidget = Autosave;
		SetGameWidgetHidden(Autosave, true);
	}

	UPanelWidget* Container = NoticeContainer.Get();
	if (!Container) return;
	SetGameWidgetHidden(Container, true);

	// boxes that left the panel (or were hidden) are forgotten: the game may reuse a box for a later message
	TSet<TWeakObjectPtr<UWidget>> Present;
	for (int32 i = 0; i < Container->GetChildrenCount(); ++i)
	{
		UWidget* Child = Container->GetChildAt(i);
		if (!Child || !Child->IsVisible()) continue;
		const TWeakObjectPtr<UWidget> Key(Child);
		Present.Add(Key);
		if (NoticeSeen.Contains(Key)) continue;

		const FString ClassName = Child->GetClass()->GetName();
		if (ClassName.Contains(TEXT("Autosave"))) { NoticeSeen.Add(Key); continue; } // the autosave toast comes from the game state events

		FPTNotice Notice;
		if (!ReadNotice(Child, Notice))
		{
			int32& Tries = NoticeTries.FindOrAdd(Key);
			if (++Tries < NoticeTextTries) continue; // texts may be set a moment later
			UE_LOG(LogPioneerToolkit, Display, TEXT("Own notifications: %s has no text, skipped"), *ClassName);
			NoticeSeen.Add(Key);
			continue;
		}
		NoticeSeen.Add(Key);
		NoticeTries.Remove(Key);
		// the list of the game's messages is not documented: the log collects what comes through here
		UE_LOG(LogPioneerToolkit, Display, TEXT("Game notification (%s): \"%s\" | \"%s\" | icon %s | %.0f s"), *ClassName,
			*Notice.Title.ToString(), *Notice.Body.ToString().Replace(TEXT("\n"), TEXT(" / ")),
			Notice.Icon.GetResourceObject() ? *Notice.Icon.GetResourceObject()->GetName() : TEXT("-"), Notice.Seconds);
		Notices->Push(Notice);
	}
	for (auto It = NoticeSeen.CreateIterator(); It; ++It) if (!Present.Contains(*It)) It.RemoveCurrent();
	for (auto It = NoticeTries.CreateIterator(); It; ++It) if (!Present.Contains(It->Key)) It.RemoveCurrent();
}

void APTSubsystem::ShowAutosaveCountdown()
{
	const int32 Left = FMath::Max(0, FMath::CeilToInt(NoticeAutosaveAt - FPlatformTime::Seconds()));
	if (Left == NoticeAutosaveShown) return;
	NoticeAutosaveShown = Left;
	FPTNotice Notice;
	Notice.Key = TEXT("Autosave");
	Notice.Title = LOCTEXT("NoticeAutosave", "Autosave");
	Notice.Body = Left > 0 ? FText::Format(LOCTEXT("NoticeAutosaveIn", "Saving in {0} seconds"), FText::AsNumber(Left))
		: LOCTEXT("NoticeAutosaveNow", "Saving...");
	Notice.Seconds = Left + 8.f; // stays until "Game saved" replaces it (or a while longer, if that never comes)
	Notices->Push(Notice);
}

void APTSubsystem::OnNoticeAutosaveTime(float TimeLeft)
{
	if (!Settings.bOwnNotices || !Notices.IsValid()) return;
	// the game sends this a few times before saving (e.g. 10 s, 5 s before): the toast counts down in between (TickNotices)
	NoticeAutosaveAt = FPlatformTime::Seconds() + FMath::Max(0.f, TimeLeft);
	NoticeAutosaveShown = -1;
	ShowAutosaveCountdown();
}

void APTSubsystem::OnNoticeAutosaveFinished()
{
	NoticeAutosaveAt = 0.0;
	if (!Settings.bOwnNotices || !Notices.IsValid()) return;
	FPTNotice Notice;
	Notice.Key = TEXT("Autosave");
	Notice.Title = LOCTEXT("NoticeAutosave", "Autosave");
	Notice.Body = LOCTEXT("NoticeAutosaveDone", "Game saved");
	Notice.Seconds = 4.f;
	Notices->Push(Notice);
}

#undef LOCTEXT_NAMESPACE
