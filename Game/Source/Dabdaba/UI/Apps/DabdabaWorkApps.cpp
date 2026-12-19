// See DabdabaWorkApps.h.

#include "UI/Apps/DabdabaWorkApps.h"

#include "Backend/DabdabaBackendJson.h"
#include "Character/DabdabaCharacter.h"
#include "Core/DabdabaContentSubsystem.h"
#include "Core/DabdabaTimeSubsystem.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Economy/DabdabaEconomySubsystem.h"
#include "Economy/DabdabaEconomyTypes.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "Jobs/DabdabaJobComponent.h"
#include "Jobs/DabdabaJobPoint.h"
#include "Jobs/DabdabaVendorCart.h"
#include "Law/DabdabaFactionComponent.h"
#include "LiveOps/DabdabaLiveOpsSubsystem.h"
#include "Net/DabdabaPlayerController.h"
#include "Net/DabdabaPlayerState.h"
#include "UI/DabdabaActionScreens.h"
#include "UI/DabdabaMapSubsystem.h"
#include "UI/DabdabaUIManager.h"
#include "Vehicles/DabdabaVehicleInteractionComponent.h"
#include "Vehicles/DabdabaVehiclePawn.h"

namespace
{
	constexpr double WorkReachCm = 600.0;
	constexpr int64 EventsHorizonSeconds = 24 * 3600;

	const TArray<EDabdabaFaction>& JoinableFactions()
	{
		static const TArray<EDabdabaFaction> Factions = { EDabdabaFaction::Police, EDabdabaFaction::Medics, EDabdabaFaction::CityHall, EDabdabaFaction::Media,
			EDabdabaFaction::BichhooCompany, EDabdabaFaction::LaalTopi, EDabdabaFaction::SonaSyndicate };
		return Factions;
	}

	FText FactionName(EDabdabaFaction Faction)
	{
		return DabdabaText::Get(TEXT("Faction.Name.") + UDabdabaFactionComponent::FactionId(Faction));
	}

	ADabdabaVehiclePawn* NearestVehicle(const UWorld* World, const AActor* From)
	{
		ADabdabaVehiclePawn* Best = nullptr;
		double BestDistance = WorkReachCm;
		if (World && From)
		{
			for (TActorIterator<ADabdabaVehiclePawn> It(World); It; ++It)
			{
				const double Distance = FVector::Dist(It->GetActorLocation(), From->GetActorLocation());
				if (Distance < BestDistance)
				{
					BestDistance = Distance;
					Best = *It;
				}
			}
		}
		return Best;
	}
}

TArray<EDabdabaJobAction> UDabdabaJobsApp::ActionsFor(FName JobId, EDabdabaJobStage Stage, bool bHasCart)
{
	using A = EDabdabaJobAction;
	if (JobId == DabdabaJobIds::AutoDriver)
	{
		if (Stage == EDabdabaJobStage::Offer)
		{
			return { A::AcceptMeter, A::AcceptBargain, A::AbandonTask };
		}
		return Stage == EDabdabaJobStage::Idle ? TArray<A>{ A::RequestTask } : TArray<A>{ A::AbandonTask };
	}
	if (JobId == DabdabaJobIds::Delivery || JobId == DabdabaJobIds::Courier || JobId == DabdabaJobIds::Guide)
	{
		return Stage == EDabdabaJobStage::Idle ? TArray<A>{ A::RequestTask } : TArray<A>{ A::AbandonTask };
	}
	if (JobId == DabdabaJobIds::Vendor)
	{
		return bHasCart ? TArray<A>{ A::ServeCustomer, A::SetPrice } : TArray<A>{ A::PlaceCart };
	}
	if (JobId == DabdabaJobIds::Mechanic)
	{
		if (Stage == EDabdabaJobStage::Minigame)
		{
			return { A::MinigameTap, A::AbandonTask };
		}
		return Stage == EDabdabaJobStage::Idle ? TArray<A>{ A::StartRepair } : TArray<A>{ A::AbandonTask };
	}
	// The police shift has no task actions of its own.
	return {};
}

FText UDabdabaJobsApp::ExplainLock(const FString& Reason, int32 UnlockLevel)
{
	FString Licence = Reason;
	if (Reason.StartsWith(TEXT("level_")))
	{
		return DabdabaText::Format(TEXT("Jobs.NeedsLevel"), UnlockLevel);
	}
	if (Reason != TEXT("licence_suspended") && Licence.RemoveFromStart(TEXT("licence_")))
	{
		return DabdabaText::Format(TEXT("Jobs.NeedsLicence"), DabdabaText::Get(TEXT("Licence.") + Licence));
	}
	const FString Key = TEXT("Jobs.Block.") + Reason;
	return DabdabaText::Has(Key) ? DabdabaText::Get(Key) : DabdabaText::Reason(Reason);
}

