// Toolkit chat: own chat window (SPTChat) with input history, the game's chat window is hidden while it is active.
// Messages still go through the game (AFGPlayerController::EnterChatMessage), so SML commands and !fly keep working.

#include "PTSubsystem.h"
#include "PTPerf.h"
#include "PTLog.h"
#include "PTGameAccess.h"

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/UObjectHash.h"
#include "Widgets/SWeakWidget.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

#include "FGChatManager.h"
#include "FGPlayerController.h"
#include "UI/FGGameUI.h"
#include "FGPlayerController.h"
#include "UI/SPTChat.h"
#include "PTSafeFile.h"

extern bool GPTOwnChatActive; // PTGameAccess.cpp

namespace
{
	const TCHAR* GameChatWindowPath = TEXT("/Game/FactoryGame/Interface/UI/InGame/Chat/Widget_ChatWindow.Widget_ChatWindow_C");
	constexpr int32 MaxChatLines = 200;
	constexpr int32 MaxHistory = 10;

	FString ChatHistoryPath()
	{
		return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("PioneerToolkit_ChatHistory.txt"));
	}

	/** Removes rich text tags like <PlayerName/> or <Highlight>..</> */
	FString StripTags(const FString& In, const FString& Sender)
	{
		FString Text = In.Replace(TEXT("<PlayerName/>"), *Sender);
		FString Out;
		Out.Reserve(Text.Len());
		for (int32 i = 0; i < Text.Len(); ++i)
		{
			if (Text[i] == TEXT('<') && i + 1 < Text.Len() && (FChar::IsAlpha(Text[i + 1]) || Text[i + 1] == TEXT('/')))
			{
				const int32 Close = Text.Find(TEXT(">"), ESearchCase::CaseSensitive, ESearchDir::FromStart, i);
				const int32 NextOpen = Text.Find(TEXT("<"), ESearchCase::CaseSensitive, ESearchDir::FromStart, i + 1);
				if (Close != INDEX_NONE && Close - i < 60 && (NextOpen == INDEX_NONE || NextOpen > Close))
				{
					i = Close;
					continue;
				}
			}
			Out.AppendChar(Text[i]);
		}
		return Out;
	}

	/** Enter while playing opens our chat instead of the game's one */
	class FPTChatInputProcessor : public IInputProcessor
	{
	public:
		explicit FPTChatInputProcessor(APTSubsystem* InOwner) : Owner(InOwner) {}

		virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override {}

		virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent) override
		{
			if (InKeyEvent.IsRepeat()) return false;
			APTSubsystem* S = Owner.Get();
			if (!S || InKeyEvent.GetKey() != S->GetSettings().ChatKey) return false;
			return S->TryOpenChatFromKey();
		}

		virtual const TCHAR* GetDebugName() const override { return TEXT("PioneerToolkitChat"); }

	private:
		TWeakObjectPtr<APTSubsystem> Owner;
	};
}

bool APTSubsystem::TryOpenChatFromKey()
{
	if (!Settings.bOwnChat || bChatOpen || bMenuOpen || !ChatWidget.IsValid()) return false;
	APlayerController* PC = GetLocalPC();
	if (!PC || PC->ShouldShowMouseCursor()) return false;
	// an ADA message is playing: Enter is its "Skip" key, leave it to the game
	if (AFGPlayerController* FGPC = Cast<AFGPlayerController>(PC))
	{
		if (UFGGameUI* GameUI = FGPC->GetGameUI())
		{
			if (GameUI->GetActiveAudioMessage()) return false;
		}
	}
	// only while playing: the game viewport has the keyboard (no window, no text field)
	FSlateApplication& App = FSlateApplication::Get();
	const TSharedPtr<SWidget> Focused = App.GetKeyboardFocusedWidget();
	if (Focused.IsValid() && Focused->GetType() != FName(TEXT("SViewport"))) return false;
	OpenChat();
	return true;
}

void APTSubsystem::OpenChat()
{
	APlayerController* PC = GetLocalPC();
	if (!PC || !ChatWidget.IsValid() || bChatOpen) return;
	bChatOpen = true;
	ChatWidget->SetOpen(true);

	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(ChatWidget->GetInput());
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	PC->SetInputMode(Mode);
	PC->SetShowMouseCursor(true);
	ChatWidget->FocusInput();
}

void APTSubsystem::CloseChat()
{
	if (!bChatOpen) return;
	bChatOpen = false;
	if (ChatWidget.IsValid()) ChatWidget->SetOpen(false);

	if (APlayerController* PC = GetLocalPC())
	{
		PC->SetInputMode(FInputModeGameOnly());
		PC->SetShowMouseCursor(false);
	}
	if (FSlateApplication::IsInitialized()) FSlateApplication::Get().SetAllUserFocusToGameViewport();
}

