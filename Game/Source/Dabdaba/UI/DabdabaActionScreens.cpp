// See DabdabaActionScreens.h.

#include "UI/DabdabaActionScreens.h"

#include "Character/DabdabaCharacter.h"
#include "Core/DabdabaContentSubsystem.h"
#include "Core/DabdabaTimeSubsystem.h"
#include "Economy/DabdabaEconomySubsystem.h"
#include "Economy/DabdabaEconomyTypes.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Jobs/DabdabaJobComponent.h"
#include "Jobs/DabdabaVendorCart.h"
#include "Law/DabdabaArrestComponent.h"
#include "Law/DabdabaFactionComponent.h"
#include "Law/DabdabaLawTypes.h"
#include "Law/DabdabaWantedComponent.h"
#include "Net/DabdabaPlayerController.h"
#include "Net/DabdabaPlayerState.h"
#include "Phone/DabdabaPhoneComponent.h"
#include "Social/DabdabaSafetySubsystem.h"
#include "UI/DabdabaClientSettings.h"
#include "UI/DabdabaUIManager.h"
#include "Vehicles/DabdabaRtoTest.h"
#include "Vehicles/DabdabaVehicleTypes.h"

namespace
{
	const TArray<int32>& TipChoices()
	{
		static const TArray<int32> Tips = { 0, 50, 100 };
		return Tips;
	}

	const UDabdabaContentSubsystem* ActionContent(const UDabdabaScreen& Screen)
	{
		return Screen.Sub<UDabdabaContentSubsystem>();
	}

	FText HeistName(const UDabdabaScreen& Screen, FName HeistId)
	{
		const UDabdabaContentSubsystem* Content = ActionContent(Screen);
		const FDabdabaHeistRow* Row = Content ? Content->FindRow<FDabdabaHeistRow>(DabdabaLawTables::Heists, HeistId) : nullptr;
		return Row ? DabdabaText::RowName(HeistId, FText::FromString(Row->DisplayName)) : FText::FromName(HeistId);
	}

	FText ClockText(int64 Seconds)
	{
		const int64 Left = FMath::Max<int64>(0, Seconds);
		return FText::FromString(FString::Printf(TEXT("%lld:%02lld"), Left / 60, Left % 60));
	}
}

TArray<FName> FDabdabaPersonFacts::Actions() const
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

ADabdabaCharacter* UDabdabaPersonScreen::FindTarget() const
{
	const UWorld* World = GetWorld();
	if (World && !Argument.IsEmpty())
	{
		for (TActorIterator<ADabdabaCharacter> It(World); It; ++It)
		{
			const ADabdabaPlayerState* State = It->GetPlayerState<ADabdabaPlayerState>();
			if (State && State->GetNakamaUserId() == Argument)
			{
				return *It;
			}
		}
	}
	return nullptr;
}

FDabdabaPersonFacts UDabdabaPersonScreen::ReadFacts(const ADabdabaCharacter* Target) const
{
	FDabdabaPersonFacts Facts;
	const ADabdabaCharacter* Me = GetDabdabaCharacter();
	const UDabdabaFactionComponent* Faction = UDabdabaFactionComponent::Get(Me);
	const UDabdabaWantedComponent* Wanted = UDabdabaWantedComponent::Get(Target);
	const UDabdabaArrestComponent* Arrest = UDabdabaArrestComponent::Get(Target);
	const UDabdabaJobComponent* Job = UDabdabaJobComponent::Get(Target);
	const UDabdabaCrimeComponent* Crime = UDabdabaCrimeComponent::Get(Me);
	const UDabdabaPhoneComponent* Phone = UDabdabaPhoneComponent::Get(GetOwningPlayer());
	Facts.bOfficerOnDuty = Faction && Faction->IsPoliceOnDuty();
	Facts.bTargetWanted = Wanted && Wanted->GetFirLevel() > 0;
	Facts.bTargetCuffed = Arrest && Arrest->IsCuffed();
	Facts.bTargetIsMechanic = Job && Job->GetActiveJob() == TEXT("mechanic");
	Facts.bLeadsWaitingCrew = Crime && Crime->GetHeistView().bIsLeader && !Crime->GetHeistView().bRunning;
	Facts.bContact = Phone && Phone->GetContacts().ContainsByPredicate([this](const FDabdabaPhoneContact& Each) { return Each.UserId == Argument; });
	return Facts;
}

