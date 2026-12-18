// See BharatHistoryMissionScreen.h.

#include "UI/BharatHistoryMissionScreen.h"

#include "Character/BharatCharacter.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "History/BharatHistoryGameState.h"
#include "History/BharatHistoryMissionDefinition.h"
#include "History/BharatHistoryMissionPoint.h"
#include "History/BharatHistoryPlayerComponent.h"
#include "History/BharatHistorySubsystem.h"
#include "History/BharatHistoryTransmitter.h"
#include "Net/BharatPlayerController.h"

UBharatHistoryPlayerComponent* UBharatHistoryMissionScreen::FindPlayer(const APlayerController* Controller)
{
	if (!Controller)
	{
		return nullptr;
	}
	if (UBharatHistoryPlayerComponent* OnController = Controller->FindComponentByClass<UBharatHistoryPlayerComponent>())
	{
		return OnController;
	}
	return Controller->PlayerState ? Controller->PlayerState->FindComponentByClass<UBharatHistoryPlayerComponent>() : nullptr;
}

FText UBharatHistoryMissionScreen::SpeakerName(const UObject* Context, FName Speaker)
{
	const UBharatHistorySubsystem* History = UBharatHistorySubsystem::Get(Context);
	const UBharatHistoryMissionDefinition* Mission = History ? History->GetActiveMission() : nullptr;
	if (Mission)
	{
		for (const FBharatHistoryCharacter& Character : Mission->Characters)
		{
			if (Character.Id == Speaker)
			{
				return Character.Name;
			}
		}
	}
	return FText::GetEmpty();
}

const UBharatHistoryMissionDefinition* UBharatHistoryMissionScreen::GetMission() const
{
	const UWorld* World = GetWorld();
	const ABharatHistoryGameState* State = World ? World->GetGameState<ABharatHistoryGameState>() : nullptr;
	const UBharatHistorySubsystem* History = State ? UBharatHistorySubsystem::Get(this) : nullptr;
	return History ? History->GetMission(State->GetMissionId()) : nullptr;
}

bool UBharatHistoryMissionScreen::IsModal() const
{
	const UWorld* World = GetWorld();
	const ABharatHistoryGameState* State = World ? World->GetGameState<ABharatHistoryGameState>() : nullptr;
	return State && (State->GetPhase() == EBharatHistoryPhase::WaitingForPlayers || State->GetPhase() == EBharatHistoryPhase::Debrief);
}

void UBharatHistoryMissionScreen::OnShown()
{
	const UWorld* World = GetWorld();
	if (ABharatHistoryGameState* State = World ? World->GetGameState<ABharatHistoryGameState>() : nullptr)
	{
		State->OnHistoryStateChanged.AddUniqueDynamic(this, &UBharatHistoryMissionScreen::HandleChanged);
	}
	if (UBharatHistoryPlayerComponent* Player = FindPlayer(GetOwningPlayer()))
	{
		Player->OnPlayerStateChanged.AddUniqueDynamic(this, &UBharatHistoryMissionScreen::HandleChanged);
	}
}

void UBharatHistoryMissionScreen::HandleChanged()
{
	Redraw();
}

UWidget* UBharatHistoryMissionScreen::Build(const FBharatUI& UI)
{
	DialText = nullptr;
	SuspicionText = nullptr;
	SuspicionBar = nullptr;
	const UWorld* World = GetWorld();
	const ABharatHistoryGameState* State = World ? World->GetGameState<ABharatHistoryGameState>() : nullptr;
	const UBharatHistoryMissionDefinition* Mission = GetMission();
	if (!State || !Mission)
	{
		return UI.Space(1.f);
	}
	switch (State->GetPhase())
	{
	case EBharatHistoryPhase::WaitingForPlayers: return BuildLobby(UI, *Mission);
	case EBharatHistoryPhase::Debrief: return BuildDebrief(UI, *Mission);
	case EBharatHistoryPhase::InProgress: return BuildPlay(UI, *Mission);
	case EBharatHistoryPhase::Ending:
	{
		UCanvasPanel* Panel = UI.Panel();
		FBharatUI::Place(Panel, UI.Sized(UI.Box(UI.Column({ UI.Section(BharatText::Get(TEXT("History.Today"))), UI.Heading(Mission->Ending.SiteToday, 26.f), UI.Para(Mission->Ending.Description, EBharatUIColour::Paper) }), EBharatUIColour::Panel, 12.f, FMargin(16.f)), 460.f),
			FVector2D(0.5, 1), FVector2D(0.5, 1), FVector2D(0, -24));
		return Panel;
	}
	default:
		return UI.Stack({ FBharatItem(UI.Heading(BharatText::Get(TEXT("History.Returning")), 28.f), 0.f, HAlign_Center, VAlign_Center) });
	}
}

