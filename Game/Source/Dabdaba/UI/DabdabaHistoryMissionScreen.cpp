// See DabdabaHistoryMissionScreen.h.

#include "UI/DabdabaHistoryMissionScreen.h"

#include "Character/DabdabaCharacter.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "History/DabdabaHistoryGameState.h"
#include "History/DabdabaHistoryMissionDefinition.h"
#include "History/DabdabaHistoryMissionPoint.h"
#include "History/DabdabaHistoryPlayerComponent.h"
#include "History/DabdabaHistorySubsystem.h"
#include "History/DabdabaHistoryTransmitter.h"
#include "Net/DabdabaPlayerController.h"

UDabdabaHistoryPlayerComponent* UDabdabaHistoryMissionScreen::FindPlayer(const APlayerController* Controller)
{
	if (!Controller)
	{
		return nullptr;
	}
	if (UDabdabaHistoryPlayerComponent* OnController = Controller->FindComponentByClass<UDabdabaHistoryPlayerComponent>())
	{
		return OnController;
	}
	return Controller->PlayerState ? Controller->PlayerState->FindComponentByClass<UDabdabaHistoryPlayerComponent>() : nullptr;
}

FText UDabdabaHistoryMissionScreen::SpeakerName(const UObject* Context, FName Speaker)
{
	const UDabdabaHistorySubsystem* History = UDabdabaHistorySubsystem::Get(Context);
	const UDabdabaHistoryMissionDefinition* Mission = History ? History->GetActiveMission() : nullptr;
	if (Mission)
	{
		for (const FDabdabaHistoryCharacter& Character : Mission->Characters)
		{
			if (Character.Id == Speaker)
			{
				return Character.Name;
			}
		}
	}
	return FText::GetEmpty();
}

const UDabdabaHistoryMissionDefinition* UDabdabaHistoryMissionScreen::GetMission() const
{
	const UWorld* World = GetWorld();
	const ADabdabaHistoryGameState* State = World ? World->GetGameState<ADabdabaHistoryGameState>() : nullptr;
	const UDabdabaHistorySubsystem* History = State ? UDabdabaHistorySubsystem::Get(this) : nullptr;
	return History ? History->GetMission(State->GetMissionId()) : nullptr;
}

bool UDabdabaHistoryMissionScreen::IsModal() const
{
	const UWorld* World = GetWorld();
	const ADabdabaHistoryGameState* State = World ? World->GetGameState<ADabdabaHistoryGameState>() : nullptr;
	return State && (State->GetPhase() == EDabdabaHistoryPhase::WaitingForPlayers || State->GetPhase() == EDabdabaHistoryPhase::Debrief);
}

void UDabdabaHistoryMissionScreen::OnShown()
{
	const UWorld* World = GetWorld();
	if (ADabdabaHistoryGameState* State = World ? World->GetGameState<ADabdabaHistoryGameState>() : nullptr)
	{
		State->OnHistoryStateChanged.AddUniqueDynamic(this, &UDabdabaHistoryMissionScreen::HandleChanged);
	}
	if (UDabdabaHistoryPlayerComponent* Player = FindPlayer(GetOwningPlayer()))
	{
		Player->OnPlayerStateChanged.AddUniqueDynamic(this, &UDabdabaHistoryMissionScreen::HandleChanged);
	}
}

void UDabdabaHistoryMissionScreen::HandleChanged()
{
	Redraw();
}

