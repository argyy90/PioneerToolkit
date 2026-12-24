// "Machine inspect" (2.0.1, Display page): a small window on the HUD with the numbers of the machine the player looks at
// (efficiency, clock speed, power, input, output, status). Window: UI/SPTInspect, its options: SPTMenu_Display.
//
// While it is switched on, it looks about 7 times a second which machine that is (no trace needed when
// the game offers one to open) and reads that one machine 2 to 3 times a second. Other machines are never looked at.
// Switched off, only the switch itself is checked. Only public getters
// of the game are used, nothing is written.
// The rates are what the machine does at its clock speed (like the game's machine window), not multiplied by the efficiency.
// Multiplayer: the game sends clock speed, efficiency, ... only to players with the machine's window open. A joined client
// asks the server (UPTRemoteCallObject::Server_RequestInspect); without the toolkit there only names and status are shown.
#include "PTSubsystem.h"
#include "PTCompat.h"
#include "PTGameAccess.h"
#include "PTInspectData.h"
#include "PTRemoteCallObject.h"
#include "UI/PTStyle.h"
#include "UI/SPTInspect.h"
#include "UI/SPTMenu.h"

#include "AbstractInstanceManager.h"
#include "Buildables/FGBuildableFactory.h"
#include "Buildables/FGBuildableGenerator.h"
#include "Buildables/FGBuildableGeneratorFuel.h"
#include "Buildables/FGBuildableGeneratorGeoThermal.h"
#include "Buildables/FGBuildableManufacturer.h"
#include "Buildables/FGBuildableResourceExtractor.h"
#include "Buildables/FGBuildableResourceExtractorBase.h"
#include "CollisionQueryParams.h"
#include "Engine/HitResult.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "FGCharacterPlayer.h"
#include "FGInventoryComponent.h"
#include "FGPowerInfoComponent.h"
#include "FGRecipe.h"
#include "GameFramework/PlayerController.h"
#include "Resources/FGExtractableResourceInterface.h"
#include "Resources/FGItemDescriptor.h"
#include "Resources/FGItemDescriptorNuclearFuel.h"
#include "Resources/FGResourceDescriptor.h"

#define LOCTEXT_NAMESPACE "PioneerToolkit"

namespace
{
	constexpr float InspectEvery = 0.15f;       // s between two looks
	constexpr double InspectRefresh = 0.4;      // s between two readings of the same machine
	constexpr double InspectKeep = 0.3;         // s the window stays when the look slips off the machine
	constexpr double InspectAskEvery = 0.5;     // s: a joined client asks the server
	constexpr double InspectAnswerGap = 0.2;    // s: the server answers one player at most this often
	constexpr float InspectReach = 4000.f;       // cm, at least (farther when the game lets the player open machines from farther)

	/** joined client: the server's last answer */
	TWeakObjectPtr<AFGBuildableFactory> GInspectFor;
	FPTInspectValues GInspectAnswer;
	bool GInspectAnswerNew = false;

	bool IsInspectable(const AActor* Actor)
	{
		return Actor && (Actor->IsA<AFGBuildableManufacturer>() || Actor->IsA<AFGBuildableResourceExtractorBase>() || Actor->IsA<AFGBuildableGenerator>());
	}

	AFGBuildableFactory* FindLookedAtMachine(const AFGCharacterPlayer* Player)
	{
		// "Press E to configure ...": what the game offers to open is always shown
		AActor* Usable = Player->GetBestUsableActor();
		if (IsInspectable(Usable)) return Cast<AFGBuildableFactory>(Usable);
		const UWorld* World = Player->GetWorld();
		if (!World) return nullptr;
		const FVector From = Player->GetCameraComponentWorldLocation();
		const FVector To = From + Player->GetCameraComponentForwardVector() * FMath::Max(InspectReach, Player->GetUseDistance()); // hoverpack: the game's distance is larger
		const FCollisionQueryParams Params(FName(TEXT("PTInspect")), false, Player);
		// the build gun channel too: on a joined client some buildings are only hit on it (see PTMassUpgrade::FindTarget)
		for (const ECollisionChannel Channel : { ECC_Visibility, ECC_GameTraceChannel5 })
		{
			FHitResult Hit;
			if (!World->LineTraceSingleByChannel(Hit, From, To, Channel, Params)) continue;
			AActor* Actor = Hit.GetActor();
			if (AAbstractInstanceManager* Instances = Cast<AAbstractInstanceManager>(Actor))
			{
				FInstanceHandle Handle;
				Actor = Instances->ResolveHit(Hit, Handle) ? Handle.GetOwner() : nullptr;
			}
			if (IsInspectable(Actor)) return Cast<AFGBuildableFactory>(Actor);
		}
		return nullptr;
	}