void UDabdabaJobsApp::OnShown()
{
	if (UDabdabaJobComponent* Job = UDabdabaJobComponent::Get(GetDabdabaCharacter()))
	{
		Job->OnActiveJobChanged.AddUniqueDynamic(this, &UDabdabaJobsApp::HandleJob);
		Job->OnTaskStateChanged.AddUniqueDynamic(this, &UDabdabaJobsApp::HandleTask);
		Job->OnTaskPaid.AddUniqueDynamic(this, &UDabdabaJobsApp::HandlePaid);
	}
	CallRpc(TEXT("job_list"), CharacterPayload(), [this](const FJsonObject& Payload)
	{
		Offers.Reset();
		bLoaded = true;
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (Payload.TryGetArrayField(TEXT("jobs"), List))
		{
			for (const TSharedPtr<FJsonValue>& Value : *List)
			{
				const TSharedPtr<FJsonObject>* Item = nullptr;
				if (!Value.IsValid() || !Value->TryGetObject(Item) || !Item)
				{
					continue;
				}
				FOffer Offer;
				Offer.Id = FName(*DabdabaBackendJson::GetString(**Item, TEXT("id")));
				Offer.bUnlocked = DabdabaBackendJson::GetBool(**Item, TEXT("unlocked"));
				Offer.Reason = DabdabaBackendJson::GetString(**Item, TEXT("reason"));
				Offer.UnlockLevel = static_cast<int32>(DabdabaBackendJson::GetInt64(**Item, TEXT("unlock_level")));
				const TArray<TSharedPtr<FJsonValue>>* Band = nullptr;
				if ((*Item)->TryGetArrayField(TEXT("pay_band"), Band) && Band->Num() == 2)
				{
					Offer.PayLow = static_cast<int64>((*Band)[0]->AsNumber());
					Offer.PayHigh = static_cast<int64>((*Band)[1]->AsNumber());
				}
				Offers.Add(Offer);
			}
		}
		Redraw();
	});
}

void UDabdabaJobsApp::HandleJob(FName)
{
	Redraw();
}

void UDabdabaJobsApp::HandleTask(const FDabdabaJobTaskState& State)
{
	// Distance changes all the time; only a new stage or queue changes the buttons.
	if (State.Stage != ShownStage || State.QueueLength != ShownQueue)
	{
		Redraw();
	}
}

void UDabdabaJobsApp::HandlePaid(const FDabdabaJobPayment& Payment)
{
	if (Payment.bOk)
	{
		SetStatus(DabdabaText::Format(Payment.bCapped ? TEXT("Jobs.PaidCapped") : TEXT("Jobs.Paid"), DabdabaText::Rupees(Payment.Pay + Payment.Tip), Payment.Xp), false);
	}
	else
	{
		SetStatus(DabdabaText::Reason(Payment.Reason), true);
	}
}

double UDabdabaJobsApp::ServerClock() const
{
	const AGameStateBase* Game = GetWorld() ? GetWorld()->GetGameState() : nullptr;
	return Game ? Game->GetServerWorldTimeSeconds() : 0.0;
}

const ADabdabaVendorCart* UDabdabaJobsApp::FindCart() const
{
	if (const UWorld* World = GetWorld())
	{
		for (TActorIterator<ADabdabaVendorCart> It(World); It; ++It)
		{
			if (It->GetVendor() && It->GetVendor() == GetDabdabaCharacter())
			{
				return *It;
			}
		}
	}
	return nullptr;
}

AActor* UDabdabaJobsApp::FindRepairTarget() const
{
	const ADabdabaCharacter* Me = GetDabdabaCharacter();
	if (AActor* Vehicle = NearestVehicle(GetWorld(), Me))
	{
		return Vehicle;
	}
	if (Me && GetWorld())
	{
		for (TActorIterator<ADabdabaJobPoint> It(GetWorld()); It; ++It)
		{
			if (It->Kind == EDabdabaJobPointKind::RepairBay && FVector::Dist(It->GetActorLocation(), Me->GetActorLocation()) < WorkReachCm)
			{
				return *It;
			}
		}
	}
	return nullptr;
}

void UDabdabaJobsApp::Act(EDabdabaJobAction Action, AActor* Target, FName Arg, double Value)
{
	if (UDabdabaJobComponent* Job = UDabdabaJobComponent::Get(GetDabdabaCharacter()))
	{
		FDabdabaJobActionRequest Request;
		Request.Action = Action;
		Request.Target = Target;
		Request.Arg = Arg;
		Request.Value = Value;
		Job->ServerJobAction(Request);
	}
}

UWidget* UDabdabaJobsApp::BuildMinigame(const FDabdabaUI& UI, const FDabdabaJobTaskState& Task)
{
	// Each beat slides to the line; tapping as it crosses is a clean turn of the spanner.
	const TArray<double> Steps = Task.MinigameSteps;
	Beat = UI.Canvas(FVector2D(420.0, 56.0), [this, Steps](FDabdabaPainter& P)
	{
		const FVector2f Size = P.Size();
		const float LineX = Size.X * 0.2f;
		P.Box(FVector2f::ZeroVector, Size, 10.f, UDabdabaUIStyle::Colour(EDabdabaUIColour::Ink));
		P.NextLayer();
		P.Line({ FVector2f(LineX, 4.f), FVector2f(LineX, Size.Y - 4.f) }, UDabdabaUIStyle::Colour(EDabdabaUIColour::Saffron), 3.f);
		const double Now = ServerClock();
		for (const double Step : Steps)
		{
			const float X = LineX + static_cast<float>(Step - Now) * 120.f;
			if (X > 0.f && X < Size.X)
			{
				P.Circle(FVector2f(X, Size.Y * 0.5f), 11.f, UDabdabaUIStyle::Colour(EDabdabaUIColour::Paper));
			}
		}
	});
	UDabdabaButton* Tap = UI.HoldButton(DabdabaText::Get(TEXT("Jobs.Do.tap")), [this](bool bDown)
	{
		if (bDown)
		{
			Act(EDabdabaJobAction::MinigameTap, nullptr, NAME_None, ServerClock());
		}
	}, 84.f, EDabdabaButtonStyle::HudSolid);
	return UI.Column({ UI.Small(DabdabaText::Get(TEXT("Jobs.MinigameHelp"))), Beat.Get(), FDabdabaItem(Tap, 0.f, HAlign_Center) }, 10.f);
}