void APTSubsystem::TickChatFocus()
{
	if (!bChatOpen || !ChatWidget.IsValid() || !FSlateApplication::IsInitialized()) return;
	if (ChatWidget->HasAnyUserFocusOrFocusedDescendants()) return;

	FSlateApplication& App = FSlateApplication::Get();
	const TSharedPtr<SWidget> Focused = App.GetKeyboardFocusedWidget();
	if (App.AnyMenusVisible())
	{
		// a popup menu (e.g. a right click menu) has the focus: close it and keep the chat
		App.DismissAllMenus();
		ChatWidget->FocusInput();
	}
	else if (!Focused.IsValid() || Focused->GetType() == FName(TEXT("SViewport")))
	{
		ChatWidget->FocusInput(); // e.g. after a click into the message list
	}
	else
	{
		// a game window took over: close without touching its input mode
		bChatOpen = false;
		ChatWidget->SetOpen(false);
	}
}

void APTSubsystem::SendChat(const FString& InText)
{
	const FString Text = InText.TrimStartAndEnd();
	if (Text.IsEmpty()) return;

	if (ChatHistory.Num() == 0 || ChatHistory.Last() != Text)
	{
		ChatHistory.Remove(Text); // the same line only once, newest at the end
		ChatHistory.Add(Text);
		while (ChatHistory.Num() > MaxHistory) ChatHistory.RemoveAt(0);
		SaveChatHistory();
	}

	FPTGameAccess::EnterChatMessage(Cast<AFGPlayerController>(GetLocalPC()), Text);
}


void APTSubsystem::LoadChatHistory()
{
	ChatHistory.Reset();
	FFileHelper::LoadFileToStringArray(ChatHistory, *ChatHistoryPath());
	ChatHistory.RemoveAll([](const FString& Line) { return Line.TrimStartAndEnd().IsEmpty(); });
	while (ChatHistory.Num() > MaxHistory) ChatHistory.RemoveAt(0);
}

void APTSubsystem::SaveChatHistory() const
{
	FFileHelper::SaveStringArrayToFile(ChatHistory, *ChatHistoryPath(), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}

namespace
{
	FString ChatLogPath()
	{
		return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("PioneerToolkit_ChatLog.json"));
	}
}

void APTSubsystem::LoadChatLog()
{
	if (!Settings.bChatSaveLog) return;
	FString Text;
	if (PTSafeFile::LoadText(ChatLogPath(), Text) != PTSafeFile::EResult::Ok) return;
	TArray<TSharedPtr<FJsonValue>> List;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), List))
	{
		PTSafeFile::KeepBroken(ChatLogPath());
		return;
	}
	for (const TSharedPtr<FJsonValue>& V : List)
	{
		const TSharedPtr<FJsonObject>* O = nullptr;
		if (!V.IsValid() || !V->TryGetObject(O) || !O) continue;
		FPTChatLine Line;
		FString Sender, Body, Color;
		(*O)->TryGetStringField(TEXT("sender"), Sender);
		(*O)->TryGetStringField(TEXT("text"), Body);
		(*O)->TryGetStringField(TEXT("time"), Line.TimeText);
		(*O)->TryGetStringField(TEXT("color"), Color);
		(*O)->TryGetBoolField(TEXT("system"), Line.bSystem);
		Line.Sender = FText::FromString(Sender);
		Line.Text = FText::FromString(Body);
		Line.SenderColor = Color.IsEmpty() ? FLinearColor::White : FLinearColor(FColor::FromHex(Color));
		Line.Arrival = -1000.0; // old: never shown in the closed chat
		ChatLines.Add(Line);
	}
	++ChatRevision;
	ChatLogSavedRevision = ChatRevision;
}

void APTSubsystem::SaveChatLog()
{
	PTPerf::FScope PerfScope(PTPerf::ChatSave);
	if (!Settings.bChatSaveLog || ChatLogSavedRevision == ChatRevision) return;
	const int32 Revision = ChatRevision;
	TArray<TSharedPtr<FJsonValue>> List;
	const int32 First = FMath::Max(0, ChatLines.Num() - 100); // the last 100 lines
	for (int32 i = First; i < ChatLines.Num(); ++i)
	{
		const FPTChatLine& Line = ChatLines[i];
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("sender"), Line.Sender.ToString());
		O->SetStringField(TEXT("text"), Line.Text.ToString());
		O->SetStringField(TEXT("time"), Line.TimeText);
		O->SetStringField(TEXT("color"), Line.SenderColor.ToFColor(true).ToHex());
		O->SetBoolField(TEXT("system"), Line.bSystem);
		List.Add(MakeShared<FJsonValueObject>(O));
	}
	FString Text;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Text);
	FJsonSerializer::Serialize(List, Writer);
	// only counts as saved once it is on disk: a failed write is tried again with the next save
	if (PTSafeFile::SaveText(ChatLogPath(), Text, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) ChatLogSavedRevision = Revision;
}