UWidget* UBharatHistoryMissionScreen::BuildLobby(const FBharatUI& UI, const UBharatHistoryMissionDefinition& Mission)
{
	const UBharatHistoryPlayerComponent* Player = FindPlayer(GetOwningPlayer());
	TArray<FBharatItem> Sides;
	for (const FBharatHistorySide& Side : Mission.Sides)
	{
		const FName Id = Side.Id;
		FString Commanders;
		for (const FBharatHistoryCommander& Commander : Side.Commanders)
		{
			Commanders += (Commanders.IsEmpty() ? TEXT("") : TEXT(", ")) + Commander.Name;
		}
		const bool bMine = Player && Player->GetSideId() == Id;
		// Both sides are explained, also the one nobody may play.
		TArray<FBharatItem> Lines = { UI.Text(Side.Name, 16.f, EBharatUIColour::Paper, true), UI.Para(Side.Motive) };
		if (!Commanders.IsEmpty())
		{
			Lines.Add(UI.Small(BharatText::Format(TEXT("History.Commanders"), FText::FromString(Commanders))));
		}
		if (Side.bPlayable)
		{
			Lines.Add(UI.Button(BharatText::Get(bMine ? TEXT("History.SideChosen") : TEXT("History.ChooseSide")), [this, Id]()
			{
				if (UBharatHistoryPlayerComponent* Each = FindPlayer(GetOwningPlayer()))
				{
					Each->ServerChooseSide(Id);
				}
			}, bMine ? EBharatButtonStyle::Selected : EBharatButtonStyle::Outline));
		}
		Sides.Add(UI.Box(UI.Column(Lines, 4.f)));
	}
	const bool bReady = Player && Player->bReady;
	return UI.Box(UI.Column({
		UI.Heading(Mission.DisplayName, 34.f), UI.Small(Mission.DateLabel),
		FBharatItem(MainScroll(UI, UI.Column(Sides)), 1.f),
		UI.Button(BharatText::Get(bReady ? TEXT("History.Waiting") : TEXT("History.Ready")), [this]()
		{
			if (UBharatHistoryPlayerComponent* Each = FindPlayer(GetOwningPlayer()))
			{
				Each->ServerSetReady();
			}
		}, EBharatButtonStyle::Primary, 48.f, !bReady) }), EBharatUIColour::Clear, 0.f, FMargin(28.f, 16.f));
}

AActor* UBharatHistoryMissionScreen::FindNearby(const UBharatHistoryMissionDefinition& Mission) const
{
	const ABharatCharacter* Me = GetBharatCharacter();
	const UWorld* World = GetWorld();
	if (!Me || !World)
	{
		return nullptr;
	}
	const double Reach = Mission.Mechanics.InteractRangeM * 100.0;
	AActor* Best = nullptr;
	double BestDistance = Reach;
	for (TActorIterator<ABharatHistoryMissionPoint> It(World); It; ++It)
	{
		const double Distance = FVector::Dist(It->GetActorLocation(), Me->GetActorLocation());
		if (Distance <= BestDistance && !It->IsHidden())
		{
			Best = *It;
			BestDistance = Distance;
		}
	}
	ABharatHistoryTransmitter* Radio = ABharatHistoryTransmitter::Find(World);
	if (Radio && !Radio->IsPacked() && FVector::Dist(Radio->GetActorLocation(), Me->GetActorLocation()) <= BestDistance)
	{
		Best = Radio;
	}
	return Best;
}

