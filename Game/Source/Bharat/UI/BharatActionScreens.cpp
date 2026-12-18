// See BharatActionScreens.h.

#include "UI/BharatActionScreens.h"

#include "Character/BharatCharacter.h"
#include "Core/BharatContentSubsystem.h"
#include "Core/BharatTimeSubsystem.h"
#include "Economy/BharatEconomySubsystem.h"
#include "Economy/BharatEconomyTypes.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Jobs/BharatJobComponent.h"
#include "Jobs/BharatVendorCart.h"
#include "Law/BharatArrestComponent.h"
#include "Law/BharatFactionComponent.h"
#include "Law/BharatLawTypes.h"
#include "Law/BharatWantedComponent.h"
#include "Net/BharatPlayerController.h"
#include "Net/BharatPlayerState.h"
#include "Phone/BharatPhoneComponent.h"
#include "Social/BharatSafetySubsystem.h"
#include "UI/BharatClientSettings.h"
#include "UI/BharatUIManager.h"
#include "Vehicles/BharatRtoTest.h"
#include "Vehicles/BharatVehicleTypes.h"

namespace
{
	const TArray<int32>& TipChoices()
	{
		static const TArray<int32> Tips = { 0, 50, 100 };
		return Tips;
	}

	const UBharatContentSubsystem* ActionContent(const UBharatScreen& Screen)
	{
		return Screen.Sub<UBharatContentSubsystem>();
	}

	FText HeistName(const UBharatScreen& Screen, FName HeistId)
	{
		const UBharatContentSubsystem* Content = ActionContent(Screen);
		const FBharatHeistRow* Row = Content ? Content->FindRow<FBharatHeistRow>(BharatLawTables::Heists, HeistId) : nullptr;
		return Row ? FText::FromString(Row->DisplayName) : FText::FromName(HeistId);
	}

	FText ClockText(int64 Seconds)
	{
		const int64 Left = FMath::Max<int64>(0, Seconds);
		return FText::FromString(FString::Printf(TEXT("%lld:%02lld"), Left / 60, Left % 60));
	}
}

TArray<FName> FBharatPersonFacts::Actions() const
{
	TArray<FName> Out;
	if (bOfficerOnDuty)
	{
		if (bTargetCuffed)
		{
			Out.Append({ TEXT("escort"), TEXT("frisk"), TEXT("book"), TEXT("uncuff") });
		}
		else
		{
			Out.Add(TEXT("cuff"));
			if (bTargetWanted)
			{
				Out.Add(TEXT("special_unit"));
			}
		}
	}
	if (bLeadsWaitingCrew)
	{
		Out.Add(TEXT("crew"));
	}
	if (bTargetIsMechanic)
	{
		Out.Add(TEXT("repair"));
	}
	if (!bContact)
	{
		Out.Add(TEXT("contact"));
	}
	if (bTargetWanted && !bOfficerOnDuty)
	{
		Out.Add(TEXT("witness"));
	}
	Out.Append({ TEXT("report"), TEXT("block") });
	return Out;
}

ABharatCharacter* UBharatPersonScreen::FindTarget() const
{
	const UWorld* World = GetWorld();
	if (World && !Argument.IsEmpty())
	{
		for (TActorIterator<ABharatCharacter> It(World); It; ++It)
		{
			const ABharatPlayerState* State = It->GetPlayerState<ABharatPlayerState>();
			if (State && State->GetNakamaUserId() == Argument)
			{
				return *It;
			}
		}
	}
	return nullptr;
}

