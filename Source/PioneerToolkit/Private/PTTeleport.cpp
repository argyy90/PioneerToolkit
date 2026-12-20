// Saved teleport locations (order = menu list order), favorites (order = teleport bar order, new ones at the end) and "back to the last spot".

#include "PTSubsystem.h"
#include "PTLog.h"

#include "Dom/JsonObject.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

#include "FGCharacterPlayer.h"
#include "PTRemoteCallObject.h"
#include "PTSafeFile.h"

namespace
{
	FString TeleportFilePath()
	{
		return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("PioneerToolkit_Teleports.json"));
	}

	/** the file was there but could not be read: the empty list of this session is not written over it */
	bool GPTTeleportFileLocked = false;
}

void APTSubsystem::LoadTeleports()
{
	Teleports.Reset();
	FavoriteTeleports.Reset();
	NextTeleportId = 1;

	TSharedPtr<FJsonObject> Root;
	const PTSafeFile::EResult Loaded = PTSafeFile::LoadJsonObject(TeleportFilePath(), Root); // a broken file is kept as a copy
	GPTTeleportFileLocked = Loaded == PTSafeFile::EResult::Unreadable;
	if (Loaded != PTSafeFile::EResult::Ok) return;

	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (Root->TryGetArrayField(TEXT("locations"), List) && List)
	{
		for (const TSharedPtr<FJsonValue>& V : *List)
		{
			const TSharedPtr<FJsonObject>* O = nullptr;
			if (!V.IsValid() || !V->TryGetObject(O) || !O) continue;
			FPTTeleport T;
			double Id = 0, X = 0, Y = 0, Z = 0, Yaw = 0;
			(*O)->TryGetNumberField(TEXT("id"), Id);
			(*O)->TryGetStringField(TEXT("name"), T.Name);
			(*O)->TryGetNumberField(TEXT("x"), X);
			(*O)->TryGetNumberField(TEXT("y"), Y);
			(*O)->TryGetNumberField(TEXT("z"), Z);
			(*O)->TryGetNumberField(TEXT("yaw"), Yaw);
			T.Id = (int32)Id;
			T.Location = FVector(X, Y, Z);
			T.Yaw = (float)Yaw;
			if (T.Id <= 0) T.Id = NextTeleportId;
			NextTeleportId = FMath::Max(NextTeleportId, T.Id + 1);
			Teleports.Add(T);
		}
	}
	const TArray<TSharedPtr<FJsonValue>>* Favs = nullptr;
	if (Root->TryGetArrayField(TEXT("favorites"), Favs) && Favs)
	{
		for (const TSharedPtr<FJsonValue>& V : *Favs)
		{
			double Id = 0;
			if (V.IsValid() && V->TryGetNumber(Id) && Teleports.ContainsByPredicate([Id](const FPTTeleport& T) { return T.Id == (int32)Id; }))
			{
				FavoriteTeleports.AddUnique((int32)Id);
			}
		}
	}
	++TeleportRevision;
}

void APTSubsystem::SaveTeleports() const
{
	if (GPTTeleportFileLocked)
	{
		UE_LOG(LogPioneerToolkit, Warning, TEXT("Teleports: the file could not be read at the start, not saved (it would lose the saved locations)"));
		return;
	}
	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	TArray<TSharedPtr<FJsonValue>> List;
	for (const FPTTeleport& T : Teleports)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetNumberField(TEXT("id"), T.Id);
		O->SetStringField(TEXT("name"), T.Name);
		O->SetNumberField(TEXT("x"), T.Location.X);
		O->SetNumberField(TEXT("y"), T.Location.Y);
		O->SetNumberField(TEXT("z"), T.Location.Z);
		O->SetNumberField(TEXT("yaw"), T.Yaw);
		List.Add(MakeShared<FJsonValueObject>(O));
	}
	Root->SetArrayField(TEXT("locations"), List);
	TArray<TSharedPtr<FJsonValue>> Favs;
	for (const int32 Id : FavoriteTeleports) Favs.Add(MakeShared<FJsonValueNumber>(Id));
	Root->SetArrayField(TEXT("favorites"), Favs);

	FString Text;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Text);
	FJsonSerializer::Serialize(Root, Writer);
	PTSafeFile::SaveText(TeleportFilePath(), Text, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}

bool APTSubsystem::GetPlayerLocation(FVector& Out) const
{
	const AFGCharacterPlayer* Player = GetPlayer();
	if (!Player) return false;
	Out = Player->GetActorLocation();
	return true;
}

FText APTSubsystem::SaveCurrentLocation(const FString& InName)
{
	const AFGCharacterPlayer* Player = GetPlayer();
	if (!Player) return NSLOCTEXT("PioneerToolkit", "T_No_player", "No player");

	FPTTeleport T;
	T.Id = NextTeleportId++;
	T.Name = InName.TrimStartAndEnd();
	if (T.Name.IsEmpty())
	{
		// number = how many there are + 1 (not the internal id); skip numbers already used, so no name exists twice.
		// One pass over the list per try, only when saving: cheap.
		int32 Number = Teleports.Num() + 1;
		auto NameUsed = [this](const FString& Candidate) { return Teleports.ContainsByPredicate([&Candidate](const FPTTeleport& E) { return E.Name == Candidate; }); };
		while (NameUsed(FString::Printf(TEXT("Location %d"), Number))) ++Number;
		T.Name = FString::Printf(TEXT("Location %d"), Number);
	}
	T.Location = Player->GetActorLocation();
	const APlayerController* PC = GetLocalPC();
	T.Yaw = PC ? PC->GetControlRotation().Yaw : Player->GetActorRotation().Yaw;
	Teleports.Add(T);
	++TeleportRevision;
	SyncListWidgets();
	SaveTeleports();
	return FText::Format(NSLOCTEXT("PioneerToolkit", "T_Saved_N", "Saved: {0}"), FText::FromString(T.Name));
}