UWidget* UDabdabaPersonScreen::BuildApp(const FDabdabaUI& UI)
{
	const ADabdabaCharacter* Target = FindTarget();
	const ADabdabaPlayerState* State = Target ? Target->GetPlayerState<ADabdabaPlayerState>() : nullptr;
	if (!State)
	{
		Shown.Reset();
		return UI.Para(DabdabaText::Get(TEXT("Person.Gone")));
	}
	Shown = ReadFacts(Target).Actions();
	TArray<UWidget*> Buttons;
	for (const FName Action : Shown)
	{
		const bool bSerious = Action == TEXT("report") || Action == TEXT("block");
		Buttons.Add(UI.Button(DabdabaText::Get(TEXT("Person.Do.") + Action.ToString()), [this, Action]() { Do(Action); }, bSerious ? EDabdabaButtonStyle::Danger : EDabdabaButtonStyle::Outline));
	}
	TArray<FDabdabaItem> Rows = { UI.Heading(State->GetPublicName(), 26.f), UI.Wrap(Buttons, 10.f) };
	if (Shown.Contains(TEXT("repair")))
	{
		TArray<UWidget*> Tips;
		for (const int32 Tip : TipChoices())
		{
			Tips.Add(UI.Button(Tip > 0 ? DabdabaText::Format(TEXT("Person.Tip"), DabdabaText::Rupees(Tip)) : DabdabaText::Get(TEXT("Person.NoTip")), [this, Tip]()
			{
				if (UDabdabaJobComponent* Job = UDabdabaJobComponent::Get(GetDabdabaCharacter()))
				{
					Job->ServerApproveRepair(FindTarget(), Tip);
					SetStatus(DabdabaText::Get(TEXT("Person.Sent")), false);
				}
			}));
		}
		Rows.Add(UI.Small(DabdabaText::Get(TEXT("Person.RepairNote"))));
		Rows.Add(UI.Wrap(Tips));
	}
	return MainScroll(UI, UI.Column(Rows, 12.f));
}

void UDabdabaPersonScreen::Poll()
{
	const ADabdabaCharacter* Target = FindTarget();
	const TArray<FName> Now = Target ? ReadFacts(Target).Actions() : TArray<FName>();
	if (Now != Shown)
	{
		Redraw();
	}
}