	bool IsFluid(TSubclassOf<UFGItemDescriptor> Item)
	{
		const EResourceForm Form = UFGItemDescriptor::GetForm(Item);
		return Form == EResourceForm::RF_LIQUID || Form == EResourceForm::RF_GAS;
	}

	/** the game counts fluids in liters, players in m³ */
	float ToShownAmount(TSubclassOf<UFGItemDescriptor> Item, float Amount) { return IsFluid(Item) ? Amount / 1000.f : Amount; }

	EPTInspectStatus ReadStatus(const AFGBuildableFactory* Machine)
	{
		if (Machine->IsProductionPaused()) return EPTInspectStatus::Standby;
		const AFGBuildableManufacturer* Maker = Cast<AFGBuildableManufacturer>(Machine);
		if (Maker && !Maker->GetCurrentRecipe()) return EPTInspectStatus::NoRecipe;
		if (Machine->IsProducing()) return EPTInspectStatus::Running;
		if (const AFGBuildableGenerator* Generator = Cast<AFGBuildableGenerator>(Machine))
		{
			const AFGBuildableGeneratorFuel* Burner = Cast<AFGBuildableGeneratorFuel>(Generator);
			if (Burner && !Burner->HasFuel()) return EPTInspectStatus::NoFuel;
			if (Burner && Burner->GetRequiresSupplementalResource() && !Burner->HasSupplementalResource()) return EPTInspectStatus::NoSupplement;
			return EPTInspectStatus::Idle;
		}
		if (Machine->RunsOnPower() && !Machine->HasPower()) return EPTInspectStatus::NoPower;
		if (Maker)
		{
			const UFGInventoryComponent* Input = Maker->GetInputInventory();
			if (!Input) return EPTInspectStatus::Idle;
			for (const FItemAmount& Item : UFGRecipe::GetIngredients(Maker, Maker->GetCurrentRecipe()))
			{
				if (Input->GetNumItems(Item.ItemClass) < Item.Amount) return EPTInspectStatus::MissingInput;
			}
			// everything there, power on, still standing: nowhere to put the products
			const UFGInventoryComponent* Output = Maker->GetOutputInventory();
			return Output && !Output->IsEmpty() ? EPTInspectStatus::OutputFull : EPTInspectStatus::Idle;
		}
		if (const AFGBuildableResourceExtractorBase* Extractor = Cast<AFGBuildableResourceExtractorBase>(Machine))
		{
			const UFGInventoryComponent* Output = Extractor->GetOutputInventory();
			if (Output && !Output->IsEmpty()) return EPTInspectStatus::OutputFull;
		}
		return EPTInspectStatus::Idle;
	}

	/** only right where the world is owned (single player, host, dedicated server) */
	void ReadValues(const AFGBuildableFactory* Machine, FPTInspectValues& Out)
	{
		Out = FPTInspectValues();
		Out.Status = (uint8)ReadStatus(Machine);
		if (Machine->GetCanChangePotential()) Out.Clock = Machine->GetCurrentPotential();
		if (const AFGBuildableGenerator* Generator = Cast<AFGBuildableGenerator>(Machine))
		{
			if (Generator->IsA<AFGBuildableGeneratorGeoThermal>())
			{
				// its power goes up and down by itself: what it makes right now
				const UFGPowerInfoComponent* Info = Generator->GetPowerInfo();
				Out.Power = Info ? Info->GetBaseProduction() : Generator->GetPowerProductionCapacity();
				Out.Clock = -1.f;
				return;
			}
			Out.Power = Generator->GetPowerProductionCapacity();
			if (const AFGBuildableGeneratorFuel* Burner = Cast<AFGBuildableGeneratorFuel>(Generator))
			{
				Out.Fuel = Burner->GetCurrentFuelClass();
				const float Energy = Out.Fuel ? UFGItemDescriptor::GetEnergyValue(Out.Fuel) : 0.f; // MJ per unit
				if (Energy > 0.f) Out.FuelPerMinute = ToShownAmount(Out.Fuel, Out.Power * 60.f / Energy);
				if (Burner->GetRequiresSupplementalResource()) Out.SupplementPerMinute = Burner->GetSupplementalConsumptionRateMaximum() * 60.f;
			}
			return;
		}
		Out.Efficiency = Machine->GetProductivity();
		Out.Boost = Machine->GetCurrentProductionBoost();
		if (Machine->RunsOnPower()) Out.Power = Machine->GetProducingPowerConsumption();
		if (const AFGBuildableResourceExtractor* Extractor = Cast<AFGBuildableResourceExtractor>(Machine)) Out.ExtractPerMinute = Extractor->GetExtractionPerMinute();
	}