UWidget* UDabdabaJobsApp::BuildShift(const FDabdabaUI& UI)
{
	const UDabdabaJobComponent* Job = UDabdabaJobComponent::Get(GetDabdabaCharacter());
	const FName JobId = Job->GetActiveJob();
	const FDabdabaJobTaskState& Task = Job->GetTaskState();
	const FDabdabaJobRow* Row = DabdabaJobs::FindJob(this, JobId);
	const ADabdabaVendorCart* Cart = FindCart();
	ShownStage = Task.Stage;
	ShownQueue = Task.QueueLength;
	TArray<FDabdabaItem> Rows = { UI.Heading(DabdabaText::Get(TEXT("Jobs.Name.") + JobId.ToString()), 26.f) };
	if (!Task.Instruction.IsEmpty())
	{
		Rows.Add(UI.Para(Task.Instruction, EDabdabaUIColour::Paper, 16.f));
	}
	if (!Task.Target.IsZero())
	{
		const FVector Target = Task.Target;
		const FText Label = Task.Instruction;
		Rows.Add(UI.Button(DabdabaText::Get(TEXT("Jobs.Gps")), [this, Target, Label]()
		{
			if (UDabdabaMapSubsystem* Map = GetWorld() ? GetWorld()->GetSubsystem<UDabdabaMapSubsystem>() : nullptr)
			{
				Map->SetDestination(Label, Target);
				Close();
			}
		}));
	}
	for (const EDabdabaJobAction Action : ActionsFor(JobId, Task.Stage, Cart != nullptr))
	{
		switch (Action)
		{
		case EDabdabaJobAction::RequestTask:
			Rows.Add(UI.Button(DabdabaText::Get(TEXT("Jobs.Do.next")), [this]() { Act(EDabdabaJobAction::RequestTask); }, EDabdabaButtonStyle::Primary));
			break;
		case EDabdabaJobAction::AcceptMeter:
			Rows.Add(UI.Button(DabdabaText::Get(TEXT("Jobs.Do.meter")), [this]() { Act(EDabdabaJobAction::AcceptMeter); }, EDabdabaButtonStyle::Primary));
			break;
		case EDabdabaJobAction::AcceptBargain:
			if (Row && Row->TaskBargainRangePercent.Num() == 2)
			{
				const int32 Low = Row->TaskBargainRangePercent[0];
				const int32 High = Row->TaskBargainRangePercent[1];
				BargainPercent = FMath::Clamp(BargainPercent, Low, High);
				Rows.Add(UI.Slider(DabdabaText::Format(TEXT("Jobs.Bargain"), BargainPercent), BargainPercent, Low, High, [this](float Value) { BargainPercent = FMath::RoundToInt(Value); Redraw(); }));
				Rows.Add(UI.Button(DabdabaText::Get(TEXT("Jobs.Do.bargain")), [this]() { Act(EDabdabaJobAction::AcceptBargain, nullptr, NAME_None, BargainPercent); }));
			}
			break;
		case EDabdabaJobAction::AbandonTask:
			Rows.Add(UI.Button(DabdabaText::Get(TEXT("Jobs.Do.abandon")), [this]() { Act(EDabdabaJobAction::AbandonTask); }, EDabdabaButtonStyle::Danger));
			break;
		case EDabdabaJobAction::PlaceCart:
			Rows.Add(UI.Button(DabdabaText::Get(TEXT("Jobs.Do.cart")), [this]() { Act(EDabdabaJobAction::PlaceCart); }, EDabdabaButtonStyle::Primary));
			break;
		case EDabdabaJobAction::ServeCustomer:
			Rows.Add(UI.Button(DabdabaText::Format(TEXT("Jobs.Do.serve"), Task.QueueLength), [this]() { Act(EDabdabaJobAction::ServeCustomer); }, EDabdabaButtonStyle::Primary, 44.f, Task.QueueLength > 0));
			break;
		case EDabdabaJobAction::SetPrice:
			if (Cart && Row)
			{
				const UDabdabaContentSubsystem* Content = Sub<UDabdabaContentSubsystem>();
				for (const FDabdabaCartItem& Item : Cart->GetBoard())
				{
					const FDabdabaPriceRow* Price = Content ? Content->FindRow<FDabdabaPriceRow>(DabdabaEconomyTables::Prices, Item.ItemId) : nullptr;
					const FName ItemId = Item.ItemId;
					const float Low = Row->TaskMinPricePercent;
					const float High = 100.f + Row->TaskMaxMarkupPercent;
					const float Now = Price && Price->Price > 0 ? FMath::Clamp(100.f * Item.UnitPrice / Price->Price, Low, High) : 100.f;
					Rows.Add(UI.Slider(DabdabaText::Format(TEXT("Jobs.Price"), Price ? DabdabaText::RowName(ItemId, FText::FromString(Price->DisplayName)) : FText::FromName(ItemId), DabdabaText::Rupees(Item.UnitPrice), Item.Stock),
						Now, Low, High, [this, ItemId](float Value) { Act(EDabdabaJobAction::SetPrice, nullptr, ItemId, Value); }));
				}
			}
			break;
		case EDabdabaJobAction::StartRepair:
			Rows.Add(UI.Small(DabdabaText::Get(TEXT("Jobs.RepairHelp"))));
			{
				TArray<UWidget*> Kinds;
				for (const FName Kind : DabdabaJobs::RepairKinds())
				{
					Kinds.Add(UI.Button(DabdabaText::Get(TEXT("Repair.") + Kind.ToString()), [this, Kind]() { Act(EDabdabaJobAction::StartRepair, FindRepairTarget(), Kind); }));
				}
				Rows.Add(UI.Wrap(Kinds));
			}
			break;
		case EDabdabaJobAction::MinigameTap:
			Rows.Add(BuildMinigame(UI, Task));
			break;
		}
	}
	Rows.Add(UI.Button(DabdabaText::Get(TEXT("Jobs.End")), [this]()
	{
		if (UDabdabaJobComponent* Each = UDabdabaJobComponent::Get(GetDabdabaCharacter()))
		{
			Each->ServerEndShift();
		}
	}));
	return UI.Column(Rows);
}