void UDabdabaPersonScreen::Do(FName Action)
{
	ADabdabaCharacter* Me = GetDabdabaCharacter();
	ADabdabaCharacter* Target = FindTarget();
	const ADabdabaPlayerState* State = Target ? Target->GetPlayerState<ADabdabaPlayerState>() : nullptr;
	UDabdabaArrestComponent* Arrest = UDabdabaArrestComponent::Get(Me);
	UDabdabaFactionComponent* Faction = UDabdabaFactionComponent::Get(Me);
	if (!Me || !State)
	{
		Redraw();
		return;
	}
	if (Action == TEXT("report"))
	{
		if (UDabdabaUIManager* Manager = GetManager())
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
		Confirm(DabdabaText::Get(TEXT("Person.BlockTitle")), DabdabaText::Get(TEXT("Person.BlockBody")), DabdabaText::Get(TEXT("Person.Do.block")), [this]()
		{
			if (UDabdabaSafetySubsystem* Safety = Sub<UDabdabaSafetySubsystem>())
			{
				Safety->SetBlocked(Argument, true);
			}
			Close();
		});
		return;
	}
	if (Action == TEXT("contact"))
	{
		if (UDabdabaPhoneComponent* Phone = UDabdabaPhoneComponent::Get(GetOwningPlayer()))
		{
			Phone->ShareContact(Target->GetPlayerState());
		}
	}
	else if (Action == TEXT("crew"))
	{
		if (UDabdabaCrimeComponent* Crime = UDabdabaCrimeComponent::Get(Me))
		{
			Crime->ServerInviteToCrew(Target);
		}
	}
	else if (Action == TEXT("witness"))
	{
		if (UDabdabaWantedComponent* Wanted = UDabdabaWantedComponent::Get(Me))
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
		SetStatus(DabdabaText::Get(TEXT("Person.RepairNote")), false);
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
	SetStatus(DabdabaText::Get(TEXT("Person.Sent")), false);
}

bool UDabdabaHeistScreen::ParseInvite(const FString& Invite, FName& OutHeist, FString& OutLeader)
{
	FString Heist;
	if (!Invite.Split(TEXT("|"), &Heist, &OutLeader) || Heist.IsEmpty())
	{
		return false;
	}
	OutHeist = FName(*Heist);
	return true;
}

void UDabdabaHeistScreen::OnShown()
{
	if (UDabdabaCrimeComponent* Crime = UDabdabaCrimeComponent::Get(GetDabdabaCharacter()))
	{
		Crime->OnHeistViewChanged.AddUniqueDynamic(this, &UDabdabaHeistScreen::HandleView);
	}
}

void UDabdabaHeistScreen::HandleView(const FDabdabaHeistView&)
{
	Redraw();
}

UWidget* UDabdabaHeistScreen::BuildApp(const FDabdabaUI& UI)
{
	TArray<FDabdabaItem> Rows;
	const UDabdabaCrimeComponent* Crime = UDabdabaCrimeComponent::Get(GetDabdabaCharacter());
	auto Act = [this](TFunction<void(UDabdabaCrimeComponent&)> Call)
	{
		return [this, Call]()
		{
			if (UDabdabaCrimeComponent* Each = UDabdabaCrimeComponent::Get(GetDabdabaCharacter()))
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
				if (UDabdabaCrimeComponent* Each = UDabdabaCrimeComponent::Get(GetDabdabaCharacter()))
				{
					Each->ServerAnswerInvite(bYes);
				}
				Argument.Reset();
				Redraw();
			};
		};
		Rows.Add(UI.Box(UI.Column({
			UI.Text(DabdabaText::Format(TEXT("Heist.Invite"), FText::FromString(Leader), HeistName(*this, InvitedTo)), 16.f, EDabdabaUIColour::Paper, true),
			UI.Row({ FDabdabaItem(UI.Button(DabdabaText::Get(TEXT("Heist.Join")), Answer(true), EDabdabaButtonStyle::Primary), 1.f), FDabdabaItem(UI.Button(DabdabaText::Get(TEXT("Heist.Refuse")), Answer(false)), 1.f) }) })));
	}
	const FDabdabaHeistView View = Crime ? Crime->GetHeistView() : FDabdabaHeistView();
	if (!View.HeistId.IsNone())
	{
		Rows.Add(UI.Section(HeistName(*this, View.HeistId)));
		if (!View.Message.IsEmpty())
		{
			Rows.Add(UI.Para(View.Message, EDabdabaUIColour::Paper));
		}
		for (const FText& Name : View.CrewNames)
		{
			Rows.Add(UI.Text(Name));
		}
		if (View.bRunning)
		{
			Rows.Add(UI.Text(DabdabaText::Get(TEXT("Heist.Stage.") + View.Stage), 16.f, EDabdabaUIColour::Paper, true));
			Rows.Add(UI.Bar(View.StageProgress, EDabdabaUIColour::Saffron, 8.f));
			if (View.bPoliceAlerted)
			{
				Rows.Add(UI.Text(DabdabaText::Get(TEXT("Heist.Alerted")), 14.f, EDabdabaUIColour::Siren, true));
			}
		}
		else
		{
			Rows.Add(UI.Small(DabdabaText::Get(View.bIsLeader ? TEXT("Heist.InviteHelp") : TEXT("Heist.WaitForLeader"))));
			if (View.bIsLeader)
			{
				Rows.Add(UI.Button(DabdabaText::Get(TEXT("Heist.Start")), Act([](UDabdabaCrimeComponent& Each) { Each.ServerStartHeist(); }), EDabdabaButtonStyle::Primary));
			}
		}
		Rows.Add(UI.Button(DabdabaText::Get(TEXT("Heist.Leave")), Act([](UDabdabaCrimeComponent& Each) { Each.ServerLeaveCrew(); }), EDabdabaButtonStyle::Danger));
		return MainScroll(UI, UI.Column(Rows));
	}
	const UDabdabaContentSubsystem* Content = ActionContent(*this);
	const UDataTable* Table = Content ? Content->GetTable(DabdabaLawTables::Heists) : nullptr;
	if (Table)
	{
		Table->ForeachRow<FDabdabaHeistRow>(TEXT("Heists"), [this, &UI, &Rows, &Act](const FName& Id, const FDabdabaHeistRow& Row)
		{
			const FText Facts = DabdabaText::Format(TEXT("Heist.Facts"), Row.CrewMin, Row.CrewMax, Row.MinCrewLevel, Row.MinPoliceOnline);
			Rows.Add(UI.Box(UI.Row({
				FDabdabaItem(UI.Column({ UI.Text(FText::FromString(Row.DisplayName), 16.f, EDabdabaUIColour::Paper, true), UI.Small(Facts) }, 2.f), 1.f),
				FDabdabaItem(UI.Button(DabdabaText::Get(TEXT("Heist.Plan")), Act([Id](UDabdabaCrimeComponent& Each) { Each.ServerPlanHeist(Id); })), 0.f, HAlign_Right, VAlign_Center) })));
		});
	}
	if (Rows.Num() == 0)
	{
		Rows.Add(UI.Para(DabdabaText::Get(TEXT("Heist.None"))));
	}
	return MainScroll(UI, UI.Column(Rows));
}