FBharatPersonFacts UBharatPersonScreen::ReadFacts(const ABharatCharacter* Target) const
{
	FBharatPersonFacts Facts;
	const ABharatCharacter* Me = GetBharatCharacter();
	const UBharatFactionComponent* Faction = UBharatFactionComponent::Get(Me);
	const UBharatWantedComponent* Wanted = UBharatWantedComponent::Get(Target);
	const UBharatArrestComponent* Arrest = UBharatArrestComponent::Get(Target);
	const UBharatJobComponent* Job = UBharatJobComponent::Get(Target);
	const UBharatCrimeComponent* Crime = UBharatCrimeComponent::Get(Me);
	const UBharatPhoneComponent* Phone = UBharatPhoneComponent::Get(GetOwningPlayer());
	Facts.bOfficerOnDuty = Faction && Faction->IsPoliceOnDuty();
	Facts.bTargetWanted = Wanted && Wanted->GetFirLevel() > 0;
	Facts.bTargetCuffed = Arrest && Arrest->IsCuffed();
	Facts.bTargetIsMechanic = Job && Job->GetActiveJob() == TEXT("mechanic");
	Facts.bLeadsWaitingCrew = Crime && Crime->GetHeistView().bIsLeader && !Crime->GetHeistView().bRunning;
	Facts.bContact = Phone && Phone->GetContacts().ContainsByPredicate([this](const FBharatPhoneContact& Each) { return Each.UserId == Argument; });
	return Facts;
}

UWidget* UBharatPersonScreen::BuildApp(const FBharatUI& UI)
{
	const ABharatCharacter* Target = FindTarget();
	const ABharatPlayerState* State = Target ? Target->GetPlayerState<ABharatPlayerState>() : nullptr;
	if (!State)
	{
		Shown.Reset();
		return UI.Para(BharatText::Get(TEXT("Person.Gone")));
	}
	Shown = ReadFacts(Target).Actions();
	TArray<UWidget*> Buttons;
	for (const FName Action : Shown)
	{
		const bool bSerious = Action == TEXT("report") || Action == TEXT("block");
		Buttons.Add(UI.Button(BharatText::Get(TEXT("Person.Do.") + Action.ToString()), [this, Action]() { Do(Action); }, bSerious ? EBharatButtonStyle::Danger : EBharatButtonStyle::Outline));
	}
	TArray<FBharatItem> Rows = { UI.Heading(State->GetPublicName(), 26.f), UI.Wrap(Buttons, 10.f) };
	if (Shown.Contains(TEXT("repair")))
	{
		TArray<UWidget*> Tips;
		for (const int32 Tip : TipChoices())
		{
			Tips.Add(UI.Button(Tip > 0 ? BharatText::Format(TEXT("Person.Tip"), BharatText::Rupees(Tip)) : BharatText::Get(TEXT("Person.NoTip")), [this, Tip]()
			{
				if (UBharatJobComponent* Job = UBharatJobComponent::Get(GetBharatCharacter()))
				{
					Job->ServerApproveRepair(FindTarget(), Tip);
					SetStatus(BharatText::Get(TEXT("Person.Sent")), false);
				}
			}));
		}
		Rows.Add(UI.Small(BharatText::Get(TEXT("Person.RepairNote"))));
		Rows.Add(UI.Wrap(Tips));
	}
	return MainScroll(UI, UI.Column(Rows, 12.f));
}

void UBharatPersonScreen::Poll()
{
	const ABharatCharacter* Target = FindTarget();
	const TArray<FName> Now = Target ? ReadFacts(Target).Actions() : TArray<FName>();
	if (Now != Shown)
	{
		Redraw();
	}
}