UWidget* UDabdabaJobsApp::BuildApp(const FDabdabaUI& UI)
{
	Beat = nullptr;
	const UDabdabaJobComponent* Job = UDabdabaJobComponent::Get(GetDabdabaCharacter());
	if (Job && !Job->GetActiveJob().IsNone())
	{
		return MainScroll(UI, BuildShift(UI));
	}
	ShownStage = EDabdabaJobStage::Idle;
	TArray<FDabdabaItem> Rows;
	if (!bLoaded)
	{
		Rows.Add(UI.Para(DabdabaText::Get(TEXT("Common.Loading"))));
	}
	for (const FOffer& Offer : Offers)
	{
		const FName Id = Offer.Id;
		const FText Under = Offer.bUnlocked ? DabdabaText::Format(TEXT("Jobs.Pay"), DabdabaText::Rupees(Offer.PayLow), DabdabaText::Rupees(Offer.PayHigh))
			: UDabdabaJobsApp::ExplainLock(Offer.Reason, Offer.UnlockLevel);
		Rows.Add(UI.Box(UI.Row({
			FDabdabaItem(UI.Column({ UI.Text(DabdabaText::Get(TEXT("Jobs.Name.") + Id.ToString()), 16.f, EDabdabaUIColour::Paper, true), UI.Small(Under) }, 2.f), 1.f),
			FDabdabaItem(UI.Button(DabdabaText::Get(TEXT("Jobs.Start")), [this, Id]()
			{
				if (UDabdabaJobComponent* Each = UDabdabaJobComponent::Get(GetDabdabaCharacter()))
				{
					Each->ServerStartShift(Id);
				}
			}, EDabdabaButtonStyle::Primary, 44.f, Offer.bUnlocked), 0.f, HAlign_Right, VAlign_Center) })));
	}
	if (const UDabdabaLiveOpsSubsystem* LiveOps = Sub<UDabdabaLiveOpsSubsystem>())
	{
		const int64 Now = LiveOps->GetNowUnix();
		TArray<FDabdabaItem> Events;
		for (const FDabdabaEventOccurrence& Event : LiveOps->GetUpcoming(Now, EventsHorizonSeconds))
		{
			const int64 Minutes = FMath::Max<int64>(0, (Event.StartUnix - Now + 59) / 60);
			Events.Add(UI.Row({ FDabdabaItem(UI.Text(FText::FromString(Event.DisplayName)), 1.f),
				FDabdabaItem(UI.Small(Event.IsActive(Now) ? DabdabaText::Get(TEXT("Events.Now")) : DabdabaText::Format(TEXT("Events.StartsIn"), FText::AsNumber(Minutes)), EDabdabaUIColour::Saffron)) }));
		}
		if (Events.Num() > 0)
		{
			Rows.Add(UI.Section(DabdabaText::Get(TEXT("Events.Title"))));
			Rows.Append(Events);
		}
	}
	return MainScroll(UI, UI.Column(Rows));
}

void UDabdabaJobsApp::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (Beat)
	{
		// The minigame bar moves, so it needs every frame.
		Beat->Repaint();
	}
}

void UDabdabaFactionApp::OnShown()
{
	const ADabdabaCharacter* Me = GetDabdabaCharacter();
	if (UDabdabaArrestComponent* Arrest = UDabdabaArrestComponent::Get(Me))
	{
		Arrest->OnCasesReceived.AddUniqueDynamic(this, &UDabdabaFactionApp::HandleCases);
		const UDabdabaFactionComponent* Faction = UDabdabaFactionComponent::Get(Me);
		if (Faction && Faction->IsPoliceOnDuty())
		{
			Arrest->ServerRequestCases();
		}
	}
	if (UDabdabaFactionComponent* Faction = UDabdabaFactionComponent::Get(Me))
	{
		Faction->OnDutyChanged.AddUniqueDynamic(this, &UDabdabaFactionApp::HandleDuty);
	}
}

void UDabdabaFactionApp::HandleCases(const TArray<FDabdabaCaseSummary>& InCases)
{
	Cases = InCases;
	Redraw();
}

void UDabdabaFactionApp::HandleDuty(bool bOnDuty)
{
	if (UDabdabaArrestComponent* Arrest = bOnDuty ? UDabdabaArrestComponent::Get(GetDabdabaCharacter()) : nullptr)
	{
		Arrest->ServerRequestCases();
	}
	Redraw();
}

void UDabdabaFactionApp::Poll()
{
	const UDabdabaFactionComponent* Faction = UDabdabaFactionComponent::Get(GetDabdabaCharacter());
	const uint32 Now = Faction ? HashCombine(GetTypeHash(static_cast<uint8>(Faction->GetFaction())), GetTypeHash(Faction->GetRank() * 2 + (Faction->IsOnDuty() ? 1 : 0))) : 0;
	if (Now != Shown)
	{
		Shown = Now;
		Redraw();
	}
}

UWidget* UDabdabaFactionApp::BuildApp(const FDabdabaUI& UI)
{
	const UDabdabaFactionComponent* Faction = UDabdabaFactionComponent::Get(GetDabdabaCharacter());
	return MainScroll(UI, Faction && Faction->GetFaction() != EDabdabaFaction::None ? BuildMember(UI) : BuildJoin(UI));
}