UWidget* UDabdabaCustodyScreen::Build(const FDabdabaUI& UI)
{
	const UDabdabaArrestComponent* Arrest = UDabdabaArrestComponent::Get(GetDabdabaCharacter());
	const bool bJailed = Arrest && Arrest->IsJailed();
	TimeLeft = UI.Text(FText::GetEmpty(), 16.f, EDabdabaUIColour::Paper, true);
	TArray<FDabdabaItem> Rows = {
		UI.Heading(DabdabaText::Get(bJailed ? TEXT("Custody.Jailed") : TEXT("Custody.Cuffed")), 26.f),
		bJailed ? static_cast<UWidget*>(TimeLeft.Get()) : UI.Para(DabdabaText::Get(TEXT("Custody.CuffedHelp"))),
		StatusLine(UI) };
	if (bJailed)
	{
		Rows.Add(UI.Button(DabdabaText::Get(TEXT("Custody.Bail")), [this]()
		{
			Confirm(DabdabaText::Get(TEXT("Custody.Bail")), DabdabaText::Get(TEXT("Custody.BailBody")), DabdabaText::Get(TEXT("Custody.PayBail")), [this]()
			{
				if (UDabdabaArrestComponent* Each = UDabdabaArrestComponent::Get(GetDabdabaCharacter()))
				{
					Each->ServerPayBail();
				}
			});
		}, EDabdabaButtonStyle::Primary));
	}
	UCanvasPanel* Panel = UI.Panel();
	FDabdabaUI::Place(Panel, UI.Sized(UI.Box(UI.Column(Rows), EDabdabaUIColour::Panel, 12.f, FMargin(14.f)), 260.f), FVector2D(0.5, 0), FVector2D(0.5, 0), FVector2D(0, 44));
	return Panel;
}