	FText InspectNumber(float Value)
	{
		FNumberFormattingOptions Options;
		Options.MaximumFractionalDigits = FMath::Abs(Value) < 10.f ? 2 : 1;
		return FText::AsNumber(Value, &Options);
	}

	FText InspectPercent(float Value)
	{
		FNumberFormattingOptions Options;
		Options.MaximumFractionalDigits = 1;
		return FText::Format(LOCTEXT("InspectPercent", "{0} %"), FText::AsNumber(Value * 100.f, &Options));
	}

	FText InspectPower(float Mw) { return FText::Format(LOCTEXT("InspectMegawatt", "{0} MW"), InspectNumber(Mw)); }

	/** PerMinute < 0: not known */
	FText InspectRate(float PerMinute, bool bFluid)
	{
		if (PerMinute < 0.f) return FText::FromString(TEXT("-"));
		return FText::Format(bFluid ? LOCTEXT("InspectFluidRate", "{0} m³ / min") : LOCTEXT("InspectRate", "{0} / min"), InspectNumber(PerMinute));
	}

	void AddItem(TArray<FPTInspectView::FLine>& Lines, TSubclassOf<UFGItemDescriptor> Item, float PerMinute)
	{
		if (Item) Lines.Add({ UFGItemDescriptor::GetItemName(Item), InspectRate(PerMinute, IsFluid(Item)), UFGItemDescriptor::GetSmallIcon(Item) });
	}

	/** machine name in capitals and its tier ("Mk.2") on its own. The game names the tier only where a machine has several
	    (miners); the class names have one everywhere (Build_ConstructorMk1), so they are not used. */
	void SplitName(const AFGBuildableFactory* Machine, FText& OutTitle, FText& OutTier)
	{
		FString Name = FPTGameAccess::GetDisplayNameOf(Machine).ToString();
		const int32 At = Name.Find(TEXT("Mk"), ESearchCase::IgnoreCase, ESearchDir::FromEnd);
		if (At != INDEX_NONE)
		{
			int32 Digit = At + 2;
			while (Name.IsValidIndex(Digit) && (Name[Digit] == TEXT('.') || FChar::IsWhitespace(Name[Digit]))) ++Digit;
			if (Name.IsValidIndex(Digit) && FChar::IsDigit(Name[Digit]))
			{
				OutTier = FText::FromString(FString::Printf(TEXT("Mk.%c"), Name[Digit]));
				Name = (Name.Left(At) + Name.Mid(Digit + 1)).TrimStartAndEnd();
			}
		}
		if (Name.IsEmpty()) Name = Machine->GetClass()->GetName();
		OutTitle = FText::FromString(Name).ToUpper();
	}