UWidget* UDabdabaHistoryMissionScreen::Build(const FDabdabaUI& UI)
{
	DialText = nullptr;
	SuspicionText = nullptr;
	SuspicionBar = nullptr;
	const UWorld* World = GetWorld();
	const ADabdabaHistoryGameState* State = World ? World->GetGameState<ADabdabaHistoryGameState>() : nullptr;
	const UDabdabaHistoryMissionDefinition* Mission = GetMission();
	if (!State || !Mission)
	{
		return UI.Space(1.f);
	}
	switch (State->GetPhase())
	{
	case EDabdabaHistoryPhase::WaitingForPlayers: return BuildLobby(UI, *Mission);
	case EDabdabaHistoryPhase::Debrief: return BuildDebrief(UI, *Mission);
	case EDabdabaHistoryPhase::InProgress: return BuildPlay(UI, *Mission);
	case EDabdabaHistoryPhase::Ending:
	{
		UCanvasPanel* Panel = UI.Panel();
		FDabdabaUI::Place(Panel, UI.Sized(UI.Box(UI.Column({ UI.Section(DabdabaText::Get(TEXT("History.Today"))), UI.Heading(Mission->Ending.SiteToday, 26.f), UI.Para(Mission->Ending.Description, EDabdabaUIColour::Paper) }), EDabdabaUIColour::Panel, 12.f, FMargin(16.f)), 460.f),
			FVector2D(0.5, 1), FVector2D(0.5, 1), FVector2D(0, -24));
		return Panel;
	}
	default:
		return UI.Stack({ FDabdabaItem(UI.Heading(DabdabaText::Get(TEXT("History.Returning")), 28.f), 0.f, HAlign_Center, VAlign_Center) });
	}
}

UWidget* UDabdabaHistoryMissionScreen::BuildLobby(const FDabdabaUI& UI, const UDabdabaHistoryMissionDefinition& Mission)
{
	const UDabdabaHistoryPlayerComponent* Player = FindPlayer(GetOwningPlayer());
	TArray<FDabdabaItem> Sides;
	for (const FDabdabaHistorySide& Side : Mission.Sides)
	{
		const FName Id = Side.Id;
		FString Commanders;
		for (const FDabdabaHistoryCommander& Commander : Side.Commanders)
		{
			Commanders += (Commanders.IsEmpty() ? TEXT("") : TEXT(", ")) + Commander.Name;
		}
		const bool bMine = Player && Player->GetSideId() == Id;
		// Both sides are explained, also the one nobody may play.
		TArray<FDabdabaItem> Lines = { UI.Text(Side.Name, 16.f, EDabdabaUIColour::Paper, true), UI.Para(Side.Motive) };
		if (!Commanders.IsEmpty())
		{
			Lines.Add(UI.Small(DabdabaText::Format(TEXT("History.Commanders"), FText::FromString(Commanders))));
		}
		if (Side.bPlayable)
		{
			Lines.Add(UI.Button(DabdabaText::Get(bMine ? TEXT("History.SideChosen") : TEXT("History.ChooseSide")), [this, Id]()
			{
				if (UDabdabaHistoryPlayerComponent* Each = FindPlayer(GetOwningPlayer()))
				{
					Each->ServerChooseSide(Id);
				}
			}, bMine ? EDabdabaButtonStyle::Selected : EDabdabaButtonStyle::Outline));
		}
		Sides.Add(UI.Box(UI.Column(Lines, 4.f)));
	}
	const bool bReady = Player && Player->bReady;
	return UI.Box(UI.Column({
		UI.Heading(Mission.DisplayName, 34.f), UI.Small(Mission.DateLabel),
		FDabdabaItem(MainScroll(UI, UI.Column(Sides)), 1.f),
		UI.Button(DabdabaText::Get(bReady ? TEXT("History.Waiting") : TEXT("History.Ready")), [this]()
		{
			if (UDabdabaHistoryPlayerComponent* Each = FindPlayer(GetOwningPlayer()))
			{
				Each->ServerSetReady();
			}
		}, EDabdabaButtonStyle::Primary, 48.f, !bReady) }), EDabdabaUIColour::Clear, 0.f, FMargin(28.f, 16.f));
}

AActor* UDabdabaHistoryMissionScreen::FindNearby(const UDabdabaHistoryMissionDefinition& Mission) const
{
	const ADabdabaCharacter* Me = GetDabdabaCharacter();
	const UWorld* World = GetWorld();
	if (!Me || !World)
	{
		return nullptr;
	}
	const double Reach = Mission.Mechanics.InteractRangeM * 100.0;
	AActor* Best = nullptr;
	double BestDistance = Reach;
	for (TActorIterator<ADabdabaHistoryMissionPoint> It(World); It; ++It)
	{
		const double Distance = FVector::Dist(It->GetActorLocation(), Me->GetActorLocation());
		if (Distance <= BestDistance && !It->IsHidden())
		{
			Best = *It;
			BestDistance = Distance;
		}
	}
	ADabdabaHistoryTransmitter* Radio = ADabdabaHistoryTransmitter::Find(World);
	if (Radio && !Radio->IsPacked() && FVector::Dist(Radio->GetActorLocation(), Me->GetActorLocation()) <= BestDistance)
	{
		Best = Radio;
	}
	return Best;
}