void UBharatPersonScreen::Do(FName Action)
{
	ABharatCharacter* Me = GetBharatCharacter();
	ABharatCharacter* Target = FindTarget();
	const ABharatPlayerState* State = Target ? Target->GetPlayerState<ABharatPlayerState>() : nullptr;
	UBharatArrestComponent* Arrest = UBharatArrestComponent::Get(Me);
	UBharatFactionComponent* Faction = UBharatFactionComponent::Get(Me);
	if (!Me || !State)
	{
		Redraw();
		return;
	}
	if (Action == TEXT("report"))
	{
		if (UBharatUIManager* Manager = GetManager())
		{
			const FString UserId = Argument;
			const FString Name = State->GetPublicName().ToString();
			Close();
			Manager->OpenReport(UserId, Name);
		}
		return;
	}
	if (Action == TEXT("block"))
	{
		Confirm(BharatText::Get(TEXT("Person.BlockTitle")), BharatText::Get(TEXT("Person.BlockBody")), BharatText::Get(TEXT("Person.Do.block")), [this]()
		{
			if (UBharatSafetySubsystem* Safety = Sub<UBharatSafetySubsystem>())
			{
				Safety->SetBlocked(Argument, true);
			}
			Close();
		});
		return;
	}
	if (Action == TEXT("contact"))
	{
		if (UBharatPhoneComponent* Phone = UBharatPhoneComponent::Get(GetOwningPlayer()))
		{
			Phone->ShareContact(Target->GetPlayerState());
		}
	}
	else if (Action == TEXT("crew"))
	{
		if (UBharatCrimeComponent* Crime = UBharatCrimeComponent::Get(Me))
		{
			Crime->ServerInviteToCrew(Target);
		}
	}
	else if (Action == TEXT("witness"))
	{
		if (UBharatWantedComponent* Wanted = UBharatWantedComponent::Get(Me))
		{
			Wanted->ServerReportWitnessedCrime(Target);
		}
	}
	else if (Action == TEXT("special_unit") && Faction)
	{
		Faction->ServerCallSpecialUnit(Target);
	}
	else if (Action == TEXT("repair"))
	{
		// The tip buttons below finish this one.
		SetStatus(BharatText::Get(TEXT("Person.RepairNote")), false);
		return;
	}
	else if (Arrest)
	{
		if (Action == TEXT("cuff"))
		{
			Arrest->ServerCuff(Target);
		}
		else if (Action == TEXT("uncuff"))
		{
			Arrest->ServerUncuff(Target);
		}
		else if (Action == TEXT("escort"))
		{
			Arrest->ServerToggleEscort(Target);
		}
		else if (Action == TEXT("frisk"))
		{
			Arrest->ServerFrisk(Target);
		}
		else if (Action == TEXT("book"))
		{
			Arrest->ServerBook(Target);
		}
	}
	SetStatus(BharatText::Get(TEXT("Person.Sent")), false);
}

bool UBharatHeistScreen::ParseInvite(const FString& Invite, FName& OutHeist, FString& OutLeader)
{
	FString Heist;
	if (!Invite.Split(TEXT("|"), &Heist, &OutLeader) || Heist.IsEmpty())
	{
		return false;
	}
	OutHeist = FName(*Heist);
	return true;
}

void UBharatHeistScreen::OnShown()
{
	if (UBharatCrimeComponent* Crime = UBharatCrimeComponent::Get(GetBharatCharacter()))
	{
		Crime->OnHeistViewChanged.AddUniqueDynamic(this, &UBharatHeistScreen::HandleView);
	}
}

void UBharatHeistScreen::HandleView(const FBharatHeistView&)
{
	Redraw();
}

