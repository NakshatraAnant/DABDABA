// See BharatWorkApps.h.

#include "UI/Apps/BharatWorkApps.h"

#include "Backend/BharatBackendJson.h"
#include "Character/BharatCharacter.h"
#include "Core/BharatContentSubsystem.h"
#include "Core/BharatTimeSubsystem.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Economy/BharatEconomySubsystem.h"
#include "Economy/BharatEconomyTypes.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "Jobs/BharatJobComponent.h"
#include "Jobs/BharatJobPoint.h"
#include "Jobs/BharatVendorCart.h"
#include "Law/BharatFactionComponent.h"
#include "LiveOps/BharatLiveOpsSubsystem.h"
#include "Net/BharatPlayerController.h"
#include "Net/BharatPlayerState.h"
#include "UI/BharatActionScreens.h"
#include "UI/BharatMapSubsystem.h"
#include "UI/BharatUIManager.h"
#include "Vehicles/BharatVehicleInteractionComponent.h"
#include "Vehicles/BharatVehiclePawn.h"

namespace
{
	constexpr double WorkReachCm = 600.0;
	constexpr int64 EventsHorizonSeconds = 24 * 3600;

	const TArray<EBharatFaction>& JoinableFactions()
	{
		static const TArray<EBharatFaction> Factions = { EBharatFaction::Police, EBharatFaction::Medics, EBharatFaction::CityHall, EBharatFaction::Media,
			EBharatFaction::BichhooCompany, EBharatFaction::LaalTopi, EBharatFaction::SonaSyndicate };
		return Factions;
	}

	FText FactionName(EBharatFaction Faction)
	{
		return BharatText::Get(TEXT("Faction.Name.") + UBharatFactionComponent::FactionId(Faction));
	}