UWidget* UDabdabaFactionApp::BuildJoin(const FDabdabaUI& UI)
{
	TArray<FDabdabaItem> Rows = { UI.Para(DabdabaText::Get(TEXT("Faction.JoinHelp"))) };
	for (const EDabdabaFaction Each : JoinableFactions())
	{
		const FString Id = UDabdabaFactionComponent::FactionId(Each);
		Rows.Add(UI.Box(UI.Row({
			FDabdabaItem(UI.Column({ UI.Text(FactionName(Each), 16.f, EDabdabaUIColour::Paper, true), UI.Small(DabdabaText::Get(TEXT("Faction.About.") + Id)) }, 2.f), 1.f),
			FDabdabaItem(UI.Button(DabdabaText::Get(TEXT("Faction.Apply")), [this, Id]()
			{
				const TSharedRef<FJsonObject> Payload = CharacterPayload();
				Payload->SetStringField(TEXT("faction_id"), Id);
				CallRpc(TEXT("faction_apply"), Payload, [this](const FJsonObject&) { SetStatus(DabdabaText::Get(TEXT("Faction.Applied")), false); });
			}, EDabdabaButtonStyle::Outline, 44.f, Pending == 0), 0.f, HAlign_Right, VAlign_Center) })));
	}
	return UI.Column(Rows);
}

UWidget* UDabdabaFactionApp::BuildMember(const FDabdabaUI& UI)
{
	const UDabdabaFactionComponent* Faction = UDabdabaFactionComponent::Get(GetDabdabaCharacter());
	TArray<FDabdabaItem> Rows = {
		UI.Heading(FactionName(Faction->GetFaction()), 28.f),
		UI.Text(DabdabaText::Format(TEXT("Faction.Rank"), Faction->GetRank())),
		UI.Toggle(DabdabaText::Get(TEXT("Faction.Duty")), Faction->IsOnDuty(), [this](bool bOn)
		{
			if (UDabdabaFactionComponent* Each = UDabdabaFactionComponent::Get(GetDabdabaCharacter()))
			{
				Each->ServerSetOnDuty(bOn);
			}
		}) };
	if (Faction->IsPoliceOnDuty())
	{
		Rows.Add(BuildPolice(UI));
	}
	if (Faction->IsGang())
	{
		Rows.Add(UI.Button(DabdabaText::Get(TEXT("App.Heist.Title")), [this]()
		{
			UDabdabaUIManager* Manager = GetManager();
			Close();
			if (Manager)
			{
				Manager->OpenScreen(UDabdabaHeistScreen::StaticClass(), FString());
			}
		}));
	}
	Rows.Add(UI.Section(DabdabaText::Get(TEXT("Faction.Bank"))));
	if (FactionBank >= 0)
	{
		Rows.Add(UI.Text(DabdabaText::Format(TEXT("Faction.BankBalance"), DabdabaText::Rupees(FactionBank))));
	}
	Rows.Add(UI.Row({
		FDabdabaItem(UI.Input(DabdabaText::Get(TEXT("Bank.Amount")), Amount > 0 ? FString::Printf(TEXT("%lld"), Amount) : FString(), [this](const FString& Text) { Amount = FCString::Atoi64(*Text); }, 9), 1.f),
		UI.Button(DabdabaText::Get(TEXT("Bank.Deposit")), [this]() { MoveMoney(TEXT("faction_bank_deposit")); }, EDabdabaButtonStyle::Outline, 44.f, Pending == 0),
		UI.Button(DabdabaText::Get(TEXT("Bank.Withdraw")), [this]() { MoveMoney(TEXT("faction_bank_withdraw")); }, EDabdabaButtonStyle::Outline, 44.f, Pending == 0) }));
	BuildMembers(UI, Rows);
	Rows.Add(UI.Section(DabdabaText::Get(TEXT("Faction.Applications"))));
	Rows.Add(UI.Button(DabdabaText::Get(TEXT("Faction.ShowApplications")), [this]() { LoadApplicants(); }));
	for (const FApplicant& Each : Applicants)
	{
		auto Review = [this, Id = Each.Id](bool bApprove)
		{
			return [this, Id, bApprove]()
			{
				const TSharedRef<FJsonObject> Payload = CharacterPayload();
				Payload->SetStringField(TEXT("application_id"), Id);
				Payload->SetBoolField(TEXT("approve"), bApprove);
				CallRpc(TEXT("faction_review"), Payload, [this](const FJsonObject&) { LoadApplicants(); });
			};
		};
		Rows.Add(UI.Box(UI.Row({
			FDabdabaItem(UI.Column({ UI.Text(FText::FromString(Each.Name), 15.f, EDabdabaUIColour::Paper, true), UI.Small(DabdabaText::Format(TEXT("Faction.Applicant"), Each.Level, Each.Civic, Each.Street)) }, 2.f), 1.f),
			UI.Button(DabdabaText::Get(TEXT("Faction.Accept")), Review(true), EDabdabaButtonStyle::Primary),
			UI.Button(DabdabaText::Get(TEXT("Faction.Refuse")), Review(false)) })));
	}
	Rows.Add(UI.Button(DabdabaText::Get(TEXT("Faction.Leave")), [this]()
	{
		Confirm(DabdabaText::Get(TEXT("Faction.Leave")), DabdabaText::Get(TEXT("Faction.LeaveBody")), DabdabaText::Get(TEXT("Faction.Leave")), [this]()
		{
			CallRpc(TEXT("faction_leave"), CharacterPayload(), [this](const FJsonObject&) { SetStatus(DabdabaText::Get(TEXT("Faction.Left")), false); });
		});
	}, EDabdabaButtonStyle::Danger));
	return UI.Column(Rows);
}