UWidget* UBharatHeistScreen::BuildApp(const FBharatUI& UI)
{
	TArray<FBharatItem> Rows;
	const UBharatCrimeComponent* Crime = UBharatCrimeComponent::Get(GetBharatCharacter());
	auto Act = [this](TFunction<void(UBharatCrimeComponent&)> Call)
	{
		return [this, Call]()
		{
			if (UBharatCrimeComponent* Each = UBharatCrimeComponent::Get(GetBharatCharacter()))
			{
				Call(*Each);
			}
		};
	};
	FName InvitedTo;
	FString Leader;
	if (ParseInvite(Argument, InvitedTo, Leader))
	{
		auto Answer = [this](bool bYes)
		{
			return [this, bYes]()
			{
				if (UBharatCrimeComponent* Each = UBharatCrimeComponent::Get(GetBharatCharacter()))
				{
					Each->ServerAnswerInvite(bYes);
				}
				Argument.Reset();
				Redraw();
			};
		};
		Rows.Add(UI.Box(UI.Column({
			UI.Text(BharatText::Format(TEXT("Heist.Invite"), FText::FromString(Leader), HeistName(*this, InvitedTo)), 16.f, EBharatUIColour::Paper, true),
			UI.Row({ FBharatItem(UI.Button(BharatText::Get(TEXT("Heist.Join")), Answer(true), EBharatButtonStyle::Primary), 1.f), FBharatItem(UI.Button(BharatText::Get(TEXT("Heist.Refuse")), Answer(false)), 1.f) }) })));
	}
	const FBharatHeistView View = Crime ? Crime->GetHeistView() : FBharatHeistView();
	if (!View.HeistId.IsNone())
	{
		Rows.Add(UI.Section(HeistName(*this, View.HeistId)));
		if (!View.Message.IsEmpty())
		{
			Rows.Add(UI.Para(View.Message, EBharatUIColour::Paper));
		}
		for (const FText& Name : View.CrewNames)
		{
			Rows.Add(UI.Text(Name));
		}
		if (View.bRunning)
		{
			Rows.Add(UI.Text(BharatText::Get(TEXT("Heist.Stage.") + View.Stage), 16.f, EBharatUIColour::Paper, true));
			Rows.Add(UI.Bar(View.StageProgress, EBharatUIColour::Saffron, 8.f));
			if (View.bPoliceAlerted)
			{
				Rows.Add(UI.Text(BharatText::Get(TEXT("Heist.Alerted")), 14.f, EBharatUIColour::Siren, true));
			}
		}
		else
		{
			Rows.Add(UI.Small(BharatText::Get(View.bIsLeader ? TEXT("Heist.InviteHelp") : TEXT("Heist.WaitForLeader"))));
			if (View.bIsLeader)
			{
				Rows.Add(UI.Button(BharatText::Get(TEXT("Heist.Start")), Act([](UBharatCrimeComponent& Each) { Each.ServerStartHeist(); }), EBharatButtonStyle::Primary));
			}
		}
		Rows.Add(UI.Button(BharatText::Get(TEXT("Heist.Leave")), Act([](UBharatCrimeComponent& Each) { Each.ServerLeaveCrew(); }), EBharatButtonStyle::Danger));
		return MainScroll(UI, UI.Column(Rows));
	}
	const UBharatContentSubsystem* Content = ActionContent(*this);
	const UDataTable* Table = Content ? Content->GetTable(BharatLawTables::Heists) : nullptr;
	if (Table)
	{
		Table->ForeachRow<FBharatHeistRow>(TEXT("Heists"), [this, &UI, &Rows, &Act](const FName& Id, const FBharatHeistRow& Row)
		{
			const FText Facts = BharatText::Format(TEXT("Heist.Facts"), Row.CrewMin, Row.CrewMax, Row.MinCrewLevel, Row.MinPoliceOnline);
			Rows.Add(UI.Box(UI.Row({
				FBharatItem(UI.Column({ UI.Text(FText::FromString(Row.DisplayName), 16.f, EBharatUIColour::Paper, true), UI.Small(Facts) }, 2.f), 1.f),
				FBharatItem(UI.Button(BharatText::Get(TEXT("Heist.Plan")), Act([Id](UBharatCrimeComponent& Each) { Each.ServerPlanHeist(Id); })), 0.f, HAlign_Right, VAlign_Center) })));
		});
	}
	if (Rows.Num() == 0)
	{
		Rows.Add(UI.Para(BharatText::Get(TEXT("Heist.None"))));
	}
	return MainScroll(UI, UI.Column(Rows));
}

UWidget* UBharatCustodyScreen::Build(const FBharatUI& UI)
{
	const UBharatArrestComponent* Arrest = UBharatArrestComponent::Get(GetBharatCharacter());
	const bool bJailed = Arrest && Arrest->IsJailed();
	TimeLeft = UI.Text(FText::GetEmpty(), 16.f, EBharatUIColour::Paper, true);
	TArray<FBharatItem> Rows = {
		UI.Heading(BharatText::Get(bJailed ? TEXT("Custody.Jailed") : TEXT("Custody.Cuffed")), 26.f),
		bJailed ? static_cast<UWidget*>(TimeLeft.Get()) : UI.Para(BharatText::Get(TEXT("Custody.CuffedHelp"))),
		StatusLine(UI) };
	if (bJailed)
	{
		Rows.Add(UI.Button(BharatText::Get(TEXT("Custody.Bail")), [this]()
		{
			Confirm(BharatText::Get(TEXT("Custody.Bail")), BharatText::Get(TEXT("Custody.BailBody")), BharatText::Get(TEXT("Custody.PayBail")), [this]()
			{
				if (UBharatArrestComponent* Each = UBharatArrestComponent::Get(GetBharatCharacter()))
				{
					Each->ServerPayBail();
				}
			});
		}, EBharatButtonStyle::Primary));
	}
	UCanvasPanel* Panel = UI.Panel();
	FBharatUI::Place(Panel, UI.Sized(UI.Box(UI.Column(Rows), EBharatUIColour::Panel, 12.f, FMargin(14.f)), 260.f), FVector2D(0.5, 0), FVector2D(0.5, 0), FVector2D(0, 44));
	return Panel;
}

