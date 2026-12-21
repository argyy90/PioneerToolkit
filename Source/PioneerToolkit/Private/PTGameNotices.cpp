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
#include "PTCompat.h"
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
#include "UObject/UObjectHash.h"

#define LOCTEXT_NAMESPACE "PioneerToolkit"

namespace
{
	const FName NoticeContainerName(TEXT("mHUDNotificationContainer"));
	const FName AutosaveWidgetName(TEXT("mAutosaveNotificationWidget"));
	/** the unlock banner ("Milestone unlocked" with the new buildings / recipes listed under it), a widget of its own */
	const TCHAR* StingerClassPath = TEXT("/Game/FactoryGame/Interface/BPW_SchematicUnlockTitle.BPW_SchematicUnlockTitle_C");
	constexpr double StingerReadFor = 4.0; // s: the banner adds its lines one after another, the toast follows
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

	/** the editor's default text of a text widget nobody filled in */
	bool IsPlaceholder(const FText& Text)
	{
		const FString& S = Text.ToString();
		return S.Equals(TEXT("Text Block")) || S.Equals(TEXT("Rich Text Block"));
	}

	FText WidgetText(const UObject* Obj)
	{
		FText Text;
		if (const UTextBlock* Block = Cast<UTextBlock>(Obj)) Text = Block->GetText();
		else if (const URichTextBlock* Rich = Cast<URichTextBlock>(Obj)) Text = Rich->GetText();
		return IsPlaceholder(Text) ? FText::GetEmpty() : Text;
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
		if (!IconObj) IconObj = ReadObject(Box, TEXT("mIcon")); // unlock banner: its check mark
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
	for (const TPair<TWeakObjectPtr<UUserWidget>, FNoticeStinger>& Pair : NoticeStingers) SetGameWidgetHidden(Pair.Key.Get(), false);
	NoticeStingers.Reset();
	if (Notices.IsValid()) { Notices->SetPlacing(false); Notices->ClearAll(); }
}

void APTSubsystem::TickNotices(float RealDelta)
{
	if (!Settings.bOwnNotices || !Notices.IsValid()) return;
	NoticeTimer -= RealDelta;
	const bool bPoll = NoticeTimer <= 0.f;
	if (bPoll) NoticeTimer = NoticePollEvery;
	TickNoticeStingers(bPoll); // every frame: an unlock banner is hidden before it is ever drawn
	if (!bPoll) return;

	if (NoticeAutosaveAt > 0.0) ShowAutosaveCountdown(); // only pushes when the shown second changes

	UWorld* World = GetWorld();
	// autosave: the game state tells when it comes and when it is done (also on a joined client)
	AFGGameState* GS = World ? World->GetGameState<AFGGameState>() : nullptr;
	if (GS && NoticeGameState.Get() != GS && PTCompat::IsOn(EPTCompat::Notices))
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

bool APTSubsystem::IsPlacingNotices() const
{
	return Notices.IsValid() && Notices->IsPlacing();
}

void APTSubsystem::SetPlacingNotices(bool bOn)
{
	if (Notices.IsValid()) Notices->SetPlacing(bOn);
}

void APTSubsystem::TickNoticeStingers(bool bPoll)
{
	if (!bNoticeStingerClassLoaded)
	{
		bNoticeStingerClassLoaded = true;
		NoticeStingerClass = StaticLoadClass(UUserWidget::StaticClass(), nullptr, StingerClassPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		UE_LOG(LogPioneerToolkit, Display, TEXT("Own notifications: unlock banner %s"), NoticeStingerClass.IsValid() ? TEXT("found") : TEXT("NOT found, the game shows its own"));
	}
	UClass* Class = NoticeStingerClass.Get();
	if (!Class) return;

	TArray<UObject*> Found;
	GetObjectsOfClass(Class, Found, true);
	const double Now = FPlatformTime::Seconds();
	for (UObject* Obj : Found)
	{
		UUserWidget* Banner = Cast<UUserWidget>(Obj);
		if (!Banner || Banner->HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject) || Banner->GetWorld() != GetWorld()) continue;
		const TWeakObjectPtr<UUserWidget> Key(Banner);
		if (!Banner->GetCachedWidget().IsValid() || !Banner->IsVisible())
		{
			NoticeStingers.Remove(Key); // shown again later = a new unlock
			continue;
		}
		// hidden the same way as the panel: opacity only, its timers and animations still run and take it down
		SetGameWidgetHidden(Banner, true);
		if (!bPoll) continue;

		UObject* Schematic = ReadObject(Banner, TEXT("mSchematic"));
		if (!Schematic) continue; // the banner waits empty (placeholder texts) until the game gives it an unlock
		FNoticeStinger* State = NoticeStingers.Find(Key);
		if (!State || State->Schematic.Get() != Schematic)
		{
			State = &NoticeStingers.Add(Key);
			State->Schematic = Schematic;
			State->Since = Now;
			State->Lines = 0;
			State->Key = FName(*FString::Printf(TEXT("Unlock_%u_%s"), Banner->GetUniqueID(), Schematic ? *Schematic->GetName() : TEXT("")));
		}
		if (Now - State->Since > StingerReadFor) continue;

		// the lines it shows right now, in order ("Milestone unlocked", the name, "New buildings", ...)
		TArray<FString> Lines;
		if (Banner->WidgetTree)
		{
			Banner->WidgetTree->ForEachWidget([&Lines](UWidget* W)
			{
				if (!W->IsVisible()) return;
				const FString S = StripTags(WidgetText(W).ToString());
				if (!S.IsEmpty() && (Lines.Num() == 0 || Lines.Last() != S)) Lines.Add(S);
			});
			// lines inside the unlock rows (widgets of their own, listed in its unlock list)
			if (UPanelWidget* List = Cast<UPanelWidget>(ReadObject(Banner, TEXT("mUnlocksList"))))
			{
				for (int32 i = 0; i < List->GetChildrenCount(); ++i)
				{
					UUserWidget* Row = Cast<UUserWidget>(List->GetChildAt(i));
					if (!Row || !Row->IsVisible() || !Row->WidgetTree) continue;
					Row->WidgetTree->ForEachWidget([&Lines](UWidget* W)
					{
						if (!W->IsVisible()) return;
						const FString S = StripTags(WidgetText(W).ToString());
						if (!S.IsEmpty() && !Lines.Contains(S)) Lines.Add(S);
					});
				}
			}
		}
		if (Lines.Num() == 0 || Lines.Num() == State->Lines) continue;
		State->Lines = Lines.Num();

		FPTNotice Notice;
		Notice.Key = State->Key; // more lines later: the same toast gets them
		Notice.Title = FText::FromString(Lines[0]);
		Lines.RemoveAt(0);
		Notice.Body = FText::FromString(FString::Join(Lines, TEXT("\n")));
		Notice.Seconds = 8.f;
		ReadIcon(Banner, Notice.Icon);
		UE_LOG(LogPioneerToolkit, Display, TEXT("Game unlock banner (%s): \"%s\" | \"%s\""), Schematic ? *Schematic->GetName() : TEXT("-"),
			*Notice.Title.ToString(), *Notice.Body.ToString().Replace(TEXT("\n"), TEXT(" / ")));
		Notices->Push(Notice);
	}
	for (auto It = NoticeStingers.CreateIterator(); It; ++It) if (!It->Key.IsValid()) It.RemoveCurrent();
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