void UDabdabaFactionApp::BuildMembers(const FDabdabaUI& UI, TArray<FDabdabaItem>& Rows)
{
	const ADabdabaPlayerState* Mine = GetDabdabaPlayerState();
	Rows.Add(UI.Section(DabdabaText::Get(TEXT("Faction.Members"))));
	Rows.Add(UI.Button(DabdabaText::Get(TEXT("Faction.ShowMembers")), [this]() { LoadMembers(); }, EDabdabaButtonStyle::Outline, 44.f, Pending == 0));
	for (const FMember& Each : Members)
	{
		TArray<FDabdabaItem> Line = { FDabdabaItem(UI.Column({ UI.Text(FText::FromString(Each.Name), 15.f, EDabdabaUIColour::Paper, true),
			UI.Small(DabdabaText::Format(Each.bOnDuty ? TEXT("Faction.MemberOnDuty") : TEXT("Faction.Member"), Each.Rank, Each.Level)) }, 2.f), 1.f) };
		// The server checks every one of these again; the phone only hides what it would refuse.
		if (bCanManage && Each.Rank < MyRank && (!Mine || Each.Id != Mine->GetCharacterId()))
		{
			Line.Add(UI.Button(DabdabaText::Get(TEXT("Faction.Promote")), [this, Each]() { SetRank(Each, Each.Rank + 1); }, EDabdabaButtonStyle::Primary, 44.f, Pending == 0 && Each.Rank + 1 < MyRank));
			Line.Add(UI.Button(DabdabaText::Get(TEXT("Faction.Demote")), [this, Each]() { SetRank(Each, Each.Rank - 1); }, EDabdabaButtonStyle::Outline, 44.f, Pending == 0 && Each.Rank > 1));
			Line.Add(UI.Button(DabdabaText::Get(TEXT("Faction.Remove")), [this, Each]()
			{
				const FString Id = Each.Id;
				Confirm(DabdabaText::Get(TEXT("Faction.Remove")), DabdabaText::Format(TEXT("Faction.RemoveBody"), FText::FromString(Each.Name)), DabdabaText::Get(TEXT("Faction.Remove")), [this, Id]()
				{
					const TSharedRef<FJsonObject> Payload = CharacterPayload();
					Payload->SetStringField(TEXT("target_character_id"), Id);
					CallRpc(TEXT("faction_remove"), Payload, [this](const FJsonObject&) { LoadMembers(); });
				});
			}, EDabdabaButtonStyle::Danger, 44.f, Pending == 0));
		}
		Rows.Add(UI.Box(UI.Row(Line)));
	}
	if (!bCanManage)
	{
		return;
	}
	Rows.Add(UI.Button(DabdabaText::Get(TEXT("Faction.ShowLog")), [this]() { LoadLog(); }, EDabdabaButtonStyle::Outline, 44.f, Pending == 0));
	for (const FText& Line : Log)
	{
		Rows.Add(UI.Small(Line));
	}
}

void UDabdabaFactionApp::SetRank(const FMember& Member, int32 Rank)
{
	const TSharedRef<FJsonObject> Payload = CharacterPayload();
	Payload->SetStringField(TEXT("target_character_id"), Member.Id);
	Payload->SetNumberField(TEXT("rank"), Rank);
	CallRpc(TEXT("faction_promote"), Payload, [this](const FJsonObject&) { LoadMembers(); });
}

void UDabdabaFactionApp::LoadMembers()
{
	CallRpc(TEXT("faction_members"), CharacterPayload(), [this](const FJsonObject& Payload)
	{
		Members.Reset();
		MyRank = static_cast<int32>(DabdabaBackendJson::GetInt64(Payload, TEXT("my_rank")));
		bCanManage = DabdabaBackendJson::GetBool(Payload, TEXT("can_manage"));
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (Payload.TryGetArrayField(TEXT("members"), List))
		{
			for (const TSharedPtr<FJsonValue>& Value : *List)
			{
				const TSharedPtr<FJsonObject>* Item = nullptr;
				if (Value.IsValid() && Value->TryGetObject(Item) && Item)
				{
					FMember& Each = Members.AddDefaulted_GetRef();
					Each.Id = DabdabaBackendJson::GetString(**Item, TEXT("character_id"));
					Each.Name = DabdabaBackendJson::GetString(**Item, TEXT("name"));
					Each.Level = static_cast<int32>(DabdabaBackendJson::GetInt64(**Item, TEXT("level")));
					Each.Rank = static_cast<int32>(DabdabaBackendJson::GetInt64(**Item, TEXT("rank")));
					Each.bOnDuty = DabdabaBackendJson::GetBool(**Item, TEXT("on_duty"));
				}
			}
		}
		Redraw();
	});
}