void APTSubsystem::RenameTeleport(int32 Id, const FString& NewName)
{
	const FString Name = NewName.TrimStartAndEnd();
	FPTTeleport* T = Teleports.FindByPredicate([Id](const FPTTeleport& E) { return E.Id == Id; });
	if (!T || Name.IsEmpty() || T->Name == Name) return;
	T->Name = Name;
	++TeleportRevision;
	SyncListWidgets();
	SaveTeleports();
}

void APTSubsystem::DeleteTeleport(int32 Id)
{
	Teleports.RemoveAll([Id](const FPTTeleport& E) { return E.Id == Id; });
	FavoriteTeleports.Remove(Id);
	++TeleportRevision;
	SyncListWidgets();
	SaveTeleports();
}

void APTSubsystem::ToggleFavoriteTeleport(int32 Id)
{
	if (FavoriteTeleports.Remove(Id) == 0) FavoriteTeleports.Add(Id);
	++TeleportRevision;
	SyncListWidgets();
	SaveTeleports();
}

TArray<int32> APTSubsystem::GetTeleportDisplayOrder() const
{
	TArray<int32> Order;
	Order.Reserve(Teleports.Num());
	for (const int32 Id : FavoriteTeleports)
	{
		if (Teleports.ContainsByPredicate([Id](const FPTTeleport& T) { return T.Id == Id; })) Order.Add(Id);
	}
	for (const FPTTeleport& T : Teleports)
	{
		if (!FavoriteTeleports.Contains(T.Id)) Order.Add(T.Id);
	}
	return Order;
}

void APTSubsystem::SetTeleportOrder(const TArray<int32>& DisplayOrder)
{
	if (DisplayOrder == GetTeleportDisplayOrder()) return;
	// locations in the new order (any not in it stay at the end), favorites in the order they appear
	TArray<FPTTeleport> Sorted;
	Sorted.Reserve(Teleports.Num());
	for (const int32 Id : DisplayOrder)
	{
		const int32 Index = Teleports.IndexOfByPredicate([Id](const FPTTeleport& T) { return T.Id == Id; });
		if (Index != INDEX_NONE && !Sorted.ContainsByPredicate([Id](const FPTTeleport& T) { return T.Id == Id; })) Sorted.Add(Teleports[Index]);
	}
	for (const FPTTeleport& T : Teleports)
	{
		if (!Sorted.ContainsByPredicate([&T](const FPTTeleport& E) { return E.Id == T.Id; })) Sorted.Add(T);
	}
	Teleports = MoveTemp(Sorted);
	TArray<int32> Favs;
	for (const FPTTeleport& T : Teleports)
	{
		if (FavoriteTeleports.Contains(T.Id)) Favs.Add(T.Id);
	}
	FavoriteTeleports = MoveTemp(Favs);
	++TeleportRevision;
	SyncListWidgets();
	SaveTeleports();
}

FText APTSubsystem::DoTeleport(const FVector& Location, float Yaw, const FString& What)
{
	// joined client: the server moves the player (else it pulls the player back); without the toolkit there, nothing
	UPTRemoteCallObject* Rco = GetServerRco();
	if (IsJoinedClient() && !Rco) return NoServerModText();
	if (BlockedByHost(EPTPerm::Teleport)) return NSLOCTEXT("PioneerToolkit", "PermDeniedTitle", "Turned off by the host");
	AFGCharacterPlayer* Player = GetPlayer();
	if (!Player) return NSLOCTEXT("PioneerToolkit", "T_No_player", "No player");

	const FVector Before = Player->GetActorLocation();
	APlayerController* PC = GetLocalPC();
	const float BeforeYaw = PC ? PC->GetControlRotation().Yaw : Player->GetActorRotation().Yaw;

	// no collision check: the spot was a valid standing spot when it was saved
	if (Rco) Rco->Server_Teleport(Location, Yaw); // the client moves right away too, so it feels instant
	if (!Player->TeleportTo(Location, FRotator(0.f, Yaw, 0.f), false, true))
	{
		return FText::Format(NSLOCTEXT("PioneerToolkit", "T_Teleport_failed_N", "Teleport failed: {0}"), FText::FromString(What));
	}
	if (UCharacterMovementComponent* Move = Player->GetCharacterMovement()) Move->StopMovementImmediately();
	if (PC)
	{
		FRotator Control = PC->GetControlRotation();
		Control.Yaw = Yaw;
		PC->SetControlRotation(Control);
	}

	TeleportBackLocation = Before;
	TeleportBackYaw = BeforeYaw;
	bHasTeleportBack = true;
	return FText::Format(NSLOCTEXT("PioneerToolkit", "T_Teleported_N", "Teleported: {0}"), FText::FromString(What));
}

FText APTSubsystem::TeleportToLocation(int32 Id)
{
	const FPTTeleport* T = Teleports.FindByPredicate([Id](const FPTTeleport& E) { return E.Id == Id; });
	if (!T) return NSLOCTEXT("PioneerToolkit", "T_Location_not_found", "Location not found");
	const FPTTeleport Copy = *T;
	return DoTeleport(Copy.Location, Copy.Yaw, Copy.Name);
}

FText APTSubsystem::TeleportBack()
{
	if (!bHasTeleportBack) return NSLOCTEXT("PioneerToolkit", "T_Nothing_to_go_back_to", "Nothing to go back to");
	return DoTeleport(TeleportBackLocation, TeleportBackYaw, TEXT("back"));
}