void UBharatCustodyScreen::Poll()
{
	const UBharatArrestComponent* Arrest = UBharatArrestComponent::Get(GetBharatCharacter());
	if (!Arrest || (!Arrest->IsCuffed() && !Arrest->IsJailed()))
	{
		Close();
		return;
	}
	const UBharatTimeSubsystem* Time = GetWorld() ? GetWorld()->GetSubsystem<UBharatTimeSubsystem>() : nullptr;
	if (Arrest->IsJailed() && TimeLeft && Time)
	{
		if (!TimeLeft->GetParent())
		{
			// Booked since the last build: switch from the cuffed text to the sentence.
			Redraw();
		}
		TimeLeft->SetText(BharatText::Format(TEXT("Custody.TimeLeft"), ClockText(Arrest->GetJailReleaseUnix() - Time->GetServerUnixSeconds())));
	}
}

void UBharatCartScreen::ShowCart(ABharatVendorCart* InCart)
{
	Cart = InCart;
	Redraw();
}

UWidget* UBharatCartScreen::BuildApp(const FBharatUI& UI)
{
	const ABharatVendorCart* Open = Cart.Get();
	if (!Open)
	{
		return UI.Para(BharatText::Get(TEXT("Cart.Gone")));
	}
	TArray<FBharatItem> Rows;
	BoardHash = 0;
	const UBharatContentSubsystem* Content = ActionContent(*this);
	for (const FBharatCartItem& Item : Open->GetBoard())
	{
		BoardHash = HashCombine(BoardHash, HashCombine(GetTypeHash(Item.ItemId), HashCombine(GetTypeHash(Item.UnitPrice), GetTypeHash(Item.Stock))));
		const FBharatPriceRow* Price = Content ? Content->FindRow<FBharatPriceRow>(BharatEconomyTables::Prices, Item.ItemId) : nullptr;
		const FText Name = Price ? FText::FromString(Price->DisplayName) : FText::FromName(Item.ItemId);
		const FName ItemId = Item.ItemId;
		const int32 Seen = Item.UnitPrice;
		Rows.Add(UI.Box(UI.Row({
			FBharatItem(UI.Column({ UI.Text(Name, 16.f, EBharatUIColour::Paper, true), UI.Small(BharatText::Format(TEXT("Cart.Stock"), Item.Stock)) }, 2.f), 1.f),
			FBharatItem(UI.Button(BharatText::Format(TEXT("Cart.Buy"), BharatText::Rupees(Item.UnitPrice)), [this, ItemId, Seen]()
			{
				UBharatJobComponent* Job = UBharatJobComponent::Get(GetBharatCharacter());
				if (Job && Cart.IsValid())
				{
					Job->ServerBuyFromCart(Cart.Get(), ItemId, 1, Seen);
					SetStatus(BharatText::Get(TEXT("Cart.Asked")), false);
				}
			}, EBharatButtonStyle::Primary, 44.f, Item.Stock > 0), 0.f, HAlign_Right, VAlign_Center) })));
	}
	if (Rows.Num() == 0)
	{
		Rows.Add(UI.Para(BharatText::Get(TEXT("Cart.Empty"))));
	}
	return MainScroll(UI, UI.Column(Rows));
}

void UBharatCartScreen::Poll()
{
	const ABharatVendorCart* Open = Cart.Get();
	uint32 Now = 0;
	if (Open)
	{
		for (const FBharatCartItem& Item : Open->GetBoard())
		{
			Now = HashCombine(Now, HashCombine(GetTypeHash(Item.ItemId), HashCombine(GetTypeHash(Item.UnitPrice), GetTypeHash(Item.Stock))));
		}
	}
	if (Now != BoardHash)
	{
		BoardHash = Now;
		Redraw();
	}
}