void UDabdabaFactionApp::LoadLog()
{
	CallRpc(TEXT("faction_log"), CharacterPayload(), [this](const FJsonObject& Payload)
	{
		Log.Reset();
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (Payload.TryGetArrayField(TEXT("log"), List))
		{
			for (const TSharedPtr<FJsonValue>& Value : *List)
			{
				const TSharedPtr<FJsonObject>* Item = nullptr;
				if (!Value.IsValid() || !Value->TryGetObject(Item) || !Item)
				{
					continue;
				}
				const FString Actor = DabdabaBackendJson::GetString(**Item, TEXT("actor"));
				const FDateTime When = FDateTime::FromUnixTimestamp(DabdabaBackendJson::GetInt64(**Item, TEXT("created_ms")) / 1000) + FTimespan::FromMinutes(330);
				Log.Add(DabdabaText::Format(FString(TEXT("Faction.Log.")) + DabdabaBackendJson::GetString(**Item, TEXT("action")),
					FText::FromString(Actor.IsEmpty() ? FString(TEXT("-")) : Actor), FText::FromString(DabdabaBackendJson::GetString(**Item, TEXT("target"))),
					static_cast<int32>(DabdabaBackendJson::GetInt64(**Item, TEXT("new_rank"))), FText::AsDate(When, EDateTimeStyle::Short, FText::GetInvariantTimeZone())));
			}
		}
		if (Log.Num() == 0)
		{
			SetStatus(DabdabaText::Get(TEXT("Faction.NoLog")), false);
		}
		Redraw();
	});
}

UWidget* UDabdabaFactionApp::BuildPolice(const FDabdabaUI& UI)
{
	TArray<FDabdabaItem> Rows = { UI.Section(DabdabaText::Get(TEXT("Police.Desk"))), UI.Small(DabdabaText::Get(TEXT("Police.PersonHelp"))) };
	Rows.Add(UI.Row({
		FDabdabaItem(UI.Button(DabdabaText::Get(TEXT("Police.Papers")), [this]()
		{
			const APlayerController* Controller = GetOwningPlayer();
			UDabdabaVehicleInteractionComponent* Interaction = Controller ? Controller->FindComponentByClass<UDabdabaVehicleInteractionComponent>() : nullptr;
			ADabdabaVehiclePawn* Vehicle = NearestVehicle(GetWorld(), GetDabdabaCharacter());
			if (Interaction && Vehicle)
			{
				Interaction->ServerCheckDocuments(Vehicle);
				Close();
			}
			else
			{
				SetStatus(DabdabaText::Get(TEXT("Police.NoVehicle")), true);
			}
		}), 1.f),
		FDabdabaItem(UI.Button(DabdabaText::Get(TEXT("Police.Dust")), [this]()
		{
			UDabdabaArrestComponent* Arrest = UDabdabaArrestComponent::Get(GetDabdabaCharacter());
			ADabdabaVehiclePawn* Vehicle = NearestVehicle(GetWorld(), GetDabdabaCharacter());
			if (Arrest && Vehicle)
			{
				Arrest->ServerDustVehicle(Vehicle);
				SetStatus(DabdabaText::Get(TEXT("Person.Sent")), false);
			}
			else
			{
				SetStatus(DabdabaText::Get(TEXT("Police.NoVehicle")), true);
			}
		}), 1.f) }));
	// Only offences the server saw can be fined; the rest of the list is refused there.
	TArray<UWidget*> Fines;
	for (const TCHAR* Offence : { TEXT("no_helmet"), TEXT("pillion_no_helmet"), TEXT("no_seatbelt"), TEXT("overspeed"), TEXT("red_signal"), TEXT("wrong_way"), TEXT("phone_driving"), TEXT("triple_riding"), TEXT("no_parking") })
	{
		const FName Id(Offence);
		Fines.Add(UI.Button(DabdabaText::Get(TEXT("Offence.") + Id.ToString()), [this, Id]()
		{
			const APlayerController* Controller = GetOwningPlayer();
			UDabdabaVehicleInteractionComponent* Interaction = Controller ? Controller->FindComponentByClass<UDabdabaVehicleInteractionComponent>() : nullptr;
			if (ADabdabaVehiclePawn* Vehicle = Interaction ? NearestVehicle(GetWorld(), GetDabdabaCharacter()) : nullptr)
			{
				Interaction->ServerFineDriver(Vehicle, Id);
				SetStatus(DabdabaText::Get(TEXT("Person.Sent")), false);
			}
			else
			{
				SetStatus(DabdabaText::Get(TEXT("Police.NoVehicle")), true);
			}
		}));
	}
	Rows.Add(UI.Small(DabdabaText::Get(TEXT("Police.FineHelp"))));
	Rows.Add(UI.Wrap(Fines));
	Rows.Add(UI.Section(DabdabaText::Get(TEXT("Police.Cases"))));
	if (Cases.Num() == 0)
	{
		Rows.Add(UI.Small(DabdabaText::Get(TEXT("Police.NoCases"))));
	}
	for (const FDabdabaCaseSummary& Case : Cases)
	{
		const FString CaseId = Case.CaseId;
		const bool bEnough = Case.EvidencePoints >= Case.WarrantThreshold;
		Rows.Add(UI.Box(UI.Row({
			FDabdabaItem(UI.Column({ UI.Text(Case.SuspectPublicName, 15.f, EDabdabaUIColour::Paper, true),
				UI.Small(DabdabaText::Format(TEXT("Police.Evidence"), DabdabaText::Get(TEXT("Crime.") + Case.CrimeId.ToString()), Case.EvidencePoints, Case.WarrantThreshold)) }, 2.f), 1.f),
			FDabdabaItem(Case.bHasWarrant ? static_cast<UWidget*>(UI.Section(DabdabaText::Get(TEXT("Police.HasWarrant")), EDabdabaUIColour::Teal)) : UI.Button(DabdabaText::Get(TEXT("Police.Warrant")), [this, CaseId]()
			{
				if (UDabdabaArrestComponent* Arrest = UDabdabaArrestComponent::Get(GetDabdabaCharacter()))
				{
					Arrest->ServerRequestWarrant(CaseId);
					Arrest->ServerRequestCases();
				}
			}, EDabdabaButtonStyle::Primary, 44.f, bEnough), 0.f, HAlign_Right, VAlign_Center) })));
	}
	return UI.Column(Rows);
}