void UDabdabaCustodyScreen::Poll()
{
	const UDabdabaArrestComponent* Arrest = UDabdabaArrestComponent::Get(GetDabdabaCharacter());
	if (!Arrest || (!Arrest->IsCuffed() && !Arrest->IsJailed()))
	{
		Close();
		return;
	}
	const UDabdabaTimeSubsystem* Time = GetWorld() ? GetWorld()->GetSubsystem<UDabdabaTimeSubsystem>() : nullptr;
	if (Arrest->IsJailed() && TimeLeft && Time)
	{
		if (!TimeLeft->GetParent())
		{
			// Booked since the last build: switch from the cuffed text to the sentence.
			Redraw();
		}
		TimeLeft->SetText(DabdabaText::Format(TEXT("Custody.TimeLeft"), ClockText(Arrest->GetJailReleaseUnix() - Time->GetServerUnixSeconds())));
	}
}

void UDabdabaCartScreen::ShowCart(ADabdabaVendorCart* InCart)
{
	Cart = InCart;
	Redraw();
}

UWidget* UDabdabaCartScreen::BuildApp(const FDabdabaUI& UI)
{
	const ADabdabaVendorCart* Open = Cart.Get();
	if (!Open)
	{
		return UI.Para(DabdabaText::Get(TEXT("Cart.Gone")));
	}
	TArray<FDabdabaItem> Rows;
	BoardHash = 0;
	const UDabdabaContentSubsystem* Content = ActionContent(*this);
	for (const FDabdabaCartItem& Item : Open->GetBoard())
	{
		BoardHash = HashCombine(BoardHash, HashCombine(GetTypeHash(Item.ItemId), HashCombine(GetTypeHash(Item.UnitPrice), GetTypeHash(Item.Stock))));
		const FDabdabaPriceRow* Price = Content ? Content->FindRow<FDabdabaPriceRow>(DabdabaEconomyTables::Prices, Item.ItemId) : nullptr;
		const FText Name = Price ? DabdabaText::RowName(Item.ItemId, FText::FromString(Price->DisplayName)) : FText::FromName(Item.ItemId);
		const FName ItemId = Item.ItemId;
		const int32 Seen = Item.UnitPrice;
		Rows.Add(UI.Box(UI.Row({
			FDabdabaItem(UI.Column({ UI.Text(Name, 16.f, EDabdabaUIColour::Paper, true), UI.Small(DabdabaText::Format(TEXT("Cart.Stock"), Item.Stock)) }, 2.f), 1.f),
			FDabdabaItem(UI.Button(DabdabaText::Format(TEXT("Cart.Buy"), DabdabaText::Rupees(Item.UnitPrice)), [this, ItemId, Seen]()
			{
				UDabdabaJobComponent* Job = UDabdabaJobComponent::Get(GetDabdabaCharacter());
				if (Job && Cart.IsValid())
				{
					Job->ServerBuyFromCart(Cart.Get(), ItemId, 1, Seen);
					SetStatus(DabdabaText::Get(TEXT("Cart.Asked")), false);
				}
			}, EDabdabaButtonStyle::Primary, 44.f, Item.Stock > 0), 0.f, HAlign_Right, VAlign_Center) })));
	}
	if (Rows.Num() == 0)
	{
		Rows.Add(UI.Para(DabdabaText::Get(TEXT("Cart.Empty"))));
	}
	return MainScroll(UI, UI.Column(Rows));
}