	ABharatVehiclePawn* NearestVehicle(const UWorld* World, const AActor* From)
	{
		ABharatVehiclePawn* Best = nullptr;
		double BestDistance = WorkReachCm;
		if (World && From)
		{
			for (TActorIterator<ABharatVehiclePawn> It(World); It; ++It)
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

TArray<EBharatJobAction> UBharatJobsApp::ActionsFor(FName JobId, EBharatJobStage Stage, bool bHasCart)
{
	using A = EBharatJobAction;
	if (JobId == BharatJobIds::AutoDriver)
	{
		if (Stage == EBharatJobStage::Offer)
		{
			return { A::AcceptMeter, A::AcceptBargain, A::AbandonTask };
		}
		return Stage == EBharatJobStage::Idle ? TArray<A>{ A::RequestTask } : TArray<A>{ A::AbandonTask };
	}
	if (JobId == BharatJobIds::Delivery || JobId == BharatJobIds::Courier)
	{
		return Stage == EBharatJobStage::Idle ? TArray<A>{ A::RequestTask } : TArray<A>{ A::AbandonTask };
	}
	if (JobId == BharatJobIds::Vendor)
	{
		return bHasCart ? TArray<A>{ A::ServeCustomer, A::SetPrice } : TArray<A>{ A::PlaceCart };
	}
	if (JobId == BharatJobIds::Mechanic)
	{
		if (Stage == EBharatJobStage::Minigame)
		{
			return { A::MinigameTap, A::AbandonTask };
		}
		return Stage == EBharatJobStage::Idle ? TArray<A>{ A::StartRepair } : TArray<A>{ A::AbandonTask };
	}
	// The police shift has no task actions of its own.
	return {};
}

FText UBharatJobsApp::ExplainLock(const FString& Reason, int32 UnlockLevel)
{
	FString Licence = Reason;
	if (Reason.StartsWith(TEXT("level_")))
	{
		return BharatText::Format(TEXT("Jobs.NeedsLevel"), UnlockLevel);
	}
	if (Reason != TEXT("licence_suspended") && Licence.RemoveFromStart(TEXT("licence_")))
	{
		return BharatText::Format(TEXT("Jobs.NeedsLicence"), BharatText::Get(TEXT("Licence.") + Licence));
	}
	const FString Key = TEXT("Jobs.Block.") + Reason;
	return BharatText::Has(Key) ? BharatText::Get(Key) : BharatText::Reason(Reason);
}

void UBharatJobsApp::OnShown()
{
	if (UBharatJobComponent* Job = UBharatJobComponent::Get(GetBharatCharacter()))
	{
		Job->OnActiveJobChanged.AddUniqueDynamic(this, &UBharatJobsApp::HandleJob);
		Job->OnTaskStateChanged.AddUniqueDynamic(this, &UBharatJobsApp::HandleTask);
		Job->OnTaskPaid.AddUniqueDynamic(this, &UBharatJobsApp::HandlePaid);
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
				Offer.Id = FName(*BharatBackendJson::GetString(**Item, TEXT("id")));
				Offer.bUnlocked = BharatBackendJson::GetBool(**Item, TEXT("unlocked"));
				Offer.Reason = BharatBackendJson::GetString(**Item, TEXT("reason"));
				Offer.UnlockLevel = static_cast<int32>(BharatBackendJson::GetInt64(**Item, TEXT("unlock_level")));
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

void UBharatJobsApp::HandleJob(FName)
{
	Redraw();
}

void UBharatJobsApp::HandleTask(const FBharatJobTaskState& State)
{
	// Distance changes all the time; only a new stage or queue changes the buttons.
	if (State.Stage != ShownStage || State.QueueLength != ShownQueue)
	{
		Redraw();
	}
}

void UBharatJobsApp::HandlePaid(const FBharatJobPayment& Payment)
{
	if (Payment.bOk)
	{
		SetStatus(BharatText::Format(Payment.bCapped ? TEXT("Jobs.PaidCapped") : TEXT("Jobs.Paid"), BharatText::Rupees(Payment.Pay + Payment.Tip), Payment.Xp), false);
	}
	else
	{
		SetStatus(BharatText::Reason(Payment.Reason), true);
	}
}

double UBharatJobsApp::ServerClock() const
{
	const AGameStateBase* Game = GetWorld() ? GetWorld()->GetGameState() : nullptr;
	return Game ? Game->GetServerWorldTimeSeconds() : 0.0;
}

const ABharatVendorCart* UBharatJobsApp::FindCart() const
{
	if (const UWorld* World = GetWorld())
	{
		for (TActorIterator<ABharatVendorCart> It(World); It; ++It)
		{
			if (It->GetVendor() && It->GetVendor() == GetBharatCharacter())
			{
				return *It;
			}
		}
	}
	return nullptr;
}

AActor* UBharatJobsApp::FindRepairTarget() const
{
	const ABharatCharacter* Me = GetBharatCharacter();
	if (AActor* Vehicle = NearestVehicle(GetWorld(), Me))
	{
		return Vehicle;
	}
	if (Me && GetWorld())
	{
		for (TActorIterator<ABharatJobPoint> It(GetWorld()); It; ++It)
		{
			if (It->Kind == EBharatJobPointKind::RepairBay && FVector::Dist(It->GetActorLocation(), Me->GetActorLocation()) < WorkReachCm)
			{
				return *It;
			}
		}
	}
	return nullptr;
}

void UBharatJobsApp::Act(EBharatJobAction Action, AActor* Target, FName Arg, double Value)
{
	if (UBharatJobComponent* Job = UBharatJobComponent::Get(GetBharatCharacter()))
	{
		FBharatJobActionRequest Request;
		Request.Action = Action;
		Request.Target = Target;
		Request.Arg = Arg;
		Request.Value = Value;
		Job->ServerJobAction(Request);
	}
}

UWidget* UBharatJobsApp::BuildMinigame(const FBharatUI& UI, const FBharatJobTaskState& Task)
{
	// Each beat slides to the line; tapping as it crosses is a clean turn of the spanner.
	const TArray<double> Steps = Task.MinigameSteps;
	Beat = UI.Canvas(FVector2D(420.0, 56.0), [this, Steps](FBharatPainter& P)
	{
		const FVector2f Size = P.Size();
		const float LineX = Size.X * 0.2f;
		P.Box(FVector2f::ZeroVector, Size, 10.f, UBharatUIStyle::Colour(EBharatUIColour::Ink));
		P.NextLayer();
		P.Line({ FVector2f(LineX, 4.f), FVector2f(LineX, Size.Y - 4.f) }, UBharatUIStyle::Colour(EBharatUIColour::Saffron), 3.f);
		const double Now = ServerClock();
		for (const double Step : Steps)
		{
			const float X = LineX + static_cast<float>(Step - Now) * 120.f;
			if (X > 0.f && X < Size.X)
			{
				P.Circle(FVector2f(X, Size.Y * 0.5f), 11.f, UBharatUIStyle::Colour(EBharatUIColour::Paper));
			}
		}
	});
	UBharatButton* Tap = UI.HoldButton(BharatText::Get(TEXT("Jobs.Do.tap")), [this](bool bDown)
	{
		if (bDown)
		{
			Act(EBharatJobAction::MinigameTap, nullptr, NAME_None, ServerClock());
		}
	}, 84.f, EBharatButtonStyle::HudSolid);
	return UI.Column({ UI.Small(BharatText::Get(TEXT("Jobs.MinigameHelp"))), Beat.Get(), FBharatItem(Tap, 0.f, HAlign_Center) }, 10.f);
}

UWidget* UBharatJobsApp::BuildShift(const FBharatUI& UI)
{
	const UBharatJobComponent* Job = UBharatJobComponent::Get(GetBharatCharacter());
	const FName JobId = Job->GetActiveJob();
	const FBharatJobTaskState& Task = Job->GetTaskState();
	const FBharatJobRow* Row = BharatJobs::FindJob(this, JobId);
	const ABharatVendorCart* Cart = FindCart();
	ShownStage = Task.Stage;
	ShownQueue = Task.QueueLength;
	TArray<FBharatItem> Rows = { UI.Heading(BharatText::Get(TEXT("Jobs.Name.") + JobId.ToString()), 26.f) };
	if (!Task.Instruction.IsEmpty())
	{
		Rows.Add(UI.Para(Task.Instruction, EBharatUIColour::Paper, 16.f));
	}
	if (!Task.Target.IsZero())
	{
		const FVector Target = Task.Target;
		const FText Label = Task.Instruction;
		Rows.Add(UI.Button(BharatText::Get(TEXT("Jobs.Gps")), [this, Target, Label]()
		{
			if (UBharatMapSubsystem* Map = GetWorld() ? GetWorld()->GetSubsystem<UBharatMapSubsystem>() : nullptr)
			{
				Map->SetDestination(Label, Target);
				Close();
			}
		}));
	}
	for (const EBharatJobAction Action : ActionsFor(JobId, Task.Stage, Cart != nullptr))
	{
		switch (Action)
		{
		case EBharatJobAction::RequestTask:
			Rows.Add(UI.Button(BharatText::Get(TEXT("Jobs.Do.next")), [this]() { Act(EBharatJobAction::RequestTask); }, EBharatButtonStyle::Primary));
			break;
		case EBharatJobAction::AcceptMeter:
			Rows.Add(UI.Button(BharatText::Get(TEXT("Jobs.Do.meter")), [this]() { Act(EBharatJobAction::AcceptMeter); }, EBharatButtonStyle::Primary));
			break;
		case EBharatJobAction::AcceptBargain:
			if (Row && Row->TaskBargainRangePercent.Num() == 2)
			{
				const int32 Low = Row->TaskBargainRangePercent[0];
				const int32 High = Row->TaskBargainRangePercent[1];
				BargainPercent = FMath::Clamp(BargainPercent, Low, High);
				Rows.Add(UI.Slider(BharatText::Format(TEXT("Jobs.Bargain"), BargainPercent), BargainPercent, Low, High, [this](float Value) { BargainPercent = FMath::RoundToInt(Value); Redraw(); }));
				Rows.Add(UI.Button(BharatText::Get(TEXT("Jobs.Do.bargain")), [this]() { Act(EBharatJobAction::AcceptBargain, nullptr, NAME_None, BargainPercent); }));
			}
			break;
		case EBharatJobAction::AbandonTask:
			Rows.Add(UI.Button(BharatText::Get(TEXT("Jobs.Do.abandon")), [this]() { Act(EBharatJobAction::AbandonTask); }, EBharatButtonStyle::Danger));
			break;
		case EBharatJobAction::PlaceCart:
			Rows.Add(UI.Button(BharatText::Get(TEXT("Jobs.Do.cart")), [this]() { Act(EBharatJobAction::PlaceCart); }, EBharatButtonStyle::Primary));
			break;
		case EBharatJobAction::ServeCustomer:
			Rows.Add(UI.Button(BharatText::Format(TEXT("Jobs.Do.serve"), Task.QueueLength), [this]() { Act(EBharatJobAction::ServeCustomer); }, EBharatButtonStyle::Primary, 44.f, Task.QueueLength > 0));
			break;
		case EBharatJobAction::SetPrice:
			if (Cart && Row)
			{
				const UBharatContentSubsystem* Content = Sub<UBharatContentSubsystem>();
				for (const FBharatCartItem& Item : Cart->GetBoard())
				{
					const FBharatPriceRow* Price = Content ? Content->FindRow<FBharatPriceRow>(BharatEconomyTables::Prices, Item.ItemId) : nullptr;
					const FName ItemId = Item.ItemId;
					const float Low = Row->TaskMinPricePercent;
					const float High = 100.f + Row->TaskMaxMarkupPercent;
					const float Now = Price && Price->Price > 0 ? FMath::Clamp(100.f * Item.UnitPrice / Price->Price, Low, High) : 100.f;
					Rows.Add(UI.Slider(BharatText::Format(TEXT("Jobs.Price"), Price ? FText::FromString(Price->DisplayName) : FText::FromName(ItemId), BharatText::Rupees(Item.UnitPrice), Item.Stock),
						Now, Low, High, [this, ItemId](float Value) { Act(EBharatJobAction::SetPrice, nullptr, ItemId, Value); }));
				}
			}
			break;
		case EBharatJobAction::StartRepair:
			Rows.Add(UI.Small(BharatText::Get(TEXT("Jobs.RepairHelp"))));
			{
				TArray<UWidget*> Kinds;
				for (const FName Kind : BharatJobs::RepairKinds())
				{
					Kinds.Add(UI.Button(BharatText::Get(TEXT("Repair.") + Kind.ToString()), [this, Kind]() { Act(EBharatJobAction::StartRepair, FindRepairTarget(), Kind); }));
				}
				Rows.Add(UI.Wrap(Kinds));
			}
			break;
		case EBharatJobAction::MinigameTap:
			Rows.Add(BuildMinigame(UI, Task));
			break;
		}
	}
	Rows.Add(UI.Button(BharatText::Get(TEXT("Jobs.End")), [this]()
	{
		if (UBharatJobComponent* Each = UBharatJobComponent::Get(GetBharatCharacter()))
		{
			Each->ServerEndShift();
		}
	}));
	return UI.Column(Rows);
}

UWidget* UBharatJobsApp::BuildApp(const FBharatUI& UI)
{
	Beat = nullptr;
	const UBharatJobComponent* Job = UBharatJobComponent::Get(GetBharatCharacter());
	if (Job && !Job->GetActiveJob().IsNone())
	{
		return MainScroll(UI, BuildShift(UI));
	}
	ShownStage = EBharatJobStage::Idle;
	TArray<FBharatItem> Rows;
	if (!bLoaded)
	{
		Rows.Add(UI.Para(BharatText::Get(TEXT("Common.Loading"))));
	}
	for (const FOffer& Offer : Offers)
	{
		const FName Id = Offer.Id;
		const FText Under = Offer.bUnlocked ? BharatText::Format(TEXT("Jobs.Pay"), BharatText::Rupees(Offer.PayLow), BharatText::Rupees(Offer.PayHigh))
			: UBharatJobsApp::ExplainLock(Offer.Reason, Offer.UnlockLevel);
		Rows.Add(UI.Box(UI.Row({
			FBharatItem(UI.Column({ UI.Text(BharatText::Get(TEXT("Jobs.Name.") + Id.ToString()), 16.f, EBharatUIColour::Paper, true), UI.Small(Under) }, 2.f), 1.f),
			FBharatItem(UI.Button(BharatText::Get(TEXT("Jobs.Start")), [this, Id]()
			{
				if (UBharatJobComponent* Each = UBharatJobComponent::Get(GetBharatCharacter()))
				{
					Each->ServerStartShift(Id);
				}
			}, EBharatButtonStyle::Primary, 44.f, Offer.bUnlocked), 0.f, HAlign_Right, VAlign_Center) })));
	}
	if (const UBharatLiveOpsSubsystem* LiveOps = Sub<UBharatLiveOpsSubsystem>())
	{
		const int64 Now = LiveOps->GetNowUnix();
		TArray<FBharatItem> Events;
		for (const FBharatEventOccurrence& Event : LiveOps->GetUpcoming(Now, EventsHorizonSeconds))
		{
			const int64 Minutes = FMath::Max<int64>(0, (Event.StartUnix - Now + 59) / 60);
			Events.Add(UI.Row({ FBharatItem(UI.Text(FText::FromString(Event.DisplayName)), 1.f),
				FBharatItem(UI.Small(Event.IsActive(Now) ? BharatText::Get(TEXT("Events.Now")) : BharatText::Format(TEXT("Events.StartsIn"), FText::AsNumber(Minutes)), EBharatUIColour::Saffron)) }));
		}
		if (Events.Num() > 0)
		{
			Rows.Add(UI.Section(BharatText::Get(TEXT("Events.Title"))));
			Rows.Append(Events);
		}
	}
	return MainScroll(UI, UI.Column(Rows));
}

void UBharatJobsApp::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (Beat)
	{
		// The minigame bar moves, so it needs every frame.
		Beat->Repaint();
	}
}

void UBharatFactionApp::OnShown()
{
	const ABharatCharacter* Me = GetBharatCharacter();
	if (UBharatArrestComponent* Arrest = UBharatArrestComponent::Get(Me))
	{
		Arrest->OnCasesReceived.AddUniqueDynamic(this, &UBharatFactionApp::HandleCases);
		const UBharatFactionComponent* Faction = UBharatFactionComponent::Get(Me);
		if (Faction && Faction->IsPoliceOnDuty())
		{
			Arrest->ServerRequestCases();
		}
	}
	if (UBharatFactionComponent* Faction = UBharatFactionComponent::Get(Me))
	{
		Faction->OnDutyChanged.AddUniqueDynamic(this, &UBharatFactionApp::HandleDuty);
	}
}

void UBharatFactionApp::HandleCases(const TArray<FBharatCaseSummary>& InCases)
{
	Cases = InCases;
	Redraw();
}

void UBharatFactionApp::HandleDuty(bool bOnDuty)
{
	if (UBharatArrestComponent* Arrest = bOnDuty ? UBharatArrestComponent::Get(GetBharatCharacter()) : nullptr)
	{
		Arrest->ServerRequestCases();
	}
	Redraw();
}

void UBharatFactionApp::Poll()
{
	const UBharatFactionComponent* Faction = UBharatFactionComponent::Get(GetBharatCharacter());
	const uint32 Now = Faction ? HashCombine(GetTypeHash(static_cast<uint8>(Faction->GetFaction())), GetTypeHash(Faction->GetRank() * 2 + (Faction->IsOnDuty() ? 1 : 0))) : 0;
	if (Now != Shown)
	{
		Shown = Now;
		Redraw();
	}
}

UWidget* UBharatFactionApp::BuildApp(const FBharatUI& UI)
{
	const UBharatFactionComponent* Faction = UBharatFactionComponent::Get(GetBharatCharacter());
	return MainScroll(UI, Faction && Faction->GetFaction() != EBharatFaction::None ? BuildMember(UI) : BuildJoin(UI));
}

UWidget* UBharatFactionApp::BuildJoin(const FBharatUI& UI)
{
	TArray<FBharatItem> Rows = { UI.Para(BharatText::Get(TEXT("Faction.JoinHelp"))) };
	for (const EBharatFaction Each : JoinableFactions())
	{
		const FString Id = UBharatFactionComponent::FactionId(Each);
		Rows.Add(UI.Box(UI.Row({
			FBharatItem(UI.Column({ UI.Text(FactionName(Each), 16.f, EBharatUIColour::Paper, true), UI.Small(BharatText::Get(TEXT("Faction.About.") + Id)) }, 2.f), 1.f),
			FBharatItem(UI.Button(BharatText::Get(TEXT("Faction.Apply")), [this, Id]()
			{
				const TSharedRef<FJsonObject> Payload = CharacterPayload();
				Payload->SetStringField(TEXT("faction_id"), Id);
				CallRpc(TEXT("faction_apply"), Payload, [this](const FJsonObject&) { SetStatus(BharatText::Get(TEXT("Faction.Applied")), false); });
			}, EBharatButtonStyle::Outline, 44.f, Pending == 0), 0.f, HAlign_Right, VAlign_Center) })));
	}
	return UI.Column(Rows);
}

UWidget* UBharatFactionApp::BuildMember(const FBharatUI& UI)
{
	const UBharatFactionComponent* Faction = UBharatFactionComponent::Get(GetBharatCharacter());
	TArray<FBharatItem> Rows = {
		UI.Heading(FactionName(Faction->GetFaction()), 28.f),
		UI.Text(BharatText::Format(TEXT("Faction.Rank"), Faction->GetRank())),
		UI.Toggle(BharatText::Get(TEXT("Faction.Duty")), Faction->IsOnDuty(), [this](bool bOn)
		{
			if (UBharatFactionComponent* Each = UBharatFactionComponent::Get(GetBharatCharacter()))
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
		Rows.Add(UI.Button(BharatText::Get(TEXT("App.Heist.Title")), [this]()
		{
			UBharatUIManager* Manager = GetManager();
			Close();
			if (Manager)
			{
				Manager->OpenScreen(UBharatHeistScreen::StaticClass(), FString());
			}
		}));
	}
	Rows.Add(UI.Section(BharatText::Get(TEXT("Faction.Bank"))));
	if (FactionBank >= 0)
	{
		Rows.Add(UI.Text(BharatText::Format(TEXT("Faction.BankBalance"), BharatText::Rupees(FactionBank))));
	}
	Rows.Add(UI.Row({
		FBharatItem(UI.Input(BharatText::Get(TEXT("Bank.Amount")), Amount > 0 ? FString::Printf(TEXT("%lld"), Amount) : FString(), [this](const FString& Text) { Amount = FCString::Atoi64(*Text); }, 9), 1.f),
		UI.Button(BharatText::Get(TEXT("Bank.Deposit")), [this]() { MoveMoney(TEXT("faction_bank_deposit")); }, EBharatButtonStyle::Outline, 44.f, Pending == 0),
		UI.Button(BharatText::Get(TEXT("Bank.Withdraw")), [this]() { MoveMoney(TEXT("faction_bank_withdraw")); }, EBharatButtonStyle::Outline, 44.f, Pending == 0) }));
	Rows.Add(UI.Section(BharatText::Get(TEXT("Faction.Applications"))));
	Rows.Add(UI.Button(BharatText::Get(TEXT("Faction.ShowApplications")), [this]() { LoadApplicants(); }));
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
			FBharatItem(UI.Column({ UI.Text(FText::FromString(Each.Name), 15.f, EBharatUIColour::Paper, true), UI.Small(BharatText::Format(TEXT("Faction.Applicant"), Each.Level, Each.Civic, Each.Street)) }, 2.f), 1.f),
			UI.Button(BharatText::Get(TEXT("Faction.Accept")), Review(true), EBharatButtonStyle::Primary),
			UI.Button(BharatText::Get(TEXT("Faction.Refuse")), Review(false)) })));
	}
	Rows.Add(UI.Button(BharatText::Get(TEXT("Faction.Leave")), [this]()
	{
		Confirm(BharatText::Get(TEXT("Faction.Leave")), BharatText::Get(TEXT("Faction.LeaveBody")), BharatText::Get(TEXT("Faction.Leave")), [this]()
		{
			CallRpc(TEXT("faction_leave"), CharacterPayload(), [this](const FJsonObject&) { SetStatus(BharatText::Get(TEXT("Faction.Left")), false); });
		});
	}, EBharatButtonStyle::Danger));
	return UI.Column(Rows);
}

UWidget* UBharatFactionApp::BuildPolice(const FBharatUI& UI)
{
	TArray<FBharatItem> Rows = { UI.Section(BharatText::Get(TEXT("Police.Desk"))), UI.Small(BharatText::Get(TEXT("Police.PersonHelp"))) };
	Rows.Add(UI.Row({
		FBharatItem(UI.Button(BharatText::Get(TEXT("Police.Papers")), [this]()
		{
			const APlayerController* Controller = GetOwningPlayer();
			UBharatVehicleInteractionComponent* Interaction = Controller ? Controller->FindComponentByClass<UBharatVehicleInteractionComponent>() : nullptr;
			ABharatVehiclePawn* Vehicle = NearestVehicle(GetWorld(), GetBharatCharacter());
			if (Interaction && Vehicle)
			{
				Interaction->ServerCheckDocuments(Vehicle);
				Close();
			}
			else
			{
				SetStatus(BharatText::Get(TEXT("Police.NoVehicle")), true);
			}
		}), 1.f),
		FBharatItem(UI.Button(BharatText::Get(TEXT("Police.Dust")), [this]()
		{
			UBharatArrestComponent* Arrest = UBharatArrestComponent::Get(GetBharatCharacter());
			ABharatVehiclePawn* Vehicle = NearestVehicle(GetWorld(), GetBharatCharacter());
			if (Arrest && Vehicle)
			{
				Arrest->ServerDustVehicle(Vehicle);
				SetStatus(BharatText::Get(TEXT("Person.Sent")), false);
			}
			else
			{
				SetStatus(BharatText::Get(TEXT("Police.NoVehicle")), true);
			}
		}), 1.f) }));
	// Only offences the server saw can be fined; the rest of the list is refused there.
	TArray<UWidget*> Fines;
	for (const TCHAR* Offence : { TEXT("no_helmet"), TEXT("pillion_no_helmet"), TEXT("no_seatbelt"), TEXT("overspeed"), TEXT("red_signal"), TEXT("wrong_way"), TEXT("phone_driving"), TEXT("triple_riding"), TEXT("no_parking") })
	{
		const FName Id(Offence);
		Fines.Add(UI.Button(BharatText::Get(TEXT("Offence.") + Id.ToString()), [this, Id]()
		{
			const APlayerController* Controller = GetOwningPlayer();
			UBharatVehicleInteractionComponent* Interaction = Controller ? Controller->FindComponentByClass<UBharatVehicleInteractionComponent>() : nullptr;
			if (ABharatVehiclePawn* Vehicle = Interaction ? NearestVehicle(GetWorld(), GetBharatCharacter()) : nullptr)
			{
				Interaction->ServerFineDriver(Vehicle, Id);
				SetStatus(BharatText::Get(TEXT("Person.Sent")), false);
			}
			else
			{
				SetStatus(BharatText::Get(TEXT("Police.NoVehicle")), true);
			}
		}));
	}
	Rows.Add(UI.Small(BharatText::Get(TEXT("Police.FineHelp"))));
	Rows.Add(UI.Wrap(Fines));
	Rows.Add(UI.Section(BharatText::Get(TEXT("Police.Cases"))));
	if (Cases.Num() == 0)
	{
		Rows.Add(UI.Small(BharatText::Get(TEXT("Police.NoCases"))));
	}
	for (const FBharatCaseSummary& Case : Cases)
	{
		const FString CaseId = Case.CaseId;
		const bool bEnough = Case.EvidencePoints >= Case.WarrantThreshold;
		Rows.Add(UI.Box(UI.Row({
			FBharatItem(UI.Column({ UI.Text(Case.SuspectPublicName, 15.f, EBharatUIColour::Paper, true),
				UI.Small(BharatText::Format(TEXT("Police.Evidence"), BharatText::Get(TEXT("Crime.") + Case.CrimeId.ToString()), Case.EvidencePoints, Case.WarrantThreshold)) }, 2.f), 1.f),
			FBharatItem(Case.bHasWarrant ? static_cast<UWidget*>(UI.Section(BharatText::Get(TEXT("Police.HasWarrant")), EBharatUIColour::Teal)) : UI.Button(BharatText::Get(TEXT("Police.Warrant")), [this, CaseId]()
			{
				if (UBharatArrestComponent* Arrest = UBharatArrestComponent::Get(GetBharatCharacter()))
				{
					Arrest->ServerRequestWarrant(CaseId);
					Arrest->ServerRequestCases();
				}
			}, EBharatButtonStyle::Primary, 44.f, bEnough), 0.f, HAlign_Right, VAlign_Center) })));
	}
	return UI.Column(Rows);
}

void UBharatFactionApp::LoadApplicants()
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
					Each.Id = BharatBackendJson::GetString(**Item, TEXT("id"));
					Each.Name = BharatBackendJson::GetString(**Item, TEXT("name"));
					Each.Level = static_cast<int32>(BharatBackendJson::GetInt64(**Item, TEXT("level")));
					Each.Civic = BharatBackendJson::GetInt64(**Item, TEXT("civic_rep"));
					Each.Street = BharatBackendJson::GetInt64(**Item, TEXT("street_rep"));
				}
			}
		}
		if (Applicants.Num() == 0)
		{
			SetStatus(BharatText::Get(TEXT("Faction.NoApplications")), false);
		}
		Redraw();
	});
}