	void SetStatus(FPTInspectView& View, EPTInspectStatus Status)
	{
		switch (Status)
		{
		case EPTInspectStatus::Running: View.Status = LOCTEXT("InspectRunning", "Running"); View.StatusColor = PTStyle::Fixed::Good; break;
		case EPTInspectStatus::Standby: View.Status = LOCTEXT("InspectStandby", "Standby"); View.StatusColor = PTStyle::Fixed::Warning; break;
		case EPTInspectStatus::NoPower: View.Status = LOCTEXT("InspectNoPower", "No power"); View.StatusColor = PTStyle::Fixed::Danger; break;
		case EPTInspectStatus::NoRecipe: View.Status = LOCTEXT("InspectNoRecipe", "No recipe"); View.StatusColor = PTStyle::Fixed::Warning; break;
		case EPTInspectStatus::MissingInput: View.Status = LOCTEXT("InspectMissingInput", "Waiting for input"); View.StatusColor = PTStyle::Fixed::Warning; break;
		case EPTInspectStatus::OutputFull: View.Status = LOCTEXT("InspectOutputFull", "Output full"); View.StatusColor = PTStyle::Fixed::Warning; break;
		case EPTInspectStatus::NoFuel: View.Status = LOCTEXT("InspectNoFuel", "No fuel"); View.StatusColor = PTStyle::Fixed::Danger; break;
		case EPTInspectStatus::NoSupplement: View.Status = LOCTEXT("InspectNoSupplement", "No water"); View.StatusColor = PTStyle::Fixed::Danger; break;
		default: View.Status = LOCTEXT("InspectIdle", "Idle"); View.StatusColor = PTStyle::HudLabel; break;
		}
	}

	/** Values = nullptr: joined client without an answer (yet): only what the game sends to everyone */
	void BuildView(const AFGBuildableFactory* Machine, const FPTInspectValues* Values, FPTInspectView& View)
	{
		SplitName(Machine, View.Title, View.Tier);
		SetStatus(View, Values ? (EPTInspectStatus)Values->Status
			: Machine->IsProductionPaused() ? EPTInspectStatus::Standby
			: Machine->IsProducing() ? EPTInspectStatus::Running : EPTInspectStatus::Idle);

		const bool bGenerator = Machine->IsA<AFGBuildableGenerator>();
		if (Values)
		{
			if (Values->Efficiency >= 0.f) View.Stats.Add({ LOCTEXT("InspectEfficiency", "Efficiency"), InspectPercent(Values->Efficiency), nullptr, TEXT("insp_efficiency") });
			if (Values->Clock >= 0.f) View.Stats.Add({ LOCTEXT("InspectClock", "Clock Speed"), InspectPercent(Values->Clock), nullptr, TEXT("insp_clock") });
			if (Values->Boost > 1.001f) View.Stats.Add({ LOCTEXT("InspectBoost", "Production boost"), InspectPercent(Values->Boost), nullptr, TEXT("insp_boost") });
			if (Values->Power >= 0.f) View.Stats.Add({ bGenerator ? LOCTEXT("InspectPowerOut", "Power output") : LOCTEXT("InspectPower", "Power"), InspectPower(Values->Power), nullptr, TEXT("insp_power") });
		}

		if (const AFGBuildableManufacturer* Maker = Cast<AFGBuildableManufacturer>(Machine))
		{
			const TSubclassOf<UFGRecipe> Recipe = Maker->GetCurrentRecipe();
			if (!Recipe) return;
			const float Cycle = Values ? Maker->CalcProductionCycleTimeForPotential(Values->Clock >= 0.f ? Values->Clock : 1.f) : 0.f;
			const float PerMinute = Cycle > KINDA_SMALL_NUMBER ? 60.f / Cycle : -1.f;
			const float Boost = Values ? FMath::Max(1.f, Values->Boost) : 1.f;
			for (const FItemAmount& Item : UFGRecipe::GetIngredients(Maker, Recipe)) AddItem(View.Inputs, Item.ItemClass, ToShownAmount(Item.ItemClass, Item.Amount) * PerMinute);
			for (const FItemAmount& Item : UFGRecipe::GetProducts(Recipe)) AddItem(View.Outputs, Item.ItemClass, ToShownAmount(Item.ItemClass, Item.Amount) * PerMinute * Boost);
		}
		else if (const AFGBuildableResourceExtractorBase* Extractor = Cast<AFGBuildableResourceExtractorBase>(Machine))
		{
			const IFGExtractableResourceInterface* Node = Extractor->GetExtractableResource().GetInterface();
			const TSubclassOf<UFGResourceDescriptor> Resource = Node ? Node->GetResourceClass() : TSubclassOf<UFGResourceDescriptor>();
			if (!Resource) return;
			// the activator of a resource well has no output of its own
			if (Machine->IsA<AFGBuildableResourceExtractor>()) AddItem(View.Outputs, Resource, Values ? Values->ExtractPerMinute : -1.f);
		}
		else if (const AFGBuildableGeneratorFuel* Burner = Cast<AFGBuildableGeneratorFuel>(Machine))
		{
			if (!Values) return;
			if (Values->Fuel)
			{
				AddItem(View.Inputs, Values->Fuel, Values->FuelPerMinute);
				if (Values->Fuel->IsChildOf<UFGItemDescriptorNuclearFuel>())
				{
					const TSubclassOf<UFGItemDescriptorNuclearFuel> Rod(Values->Fuel.Get());
					AddItem(View.Outputs, UFGItemDescriptorNuclearFuel::GetSpentFuelClass(Rod), UFGItemDescriptorNuclearFuel::GetAmountWasteCreated(Rod) * Values->FuelPerMinute);
				}
			}
			if (Values->SupplementPerMinute > 0.f) AddItem(View.Inputs, Burner->GetSupplementalResourceClass(), Values->SupplementPerMinute);
		}
	}