void UBharatQuizScreen::Begin(const TArray<FName>& InQuestions, int32 InSeconds)
{
	QuestionIds = InQuestions;
	Answers.Init(INDEX_NONE, QuestionIds.Num());
	EndsAt = FPlatformTime::Seconds() + InSeconds;
	bSent = false;
	bResult = false;
	if (const APlayerController* Controller = GetOwningPlayer())
	{
		if (UBharatRtoTestComponent* Test = Controller->FindComponentByClass<UBharatRtoTestComponent>())
		{
			Test->OnQuizFinished.AddUniqueDynamic(this, &UBharatQuizScreen::HandleFinished);
		}
	}
	Redraw();
}

void UBharatQuizScreen::Send()
{
	const APlayerController* Controller = GetOwningPlayer();
	UBharatRtoTestComponent* Test = Controller ? Controller->FindComponentByClass<UBharatRtoTestComponent>() : nullptr;
	if (Test && !bSent)
	{
		bSent = true;
		Test->ServerSubmitQuiz(Answers);
		Redraw();
	}
}

void UBharatQuizScreen::HandleFinished(bool bPassed, int32 Correct, int32 Questions)
{
	bResult = true;
	bPass = bPassed;
	Right = Correct;
	SetStatus(BharatText::Format(TEXT("Quiz.Score"), Correct, Questions), !bPassed);
	Redraw();
}

UWidget* UBharatQuizScreen::BuildApp(const FBharatUI& UI)
{
	Clock = UI.Text(FText::GetEmpty(), 16.f, EBharatUIColour::Saffron, true);
	if (bResult)
	{
		return UI.Column({ UI.Heading(BharatText::Get(bPass ? TEXT("Quiz.Passed") : TEXT("Quiz.Failed")), 34.f, bPass ? EBharatUIColour::Teal : EBharatUIColour::Saffron),
			UI.Para(BharatText::Get(bPass ? TEXT("Quiz.PassedBody") : TEXT("Quiz.FailedBody"))) });
	}
	TArray<FBharatItem> Rows = { Clock.Get() };
	const UBharatContentSubsystem* Content = ActionContent(*this);
	const bool bHindi = BharatText::GetLanguage() == TEXT("hi");
	for (int32 Index = 0; Index < QuestionIds.Num(); ++Index)
	{
		const FBharatRtoQuestionRow* Row = Content ? Content->FindRow<FBharatRtoQuestionRow>(BharatVehicleTables::RtoQuestions, QuestionIds[Index]) : nullptr;
		if (!Row)
		{
			continue;
		}
		Rows.Add(UI.Para(FText::FromString(FString::Printf(TEXT("%d. %s"), Index + 1, *(bHindi && !Row->TextHi.IsEmpty() ? Row->TextHi : Row->TextEn))), EBharatUIColour::Paper, 16.f));
		const TArray<FString>& Options = bHindi && Row->OptionsHi.Num() == Row->OptionsEn.Num() ? Row->OptionsHi : Row->OptionsEn;
		for (int32 Option = 0; Option < Options.Num(); ++Option)
		{
			Rows.Add(UI.Button(FText::FromString(Options[Option]), [this, Index, Option]()
			{
				Answers[Index] = Option;
				Redraw();
			}, Answers[Index] == Option ? EBharatButtonStyle::Selected : EBharatButtonStyle::Row, 44.f, !bSent));
		}
	}
	const bool bAll = !Answers.Contains(INDEX_NONE);
	Rows.Add(UI.Button(BharatText::Get(bSent ? TEXT("Quiz.Sent") : TEXT("Quiz.Send")), [this]() { Send(); }, EBharatButtonStyle::Primary, 44.f, bAll && !bSent));
	return MainScroll(UI, UI.Column(Rows, 6.f));
}

void UBharatQuizScreen::Poll()
{
	if (bResult || QuestionIds.Num() == 0)
	{
		return;
	}
	const double Left = EndsAt - FPlatformTime::Seconds();
	if (Clock)
	{
		Clock->SetText(BharatText::Format(TEXT("Quiz.TimeLeft"), ClockText(FMath::CeilToInt64(Left))));
	}
	if (Left <= 0.0)
	{
		Send();
	}
}