void UDabdabaHistoryMissionScreen::TurnDial(float Direction)
{
	const UDabdabaHistoryMissionDefinition* Mission = GetMission();
	if (UDabdabaHistoryPlayerComponent* Each = Mission ? FindPlayer(GetOwningPlayer()) : nullptr)
	{
		Each->ServerSetDialInput(Direction * Mission->Mechanics.MaxDialRateMPerSecond);
	}
}

UWidget* UDabdabaHistoryMissionScreen::BuildPlay(const FDabdabaUI& UI, const UDabdabaHistoryMissionDefinition& Mission)
{
	const ADabdabaHistoryGameState* State = GetWorld()->GetGameState<ADabdabaHistoryGameState>();
	const UDabdabaHistoryPlayerComponent* Player = FindPlayer(GetOwningPlayer());
	const bool bHindi = DabdabaText::GetLanguage() == TEXT("hi");
	TArray<FDabdabaItem> Rows = { UI.Hud(Mission.DisplayName, 13.f, EDabdabaUIColour::Saffron, true) };
	for (const FDabdabaHistoryObjectiveStatus& Goal : State->GetObjectives())
	{
		const FDabdabaHistoryObjective* Objective = Mission.Objectives.FindByPredicate([&Goal](const FDabdabaHistoryObjective& Each) { return Each.Id == Goal.Id; });
		if (!Objective || Goal.State != EDabdabaHistoryObjectiveState::Active)
		{
			continue;
		}
		const FText& Title = bHindi && !Objective->TitleHindi.IsEmpty() ? Objective->TitleHindi : Objective->Title;
		UTextBlock* Line = UI.Hud(Goal.Target > 1 ? DabdabaText::Format(TEXT("History.Objective"), Title, Goal.Progress, Goal.Target) : Title, 14.f, EDabdabaUIColour::Paper, true);
		Line->SetAutoWrapText(true);
		Rows.Add(UI.Row({ FDabdabaItem(UI.Icon(EDabdabaShape::Diamond, EDabdabaUIColour::Saffron, 12.f), 0.f, HAlign_Center, VAlign_Top), FDabdabaItem(Line, 1.f) }, 6.f));
	}
	if (Player && Player->GetCarriedItems().Num() > 0)
	{
		Rows.Add(UI.Hud(DabdabaText::Format(TEXT("History.Carrying"), Player->GetCarriedItems().Num()), 12.f));
	}
	if (Mission.Mechanics.BaseGainPerSecond > 0.f)
	{
		SuspicionText = UI.Hud(DabdabaText::Get(TEXT("History.Suspicion")), 12.f);
		SuspicionBar = UI.Canvas(FVector2D(200.0, 6.0), [this](FDabdabaPainter& P)
		{
			const UDabdabaHistoryPlayerComponent* Each = FindPlayer(GetOwningPlayer());
			const float Amount = Each ? FMath::Clamp(Each->GetSuspicion(), 0.f, 1.f) : 0.f;
			P.Box(FVector2f::ZeroVector, P.Size(), 3.f, UDabdabaUIStyle::Colour(EDabdabaUIColour::Line));
			P.NextLayer();
			P.Box(FVector2f::ZeroVector, FVector2f(P.Size().X * Amount, P.Size().Y), 3.f, UDabdabaUIStyle::Colour(Amount > 0.5f ? EDabdabaUIColour::Siren : EDabdabaUIColour::Saffron));
		});
		Rows.Add(SuspicionText.Get());
		Rows.Add(SuspicionBar.Get());
	}
	UCanvasPanel* Panel = UI.Panel();
	FDabdabaUI::Place(Panel, UI.Sized(UI.Box(UI.Column(Rows, 4.f), EDabdabaUIColour::HudShade, 10.f, FMargin(10.f, 8.f)), 250.f), FVector2D(1, 0), FVector2D(1, 0), FVector2D(-14, 140));

	AActor* Near = Nearby.Get();
	if (Near)
	{
		ADabdabaHistoryTransmitter* Radio = Cast<ADabdabaHistoryTransmitter>(Near);
		TArray<FDabdabaItem> Controls = { UI.Button(DabdabaText::Get(Radio ? TEXT("History.UseRadio") : TEXT("History.Interact")), [this]()
		{
			UDabdabaHistoryPlayerComponent* Each = FindPlayer(GetOwningPlayer());
			if (Each && Nearby.IsValid())
			{
				Each->ServerInteract(Nearby.Get());
			}
		}, EDabdabaButtonStyle::Primary, 48.f) };
		if (Radio && Radio->IsAssembled())
		{
			// The dial moves while a button is held, the way a hand keeps turning a knob.
			DialText = UI.Text(FText::GetEmpty(), 15.f, EDabdabaUIColour::Paper, true);
			Controls.Add(UI.Row({
				UI.HoldButton(DabdabaText::Get(TEXT("History.DialDown")), [this](bool bDown) { TurnDial(bDown ? -1.f : 0.f); }, 56.f),
				FDabdabaItem(DialText.Get(), 1.f, HAlign_Center, VAlign_Center),
				UI.HoldButton(DabdabaText::Get(TEXT("History.DialUp")), [this](bool bDown) { TurnDial(bDown ? 1.f : 0.f); }, 56.f) }));
			const bool bLive = Radio->IsOnAir();
			Controls.Add(UI.Button(DabdabaText::Get(bLive ? TEXT("History.OffAir") : TEXT("History.OnAir")), [this, bLive]()
			{
				if (UDabdabaHistoryPlayerComponent* Each = FindPlayer(GetOwningPlayer()))
				{
					Each->ServerSetOnAir(!bLive);
				}
			}, bLive ? EDabdabaButtonStyle::Danger : EDabdabaButtonStyle::Outline));
		}
		FDabdabaUI::Place(Panel, UI.Sized(UI.Box(UI.Column(Controls), EDabdabaUIColour::Panel, 12.f), 290.f), FVector2D(0.5, 1), FVector2D(0.5, 1), FVector2D(-20, -20));
	}
	return Panel;
}