	/** only when the game has the item loaded already (it has: basic parts), nothing is loaded for the sample */
	UTexture2D* SampleIcon(const TCHAR* Part)
	{
		UClass* Class = FindObject<UClass>(nullptr, *FString::Printf(TEXT("/Game/FactoryGame/Resource/Parts/%s/Desc_%s.Desc_%s_C"), Part, Part, Part));
		return Class && Class->IsChildOf<UFGItemDescriptor>() ? UFGItemDescriptor::GetSmallIcon(TSubclassOf<UFGItemDescriptor>(Class)) : nullptr;
	}

	/** while the window is placed / its options are chosen: a made-up machine with every line */
	void BuildSample(FPTInspectView& View)
	{
		View.Title = LOCTEXT("InspectSampleMachine", "Constructor").ToUpper();
		View.Stats.Add({ LOCTEXT("InspectEfficiency", "Efficiency"), InspectPercent(0.875f), nullptr, TEXT("insp_efficiency") });
		View.Stats.Add({ LOCTEXT("InspectClock", "Clock Speed"), InspectPercent(1.5f), nullptr, TEXT("insp_clock") });
		View.Stats.Add({ LOCTEXT("InspectBoost", "Production boost"), InspectPercent(1.f), nullptr, TEXT("insp_boost") });
		View.Stats.Add({ LOCTEXT("InspectPower", "Power"), InspectPower(6.8f), nullptr, TEXT("insp_power") });
		View.Inputs.Add({ LOCTEXT("InspectSampleIn", "Iron Ingot"), InspectRate(45.f, false), SampleIcon(TEXT("IronIngot")) });
		View.Outputs.Add({ LOCTEXT("InspectSampleOut", "Iron Plate"), InspectRate(30.f, false), SampleIcon(TEXT("IronPlate")) });
		SetStatus(View, EPTInspectStatus::Running);
	}

	/** takes out what the player unchecked in the side panel */
	void ApplyParts(const FPTSettings& Settings, FPTInspectView& View)
	{
		const auto Drop = [&View](const TCHAR* Key)
		{
			View.Stats.RemoveAll([Key](const FPTInspectView::FLine& Line)
			{
				const TOptional<FString> Found = FTextInspector::GetKey(Line.Label);
				return Found.IsSet() && Found.GetValue() == Key;
			});
		};
		const auto Shown = [&Settings](EPTInspectPart Part) { return Settings.bInspectPart[(int32)Part]; };
		if (!Shown(EPTInspectPart::Efficiency)) Drop(TEXT("InspectEfficiency"));
		if (!Shown(EPTInspectPart::Clock)) Drop(TEXT("InspectClock"));
		if (!Shown(EPTInspectPart::Boost)) Drop(TEXT("InspectBoost"));
		if (!Shown(EPTInspectPart::Power)) { Drop(TEXT("InspectPower")); Drop(TEXT("InspectPowerOut")); }
		if (!Shown(EPTInspectPart::Input)) View.Inputs.Reset();
		if (!Shown(EPTInspectPart::Output)) View.Outputs.Reset();
		if (!Shown(EPTInspectPart::Status)) View.Status = FText::GetEmpty();
	}
}

void APTSubsystem::SetInspectPart(EPTInspectPart Part, bool bShown)
{
	Settings.bInspectPart[(int32)Part] = bShown;
	Settings.Save();
	InspectTimer = 0.f; // the sample follows at once
}

void APTSubsystem::ResetInspectPos()
{
	Settings.InspectPos = FVector2D(-1.0, -1.0);
	Settings.Save();
	SyncInspectPos();
}