void APTSubsystem::SetOwnChat(bool bEnable)
{
	Settings.bOwnChat = bEnable;
	Settings.Save();
	if (!bEnable) CloseChat();
	UpdateGameChatVisibility();
}

void APTSubsystem::SyncChatLines()
{
	PTPerf::FScope PerfScope(PTPerf::ChatSync);
	AFGChatManager* Chat = AFGChatManager::Get(GetWorld());
	if (!Chat) return;

	TArray<FChatMessageStruct> Messages;
	Chat->GetReceivedChatMessages(Messages);
	Messages.StableSort([](const FChatMessageStruct& A, const FChatMessageStruct& B) { return A.ServerTimeStamp < B.ServerTimeStamp; });

	const bool bFirst = ChatShownTimestamp < 0.f;
	const double Now = FPlatformTime::Seconds();
	bool bChanged = false;
	for (const FChatMessageStruct& Msg : Messages)
	{
		if (!bFirst && Msg.ServerTimeStamp <= ChatShownTimestamp) continue;
		ChatShownTimestamp = FMath::Max(ChatShownTimestamp, Msg.ServerTimeStamp);

		FPTChatLine Line;
		Line.bSystem = Msg.MessageType != EFGChatMessageType::CMT_PlayerMessage;
		Line.Sender = Msg.MessageType == EFGChatMessageType::CMT_AdaMessage ? FText::FromString(TEXT("ADA")) : Msg.MessageSender;
		Line.SenderColor = Msg.MessageType == EFGChatMessageType::CMT_AdaMessage ? FLinearColor(1.f, 0.55f, 0.15f) : Msg.MessageSenderColor;
		Line.Text = FText::FromString(StripTags(Msg.MessageText.ToString(), Msg.MessageSender.ToString()));
		Line.TimeText = bFirst ? FString() : FDateTime::Now().ToString(TEXT("%H:%M"));
		Line.Arrival = bFirst ? -1000.0 : Now;

		// local copy + broadcast of the same message: show it once
		if (!bFirst && ChatLines.Num() > 0)
		{
			const FPTChatLine& Last = ChatLines.Last();
			if (Now - Last.Arrival < 2.0 && Last.Text.EqualTo(Line.Text) && Last.Sender.EqualTo(Line.Sender)) continue;
		}

		ChatLines.Add(Line);
		bChanged = true;
	}
	if (bFirst && ChatShownTimestamp < 0.f) ChatShownTimestamp = 0.f;

	if (ChatLines.Num() > MaxChatLines) ChatLines.RemoveAt(0, ChatLines.Num() - MaxChatLines);
	if (bChanged) ++ChatRevision;
}

void APTSubsystem::UpdateGameChatVisibility()
{
	PTPerf::FScope PerfScope(PTPerf::GameChat);
	// every 0.5 s: find the game's chat window(s); hiding itself happens every frame in EnforceGameChatHidden
	if (!GameChatWindowClass)
	{
		GameChatWindowClass = StaticLoadClass(UUserWidget::StaticClass(), nullptr, GameChatWindowPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!GameChatWindowClass) return;
	}
	GameChatWindows.Reset();
	TArray<UObject*> Found;
	GetObjectsOfClass(GameChatWindowClass, Found, true);
	for (UObject* Obj : Found)
	{
		UUserWidget* Widget = Cast<UUserWidget>(Obj);
		if (!Widget || Widget->HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject) || Widget->GetWorld() != GetWorld()) continue;
		GameChatWindows.Add(Widget);
		if (!bHasGameChatLayout) ReadGameChatLayout(Widget);
	}
	EnforceGameChatHidden();
}

void APTSubsystem::ReadGameChatLayout(UUserWidget* Widget)
{
	// the window itself in a canvas of the HUD, or (added to the viewport directly) the first canvas child of its own root
	UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Widget->Slot);
	if (!CanvasSlot && Widget->WidgetTree)
	{
		if (UCanvasPanel* Root = Cast<UCanvasPanel>(Widget->WidgetTree->RootWidget))
		{
			for (int32 i = 0; i < Root->GetChildrenCount() && !CanvasSlot; ++i)
			{
				if (UWidget* Child = Root->GetChildAt(i)) CanvasSlot = Cast<UCanvasPanelSlot>(Child->Slot);
			}
		}
	}
	if (!CanvasSlot)
	{
		if (!bLoggedGameChatLayout)
		{
			bLoggedGameChatLayout = true;
			UE_LOG(LogPioneerToolkit, Display, TEXT("Chat: game chat window has no canvas slot (slot %s)"), Widget->Slot ? *Widget->Slot->GetClass()->GetName() : TEXT("none"));
		}
		return;
	}
	const FAnchorData Layout = CanvasSlot->GetLayout();
	GameChatAnchorMin = FVector2D(Layout.Anchors.Minimum);
	GameChatAnchorMax = FVector2D(Layout.Anchors.Maximum);
	GameChatAlignment = FVector2D(Layout.Alignment);
	GameChatOffsets = Layout.Offsets;
	bHasGameChatLayout = true;
}