UWidget* UDabdabaHistoryMissionScreen::BuildRecord(const FDabdabaUI& UI, const UDabdabaHistoryMissionDefinition& Mission)
{
	TArray<FDabdabaItem> Rows = { UI.Heading(DabdabaText::Get(TEXT("History.WhatHappened")), 28.f, EDabdabaUIColour::Saffron), UI.Para(Mission.WhatReallyHappened, EDabdabaUIColour::Paper, 16.f) };
	if (Mission.Disagreements.Num() > 0)
	{
		Rows.Add(UI.Section(DabdabaText::Get(TEXT("History.Disagreements"))));
		for (const FDabdabaHistoryDisagreement& Each : Mission.Disagreements)
		{
			Rows.Add(UI.Text(Each.Topic, 14.f, EDabdabaUIColour::Paper, true));
			Rows.Add(UI.Para(Each.Note));
		}
	}
	if (Mission.Sources.Num() > 0)
	{
		Rows.Add(UI.Section(DabdabaText::Get(TEXT("History.Sources"))));
		for (const FDabdabaHistorySource& Source : Mission.Sources)
		{
			Rows.Add(UI.Para(FText::FromString(Source.Year > 0 ? FString::Printf(TEXT("%s, %s (%d)"), *Source.Author, *Source.Title, Source.Year) : FString::Printf(TEXT("%s, %s"), *Source.Author, *Source.Title))));
		}
	}
	return UI.Column(Rows);
}