void UBharatHistoryMissionScreen::TurnDial(float Direction)
{
	const UBharatHistoryMissionDefinition* Mission = GetMission();
	if (UBharatHistoryPlayerComponent* Each = Mission ? FindPlayer(GetOwningPlayer()) : nullptr)
	{
		Each->ServerSetDialInput(Direction * Mission->Mechanics.MaxDialRateMPerSecond);
	}
}

UWidget* UBharatHistoryMissionScreen::BuildPlay(const FBharatUI& UI, const UBharatHistoryMissionDefinition& Mission)
{
	const ABharatHistoryGameState* State = GetWorld()->GetGameState<ABharatHistoryGameState>();
	const UBharatHistoryPlayerComponent* Player = FindPlayer(GetOwningPlayer());
	const bool bHindi = BharatText::GetLanguage() == TEXT("hi");
	TArray<FBharatItem> Rows = { UI.Hud(Mission.DisplayName, 13.f, EBharatUIColour::Saffron, true) };
	for (const FBharatHistoryObjectiveStatus& Goal : State->GetObjectives())
	{
		const FBharatHistoryObjective* Objective = Mission.Objectives.FindByPredicate([&Goal](const FBharatHistoryObjective& Each) { return Each.Id == Goal.Id; });
		if (!Objective || Goal.State != EBharatHistoryObjectiveState::Active)
		{
			continue;
		}
		const FText& Title = bHindi && !Objective->TitleHindi.IsEmpty() ? Objective->TitleHindi : Objective->Title;
		UTextBlock* Line = UI.Hud(Goal.Target > 1 ? BharatText::Format(TEXT("History.Objective"), Title, Goal.Progress, Goal.Target) : Title, 14.f, EBharatUIColour::Paper, true);
		Line->SetAutoWrapText(true);
		Rows.Add(UI.Row({ FBharatItem(UI.Icon(EBharatShape::Diamond, EBharatUIColour::Saffron, 12.f), 0.f, HAlign_Center, VAlign_Top), FBharatItem(Line, 1.f) }, 6.f));
	}
	if (Player && Player->GetCarriedItems().Num() > 0)
	{
		Rows.Add(UI.Hud(BharatText::Format(TEXT("History.Carrying"), Player->GetCarriedItems().Num()), 12.f));
	}
	if (Mission.Mechanics.BaseGainPerSecond > 0.f)
	{
		SuspicionText = UI.Hud(BharatText::Get(TEXT("History.Suspicion")), 12.f);
		SuspicionBar = UI.Canvas(FVector2D(200.0, 6.0), [this](FBharatPainter& P)
		{
			const UBharatHistoryPlayerComponent* Each = FindPlayer(GetOwningPlayer());
			const float Amount = Each ? FMath::Clamp(Each->GetSuspicion(), 0.f, 1.f) : 0.f;
			P.Box(FVector2f::ZeroVector, P.Size(), 3.f, UBharatUIStyle::Colour(EBharatUIColour::Line));
			P.NextLayer();
			P.Box(FVector2f::ZeroVector, FVector2f(P.Size().X * Amount, P.Size().Y), 3.f, UBharatUIStyle::Colour(Amount > 0.5f ? EBharatUIColour::Siren : EBharatUIColour::Saffron));
		});
		Rows.Add(SuspicionText.Get());
		Rows.Add(SuspicionBar.Get());
	}
	UCanvasPanel* Panel = UI.Panel();
	FBharatUI::Place(Panel, UI.Sized(UI.Box(UI.Column(Rows, 4.f), EBharatUIColour::HudShade, 10.f, FMargin(10.f, 8.f)), 250.f), FVector2D(1, 0), FVector2D(1, 0), FVector2D(-14, 140));

	AActor* Near = Nearby.Get();
	if (Near)
	{
		ABharatHistoryTransmitter* Radio = Cast<ABharatHistoryTransmitter>(Near);
		TArray<FBharatItem> Controls = { UI.Button(BharatText::Get(Radio ? TEXT("History.UseRadio") : TEXT("History.Interact")), [this]()
		{
			UBharatHistoryPlayerComponent* Each = FindPlayer(GetOwningPlayer());
			if (Each && Nearby.IsValid())
			{
				Each->ServerInteract(Nearby.Get());
			}
		}, EBharatButtonStyle::Primary, 48.f) };
		if (Radio && Radio->IsAssembled())
		{
			// The dial moves while a button is held, the way a hand keeps turning a knob.
			DialText = UI.Text(FText::GetEmpty(), 15.f, EBharatUIColour::Paper, true);
			Controls.Add(UI.Row({
				UI.HoldButton(BharatText::Get(TEXT("History.DialDown")), [this](bool bDown) { TurnDial(bDown ? -1.f : 0.f); }, 56.f),
				FBharatItem(DialText.Get(), 1.f, HAlign_Center, VAlign_Center),
				UI.HoldButton(BharatText::Get(TEXT("History.DialUp")), [this](bool bDown) { TurnDial(bDown ? 1.f : 0.f); }, 56.f) }));
			const bool bLive = Radio->IsOnAir();
			Controls.Add(UI.Button(BharatText::Get(bLive ? TEXT("History.OffAir") : TEXT("History.OnAir")), [this, bLive]()
			{
				if (UBharatHistoryPlayerComponent* Each = FindPlayer(GetOwningPlayer()))
				{
					Each->ServerSetOnAir(!bLive);
				}
			}, bLive ? EBharatButtonStyle::Danger : EBharatButtonStyle::Outline));
		}
		FBharatUI::Place(Panel, UI.Sized(UI.Box(UI.Column(Controls), EBharatUIColour::Panel, 12.f), 290.f), FVector2D(0.5, 1), FVector2D(0.5, 1), FVector2D(-20, -20));
	}
	return Panel;
}