void UBharatFactionApp::MoveMoney(const TCHAR* RpcId)
{
	if (Amount <= 0)
	{
		SetStatus(BharatText::Reason(TEXT("bad_amount")), true);
		return;
	}
	const TSharedRef<FJsonObject> Payload = CharacterPayload();
	Payload->SetNumberField(TEXT("amount"), static_cast<double>(Amount));
	AddKey(Payload);
	CallRpc(RpcId, Payload, [this](const FJsonObject& Reply)
	{
		FactionBank = BharatBackendJson::GetInt64(Reply, TEXT("faction_bank"));
		Amount = 0;
		Redraw();
	});
}

ABharatCharacter* UBharatTaxiApp::FindDriver() const
{
	const ABharatCharacter* Me = GetBharatCharacter();
	const ABharatVehiclePawn* Vehicle = Me ? Cast<ABharatVehiclePawn>(Me->GetCurrentVehicle()) : nullptr;
	ABharatCharacter* Driver = Vehicle ? Vehicle->GetDriver() : nullptr;
	const UBharatJobComponent* Job = Driver && Driver != Me ? UBharatJobComponent::Get(Driver) : nullptr;
	return Job && Job->GetActiveJob() == BharatJobIds::AutoDriver ? Driver : nullptr;
}

UWidget* UBharatTaxiApp::BuildApp(const FBharatUI& UI)
{
	const ABharatCharacter* Me = GetBharatCharacter();
	const UWorld* World = GetWorld();
	bShownInAuto = FindDriver() != nullptr;
	TArray<FBharatItem> Rows;
	if (!bShownInAuto || !Me || !World)
	{
		// Autos are real players driving, so a ride starts by getting into one.
		Rows.Add(UI.Para(BharatText::Get(TEXT("Taxi.Help")), EBharatUIColour::Paper));
		int32 Nearby = 0;
		if (Me && World)
		{
			for (TActorIterator<ABharatCharacter> It(World); It; ++It)
			{
				const UBharatJobComponent* Job = *It != Me ? UBharatJobComponent::Get(*It) : nullptr;
				if (Job && Job->GetActiveJob() == BharatJobIds::AutoDriver)
				{
					++Nearby;
					Rows.Add(UI.Row({ FBharatItem(UI.Text(BharatText::Get(TEXT("Taxi.Auto"))), 1.f),
						UI.Text(BharatText::Format(TEXT("Common.Metres"), FMath::RoundToInt(FVector::Dist(It->GetActorLocation(), Me->GetActorLocation()) * 0.01))) }));
				}
			}
		}
		if (Nearby == 0)
		{
			Rows.Add(UI.Small(BharatText::Get(TEXT("Taxi.None"))));
		}
		return MainScroll(UI, UI.Column(Rows));
	}
	Rows.Add(UI.Text(BharatText::Get(TEXT("Taxi.Where")), 16.f, EBharatUIColour::Paper, true));
	UBharatInput* Search = UI.Input(BharatText::Get(TEXT("Map.Search")), Query, [this](const FString& Text) { Query = Text; }, 60);
	Search->OnSubmit = [this](const FString& Text) { Query = Text; Redraw(); };
	Rows.Add(Search);
	if (const UBharatMapSubsystem* Map = World->GetSubsystem<UBharatMapSubsystem>())
	{
		for (const FBharatMapPlace& Place : Map->Search(Query, Me->GetActorLocation(), 12))
		{
			const FVector To = Place.Location;
			const FText Name = Place.Name;
			Rows.Add(UI.Button(Name, [this, To, Name]()
			{
				if (UBharatJobComponent* Job = UBharatJobComponent::Get(GetBharatCharacter()))
				{
					Job->ServerRequestRide(To);
					SetStatus(BharatText::Format(TEXT("Taxi.Asked"), Name), false);
				}
			}, EBharatButtonStyle::Row));
		}
	}
	return MainScroll(UI, UI.Column(Rows, 6.f));
}

void UBharatTaxiApp::Poll()
{
	if (bShownInAuto != (FindDriver() != nullptr))
	{
		Redraw();
	}
}