UWidget* UDabdabaHistoryMissionScreen::BuildDebrief(const FDabdabaUI& UI, const UDabdabaHistoryMissionDefinition& Mission)
{
	const UDabdabaHistoryPlayerComponent* Player = FindPlayer(GetOwningPlayer());
	const bool bQuizDone = Player && Player->bQuizDone;
	TArray<FDabdabaItem> Right;
	if (Mission.Quiz.Num() > 0 && !bQuizDone)
	{
		if (Answers.Num() != Mission.Quiz.Num())
		{
			Answers.Init(INDEX_NONE, Mission.Quiz.Num());
		}
		Right.Add(UI.Section(DabdabaText::Get(TEXT("History.Quiz"))));
		Right.Add(UI.Small(DabdabaText::Format(TEXT("History.QuizHelp"), Mission.QuizPassPercent)));
		for (int32 Index = 0; Index < Mission.Quiz.Num(); ++Index)
		{
			Right.Add(UI.Para(Mission.Quiz[Index].Question, EDabdabaUIColour::Paper, 15.f));
			for (int32 Option = 0; Option < Mission.Quiz[Index].Options.Num(); ++Option)
			{
				Right.Add(UI.Button(Mission.Quiz[Index].Options[Option], [this, Index, Option]() { Answers[Index] = Option; Redraw(); },
					Answers[Index] == Option ? EDabdabaButtonStyle::Selected : EDabdabaButtonStyle::Row, 44.f, !bAnswersSent));
			}
		}
		Right.Add(UI.Button(DabdabaText::Get(TEXT("Quiz.Send")), [this]()
		{
			if (UDabdabaHistoryPlayerComponent* Each = FindPlayer(GetOwningPlayer()))
			{
				bAnswersSent = true;
				Each->ServerSubmitQuiz(Answers);
				Redraw();
			}
		}, EDabdabaButtonStyle::Primary, 44.f, !Answers.Contains(INDEX_NONE) && !bAnswersSent));
	}
	else
	{
		if (bQuizDone)
		{
			const bool bPass = Player->bQuizPassed;
			Right.Add(UI.Heading(DabdabaText::Get(bPass ? TEXT("History.QuizPassed") : TEXT("History.QuizFailed")), 24.f, bPass ? EDabdabaUIColour::Teal : EDabdabaUIColour::Saffron));
		}
		Right.Add(UI.Section(DabdabaText::Get(TEXT("History.Rewards"))));
		for (const FDabdabaHistoryReward& Reward : Mission.Rewards)
		{
			Right.Add(UI.Row({ FDabdabaItem(UI.Icon(EDabdabaShape::Star, EDabdabaUIColour::Gold, 14.f), 0.f, HAlign_Center, VAlign_Center), FDabdabaItem(UI.Text(Reward.Name), 1.f) }, 6.f));
		}
		Right.Add(UI.Button(DabdabaText::Get(TEXT("History.Return")), [this]()
		{
			if (UDabdabaHistoryPlayerComponent* Each = FindPlayer(GetOwningPlayer()))
			{
				Each->ReturnToCity();
			}
		}, EDabdabaButtonStyle::Primary, 48.f));
	}
	return UI.Box(UI.Row({ FDabdabaItem(MainScroll(UI, BuildRecord(UI, Mission)), 1.3f), FDabdabaItem(UI.Scroll(UI.Column(Right)), 1.f) }, 22.f), EDabdabaUIColour::Clear, 0.f, FMargin(28.f, 16.f));
}

void UDabdabaHistoryMissionScreen::Poll()
{
	const UDabdabaHistoryMissionDefinition* Mission = GetMission();
	const UWorld* World = GetWorld();
	const ADabdabaHistoryGameState* State = World ? World->GetGameState<ADabdabaHistoryGameState>() : nullptr;
	if (!Mission || !State || State->GetPhase() != EDabdabaHistoryPhase::InProgress)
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
	const ADabdabaHistoryTransmitter* Radio = Cast<ADabdabaHistoryTransmitter>(Near);
	if (Radio && Radio->IsAssembled() != (DialText != nullptr))
	{
		Redraw();
	}
	else if (Radio && DialText)
	{
		DialText->SetText(DabdabaText::Format(TEXT("History.Dial"), FText::FromString(FString::Printf(TEXT("%.2f"), Radio->GetDial())), FMath::RoundToInt(Radio->GetSignalQuality() * 100.f)));
	}
}