UWidget* UBharatHistoryMissionScreen::BuildRecord(const FBharatUI& UI, const UBharatHistoryMissionDefinition& Mission)
{
	TArray<FBharatItem> Rows = { UI.Heading(BharatText::Get(TEXT("History.WhatHappened")), 28.f, EBharatUIColour::Saffron), UI.Para(Mission.WhatReallyHappened, EBharatUIColour::Paper, 16.f) };
	if (Mission.Disagreements.Num() > 0)
	{
		Rows.Add(UI.Section(BharatText::Get(TEXT("History.Disagreements"))));
		for (const FBharatHistoryDisagreement& Each : Mission.Disagreements)
		{
			Rows.Add(UI.Text(Each.Topic, 14.f, EBharatUIColour::Paper, true));
			Rows.Add(UI.Para(Each.Note));
		}
	}
	if (Mission.Sources.Num() > 0)
	{
		Rows.Add(UI.Section(BharatText::Get(TEXT("History.Sources"))));
		for (const FBharatHistorySource& Source : Mission.Sources)
		{
			Rows.Add(UI.Para(FText::FromString(Source.Year > 0 ? FString::Printf(TEXT("%s, %s (%d)"), *Source.Author, *Source.Title, Source.Year) : FString::Printf(TEXT("%s, %s"), *Source.Author, *Source.Title))));
		}
	}
	return UI.Column(Rows);
}