bool APTSubsystem::GetGameChatRect(const FVector2D& Screen, FVector2D& OutPos, FVector2D& OutSize) const
{
	if (!bHasGameChatLayout) return false;
	auto Axis = [](double Screen, double AMin, double AMax, double Align, double OffA, double OffB, double& OutP, double& OutS)
	{
		if (FMath::IsNearlyEqual(AMin, AMax))
		{
			OutS = OffB; // width / height
			OutP = AMin * Screen + OffA - Align * OutS;
		}
		else
		{
			OutP = AMin * Screen + OffA;
			OutS = AMax * Screen - OffB - OutP;
		}
	};
	double PX, SX, PY, SY;
	Axis(Screen.X, GameChatAnchorMin.X, GameChatAnchorMax.X, GameChatAlignment.X, GameChatOffsets.Left, GameChatOffsets.Right, PX, SX);
	Axis(Screen.Y, GameChatAnchorMin.Y, GameChatAnchorMax.Y, GameChatAlignment.Y, GameChatOffsets.Top, GameChatOffsets.Bottom, PY, SY);
	OutPos = FVector2D(PX, PY);
	OutSize = FVector2D(FMath::Max(0.0, SX), FMath::Max(0.0, SY));
	return true;
}

void APTSubsystem::UpdateChatPreviewLayer()
{
	// preview only while the menu is open; the chat goes above the menu then
	if (!bMenuOpen || !Settings.bOwnChat) bChatPreview = false;
	const bool bWantTop = bChatPreview;
	if (bWantTop == bChatOnTop || !ChatContainer.IsValid()) return;
	UWorld* World = GetWorld();
	UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
	if (!Viewport) return;
	Viewport->RemoveViewportWidgetContent(ChatContainer.ToSharedRef());
	AddOverlay(Viewport, ChatContainer.ToSharedRef(), bWantTop ? 1005 : 940);
	bChatOnTop = bWantTop;
}

void APTSubsystem::EnforceGameChatHidden()
{
	PTPerf::FScope PerfScope(PTPerf::GameChat);
	const bool bHide = Settings.bOwnChat;
	GPTOwnChatActive = bHide; // the game's chat key is blocked while our chat replaces it
	if (!bHide && !bGameChatHidden) return;

	for (const TWeakObjectPtr<UUserWidget>& Weak : GameChatWindows)
	{
		UUserWidget* Widget = Weak.Get();
		if (!Widget) continue;
		if (bHide)
		{
			// the game shows its window again for every new message: invisible and transparent, checked every frame
			if (Widget->GetRenderOpacity() != 0.f) Widget->SetRenderOpacity(0.f);
			if (Widget->GetVisibility() != ESlateVisibility::Collapsed) Widget->SetVisibility(ESlateVisibility::Collapsed);
			// the game opened its own (hidden) chat, e.g. the Enter that confirmed a value in a machine window also
			// reached the game's chat key: its invisible input line had the keyboard and nothing else worked.
			// Give the input back to the game.
			if (!bChatOpen && Widget->HasFocusedDescendants())
			{
				if (APlayerController* PC = GetLocalPC())
				{
					PC->SetInputMode(FInputModeGameOnly());
					PC->SetShowMouseCursor(false);
				}
				if (FSlateApplication::IsInitialized()) FSlateApplication::Get().SetAllUserFocusToGameViewport();
				UE_LOG(LogPioneerToolkit, Display, TEXT("Chat: the game's hidden chat took the keyboard, input given back to the game"));
			}
		}
		else
		{
			Widget->SetRenderOpacity(1.f);
			Widget->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		}
	}
	bGameChatHidden = bHide;
}

// ---- called from CreateHud / RemoveHud / Tick (PTSubsystem.cpp)

void PT_CreateChat(APTSubsystem* Self, UGameViewportClient* Viewport, TSharedPtr<SPTChat>& OutWidget, TSharedPtr<SWidget>& OutContainer, TSharedPtr<IInputProcessor>& OutProcessor)
{
	SAssignNew(OutWidget, SPTChat).Subsystem(Self);
	OutContainer = SNew(SWeakWidget).PossiblyNullContent(OutWidget.ToSharedRef());
	Self->AddOverlay(Viewport, OutContainer.ToSharedRef(), 940);

	if (FSlateApplication::IsInitialized() && !OutProcessor.IsValid())
	{
		OutProcessor = MakeShared<FPTChatInputProcessor>(Self);
		FSlateApplication::Get().RegisterInputPreProcessor(OutProcessor);
	}
}