void UDabdabaCartScreen::Poll()
{
	const ADabdabaVendorCart* Open = Cart.Get();
	uint32 Now = 0;
	if (Open)
	{
		for (const FDabdabaCartItem& Item : Open->GetBoard())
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

void UDabdabaQuizScreen::Begin(const TArray<FName>& InQuestions, int32 InSeconds)
{
	QuestionIds = InQuestions;
	Answers.Init(INDEX_NONE, QuestionIds.Num());
	EndsAt = FPlatformTime::Seconds() + InSeconds;
	bSent = false;
	bResult = false;
	if (const APlayerController* Controller = GetOwningPlayer())
	{
		if (UDabdabaRtoTestComponent* Test = Controller->FindComponentByClass<UDabdabaRtoTestComponent>())
		{
			Test->OnQuizFinished.AddUniqueDynamic(this, &UDabdabaQuizScreen::HandleFinished);
		}
	}
	Redraw();
}

void UDabdabaQuizScreen::Send()
{
	const APlayerController* Controller = GetOwningPlayer();
	UDabdabaRtoTestComponent* Test = Controller ? Controller->FindComponentByClass<UDabdabaRtoTestComponent>() : nullptr;
	if (Test && !bSent)
	{
		bSent = true;
		Test->ServerSubmitQuiz(Answers);
		Redraw();
	}
}

void UDabdabaQuizScreen::HandleFinished(bool bPassed, int32 Correct, int32 Questions)
{
	bResult = true;
	bPass = bPassed;
	Right = Correct;
	SetStatus(DabdabaText::Format(TEXT("Quiz.Score"), Correct, Questions), !bPassed);
	Redraw();
}

UWidget* UDabdabaQuizScreen::BuildApp(const FDabdabaUI& UI)
{
	Clock = UI.Text(FText::GetEmpty(), 16.f, EDabdabaUIColour::Saffron, true);
	if (bResult)
	{
		return UI.Column({ UI.Heading(DabdabaText::Get(bPass ? TEXT("Quiz.Passed") : TEXT("Quiz.Failed")), 34.f, bPass ? EDabdabaUIColour::Teal : EDabdabaUIColour::Saffron),
			UI.Para(DabdabaText::Get(bPass ? TEXT("Quiz.PassedBody") : TEXT("Quiz.FailedBody"))) });
	}
	TArray<FDabdabaItem> Rows = { Clock.Get() };
	const UDabdabaContentSubsystem* Content = ActionContent(*this);
	const bool bHindi = DabdabaText::GetLanguage() == TEXT("hi");
	for (int32 Index = 0; Index < QuestionIds.Num(); ++Index)
	{
		const FDabdabaRtoQuestionRow* Row = Content ? Content->FindRow<FDabdabaRtoQuestionRow>(DabdabaVehicleTables::RtoQuestions, QuestionIds[Index]) : nullptr;
		if (!Row)
		{
			continue;
		}
		Rows.Add(UI.Para(FText::FromString(FString::Printf(TEXT("%d. %s"), Index + 1, *(bHindi && !Row->TextHi.IsEmpty() ? Row->TextHi : Row->TextEn))), EDabdabaUIColour::Paper, 16.f));
		const TArray<FString>& Options = bHindi && Row->OptionsHi.Num() == Row->OptionsEn.Num() ? Row->OptionsHi : Row->OptionsEn;
		for (int32 Option = 0; Option < Options.Num(); ++Option)
		{
			Rows.Add(UI.Button(FText::FromString(Options[Option]), [this, Index, Option]()
			{
				Answers[Index] = Option;
				Redraw();
			}, Answers[Index] == Option ? EDabdabaButtonStyle::Selected : EDabdabaButtonStyle::Row, 44.f, !bSent));
		}
	}
	const bool bAll = !Answers.Contains(INDEX_NONE);
	Rows.Add(UI.Button(DabdabaText::Get(bSent ? TEXT("Quiz.Sent") : TEXT("Quiz.Send")), [this]() { Send(); }, EDabdabaButtonStyle::Primary, 44.f, bAll && !bSent));
	return MainScroll(UI, UI.Column(Rows, 6.f));
}

void UDabdabaQuizScreen::Poll()
{
	if (bResult || QuestionIds.Num() == 0)
	{
		return;
	}
	const double Left = EndsAt - FPlatformTime::Seconds();
	if (Clock)
	{
		Clock->SetText(DabdabaText::Format(TEXT("Quiz.TimeLeft"), ClockText(FMath::CeilToInt64(Left))));
	}
	if (Left <= 0.0)
	{
		Send();
	}
}