UWidget* UBharatHistoryMissionScreen::BuildDebrief(const FBharatUI& UI, const UBharatHistoryMissionDefinition& Mission)
{
	const UBharatHistoryPlayerComponent* Player = FindPlayer(GetOwningPlayer());
	const bool bQuizDone = Player && Player->bQuizDone;
	TArray<FBharatItem> Right;
	if (Mission.Quiz.Num() > 0 && !bQuizDone)
	{
		if (Answers.Num() != Mission.Quiz.Num())
		{
			Answers.Init(INDEX_NONE, Mission.Quiz.Num());
		}
		Right.Add(UI.Section(BharatText::Get(TEXT("History.Quiz"))));
		Right.Add(UI.Small(BharatText::Format(TEXT("History.QuizHelp"), Mission.QuizPassPercent)));
		for (int32 Index = 0; Index < Mission.Quiz.Num(); ++Index)
		{
			Right.Add(UI.Para(Mission.Quiz[Index].Question, EBharatUIColour::Paper, 15.f));
			for (int32 Option = 0; Option < Mission.Quiz[Index].Options.Num(); ++Option)
			{
				Right.Add(UI.Button(Mission.Quiz[Index].Options[Option], [this, Index, Option]() { Answers[Index] = Option; Redraw(); },
					Answers[Index] == Option ? EBharatButtonStyle::Selected : EBharatButtonStyle::Row, 44.f, !bAnswersSent));
			}
		}
		Right.Add(UI.Button(BharatText::Get(TEXT("Quiz.Send")), [this]()
		{
			if (UBharatHistoryPlayerComponent* Each = FindPlayer(GetOwningPlayer()))
			{
				bAnswersSent = true;
				Each->ServerSubmitQuiz(Answers);
				Redraw();
			}
		}, EBharatButtonStyle::Primary, 44.f, !Answers.Contains(INDEX_NONE) && !bAnswersSent));
	}
	else
	{
		if (bQuizDone)
		{
			const bool bPass = Player->bQuizPassed;
			Right.Add(UI.Heading(BharatText::Get(bPass ? TEXT("History.QuizPassed") : TEXT("History.QuizFailed")), 24.f, bPass ? EBharatUIColour::Teal : EBharatUIColour::Saffron));
		}
		Right.Add(UI.Section(BharatText::Get(TEXT("History.Rewards"))));
		for (const FBharatHistoryReward& Reward : Mission.Rewards)
		{
			Right.Add(UI.Row({ FBharatItem(UI.Icon(EBharatShape::Star, EBharatUIColour::Gold, 14.f), 0.f, HAlign_Center, VAlign_Center), FBharatItem(UI.Text(Reward.Name), 1.f) }, 6.f));
		}
		Right.Add(UI.Button(BharatText::Get(TEXT("History.Return")), [this]()
		{
			if (UBharatHistoryPlayerComponent* Each = FindPlayer(GetOwningPlayer()))
			{
				Each->ReturnToCity();
			}
		}, EBharatButtonStyle::Primary, 48.f));
	}
	return UI.Box(UI.Row({ FBharatItem(MainScroll(UI, BuildRecord(UI, Mission)), 1.3f), FBharatItem(UI.Scroll(UI.Column(Right)), 1.f) }, 22.f), EBharatUIColour::Clear, 0.f, FMargin(28.f, 16.f));
}

void UBharatHistoryMissionScreen::Poll()
{
	const UBharatHistoryMissionDefinition* Mission = GetMission();
	const UWorld* World = GetWorld();
	const ABharatHistoryGameState* State = World ? World->GetGameState<ABharatHistoryGameState>() : nullptr;
	if (!Mission || !State || State->GetPhase() != EBharatHistoryPhase::InProgress)
	{
		return;
	}
	AActor* Near = FindNearby(*Mission);
	if (Near != Nearby.Get())
	{
		Nearby = Near;
		TurnDial(0.f);
		Redraw();
		return;
	}
	if (SuspicionBar)
	{
		SuspicionBar->Repaint();
	}
	const ABharatHistoryTransmitter* Radio = Cast<ABharatHistoryTransmitter>(Near);
	if (Radio && Radio->IsAssembled() != (DialText != nullptr))
	{
		Redraw();
	}
	else if (Radio && DialText)
	{
		DialText->SetText(BharatText::Format(TEXT("History.Dial"), FText::FromString(FString::Printf(TEXT("%.2f"), Radio->GetDial())), FMath::RoundToInt(Radio->GetSignalQuality() * 100.f)));
	}
}