void APTSubsystem::SyncInspectPos()
{
	if (Inspect.IsValid()) Inspect->SetPos(Settings.InspectPos);
}

void APTSubsystem::TickInspect(float RealDelta)
{
	if (!Inspect.IsValid()) return;

	// its side panel is open: a sample that can be dragged, also while the feature is off
	const bool bPlacing = bMenuOpen && Menu.IsValid() && Menu->IsInspectPanelOpen();
	if (bPlacing != bInspectPlacing)
	{
		bInspectPlacing = bPlacing;
		InspectTimer = 0.f;
		InspectTarget.Reset();
		if (!bPlacing) Inspect->SetShown(false); // no sample left behind
		Inspect->SetPlacing(bPlacing);
	}

	const APlayerController* PC = GetLocalPC();
	// not over the menu or a window of the game
	const bool bLook = !bPlacing && Settings.bInspect && !bMenuOpen && PC && !PC->bShowMouseCursor && PTCompat::IsOn(EPTCompat::Inspect);
	if (!bPlacing && !bLook)
	{
		Inspect->SetShown(false);
		InspectTarget.Reset();
		InspectTimer = 0.f;
		return;
	}

	InspectTimer -= RealDelta;
	if (InspectTimer > 0.f) return;
	InspectTimer = InspectEvery;

	FPTInspectView View;
	if (bPlacing)
	{
		BuildSample(View);
		ApplyParts(Settings, View);
		Inspect->SetView(View);
		return;
	}

	const double Now = FPlatformTime::Seconds();
	const AFGCharacterPlayer* Player = Cast<AFGCharacterPlayer>(PC->GetPawn()); // in a vehicle: none
	AFGBuildableFactory* Found = Player ? FindLookedAtMachine(Player) : nullptr;
	const bool bNew = Found && Found != InspectTarget.Get();
	if (Found)
	{
		InspectTarget = Found;
		InspectSeenAt = Now;
	}
	else if (!Player || Now - InspectSeenAt > InspectKeep) InspectTarget.Reset();

	const AFGBuildableFactory* Machine = InspectTarget.Get();
	if (!Machine)
	{
		Inspect->SetShown(false);
		return;
	}

	const bool bClient = IsJoinedClient();
	if (bClient && Now - InspectAskedAt >= (bNew ? InspectAnswerGap : InspectAskEvery))
	{
		if (UPTRemoteCallObject* Rco = GetServerRco())
		{
			InspectAskedAt = Now;
			Rco->Server_RequestInspect(InspectTarget.Get());
		}
	}
	// still the same machine: its numbers do not need to be read and written as text at every look
	const bool bAnswer = bClient && GInspectAnswerNew;
	if (!bNew && !bAnswer && Now - InspectReadAt < InspectRefresh) return;
	InspectReadAt = Now;
	GInspectAnswerNew = false;

	FPTInspectValues Own;
	const FPTInspectValues* Values = nullptr;
	if (bClient)
	{
		if (GInspectFor.Get() == Machine) Values = &GInspectAnswer;
	}
	else
	{
		ReadValues(Machine, Own);
		Values = &Own;
	}
	BuildView(Machine, Values, View);
	ApplyParts(Settings, View);
	Inspect->SetView(View);
	Inspect->SetShown(true);
}

// ---------------------------------------------------------------- UPTRemoteCallObject part: a joined client asks

void UPTRemoteCallObject::Server_RequestInspect_Implementation(AFGBuildableFactory* Machine)
{
	if (!CanUse() || !IsInspectable(Machine) || PTCompat::IsOff(EPTCompat::Inspect)) return;
	const double Now = FPlatformTime::Seconds();
	if (Now - LastInspectSentTime < InspectAnswerGap * 0.5) return; // the client asks every 0.5 s; more is ignored
	LastInspectSentTime = Now;
	FPTInspectValues Values;
	ReadValues(Machine, Values);
	Client_Inspect(Machine, Values);
}

void UPTRemoteCallObject::Client_Inspect_Implementation(AFGBuildableFactory* Machine, const FPTInspectValues& Values)
{
	GInspectFor = Machine;
	GInspectAnswer = Values;
	GInspectAnswerNew = true;
}

#undef LOCTEXT_NAMESPACE