void UDabdabaFactionApp::LoadApplicants()
{
	CallRpc(TEXT("faction_applications"), CharacterPayload(), [this](const FJsonObject& Payload)
	{
		Applicants.Reset();
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (Payload.TryGetArrayField(TEXT("applications"), List))
		{
			for (const TSharedPtr<FJsonValue>& Value : *List)
			{
				const TSharedPtr<FJsonObject>* Item = nullptr;
				if (Value.IsValid() && Value->TryGetObject(Item) && Item)
				{
					FApplicant& Each = Applicants.AddDefaulted_GetRef();
					Each.Id = DabdabaBackendJson::GetString(**Item, TEXT("id"));
					Each.Name = DabdabaBackendJson::GetString(**Item, TEXT("name"));
					Each.Level = static_cast<int32>(DabdabaBackendJson::GetInt64(**Item, TEXT("level")));
					Each.Civic = DabdabaBackendJson::GetInt64(**Item, TEXT("civic_rep"));
					Each.Street = DabdabaBackendJson::GetInt64(**Item, TEXT("street_rep"));
				}
			}
		}
		if (Applicants.Num() == 0)
		{
			SetStatus(DabdabaText::Get(TEXT("Faction.NoApplications")), false);
		}
		Redraw();
	});
}

void UDabdabaFactionApp::MoveMoney(const TCHAR* RpcId)
{
	if (Amount <= 0)
	{
		SetStatus(DabdabaText::Reason(TEXT("bad_amount")), true);
		return;
	}
	const TSharedRef<FJsonObject> Payload = CharacterPayload();
	Payload->SetNumberField(TEXT("amount"), static_cast<double>(Amount));
	AddKey(Payload);
	CallRpc(RpcId, Payload, [this](const FJsonObject& Reply)
	{
		FactionBank = DabdabaBackendJson::GetInt64(Reply, TEXT("faction_bank"));
		Amount = 0;
		Redraw();
	});
}

ADabdabaCharacter* UDabdabaTaxiApp::FindDriver() const
{
	const ADabdabaCharacter* Me = GetDabdabaCharacter();
	const ADabdabaVehiclePawn* Vehicle = Me ? Cast<ADabdabaVehiclePawn>(Me->GetCurrentVehicle()) : nullptr;
	ADabdabaCharacter* Driver = Vehicle ? Vehicle->GetDriver() : nullptr;
	const UDabdabaJobComponent* Job = Driver && Driver != Me ? UDabdabaJobComponent::Get(Driver) : nullptr;
	return Job && Job->GetActiveJob() == DabdabaJobIds::AutoDriver ? Driver : nullptr;
}

UWidget* UDabdabaTaxiApp::BuildApp(const FDabdabaUI& UI)
{
	const ADabdabaCharacter* Me = GetDabdabaCharacter();
	const UWorld* World = GetWorld();
	bShownInAuto = FindDriver() != nullptr;
	TArray<FDabdabaItem> Rows;
	if (!bShownInAuto || !Me || !World)
	{
		// Autos are real players driving, so a ride starts by getting into one.
		Rows.Add(UI.Para(DabdabaText::Get(TEXT("Taxi.Help")), EDabdabaUIColour::Paper));
		int32 Nearby = 0;
		if (Me && World)
		{
			for (TActorIterator<ADabdabaCharacter> It(World); It; ++It)
			{
				const UDabdabaJobComponent* Job = *It != Me ? UDabdabaJobComponent::Get(*It) : nullptr;
				if (Job && Job->GetActiveJob() == DabdabaJobIds::AutoDriver)
				{
					++Nearby;
					Rows.Add(UI.Row({ FDabdabaItem(UI.Text(DabdabaText::Get(TEXT("Taxi.Auto"))), 1.f),
						UI.Text(DabdabaText::Format(TEXT("Common.Metres"), FMath::RoundToInt(FVector::Dist(It->GetActorLocation(), Me->GetActorLocation()) * 0.01))) }));
				}
			}
		}
		if (Nearby == 0)
		{
			Rows.Add(UI.Small(DabdabaText::Get(TEXT("Taxi.None"))));
		}
		return MainScroll(UI, UI.Column(Rows));
	}
	Rows.Add(UI.Text(DabdabaText::Get(TEXT("Taxi.Where")), 16.f, EDabdabaUIColour::Paper, true));
	UDabdabaInput* Search = UI.Input(DabdabaText::Get(TEXT("Map.Search")), Query, [this](const FString& Text) { Query = Text; }, 60);
	Search->OnSubmit = [this](const FString& Text) { Query = Text; Redraw(); };
	Rows.Add(Search);
	if (const UDabdabaMapSubsystem* Map = World->GetSubsystem<UDabdabaMapSubsystem>())
	{
		for (const FDabdabaMapPlace& Place : Map->Search(Query, Me->GetActorLocation(), 12))
		{
			const FVector To = Place.Location;
			const FText Name = Place.Name;
			Rows.Add(UI.Button(Name, [this, To, Name]()
			{
				if (UDabdabaJobComponent* Job = UDabdabaJobComponent::Get(GetDabdabaCharacter()))
				{
					Job->ServerRequestRide(To);
					SetStatus(DabdabaText::Format(TEXT("Taxi.Asked"), Name), false);
				}
			}, EDabdabaButtonStyle::Row));
		}
	}
	return MainScroll(UI, UI.Column(Rows, 6.f));
}

void UDabdabaTaxiApp::Poll()
{
	if (bShownInAuto != (FindDriver() != nullptr))
	{
		Redraw();
	}
}
