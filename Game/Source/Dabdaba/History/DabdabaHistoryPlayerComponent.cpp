// Copyright DABDABA. All rights reserved.

#include "History/DabdabaHistoryPlayerComponent.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "History/DabdabaHistoryGameMode.h"
#include "History/DabdabaHistoryGameState.h"
#include "History/DabdabaHistoryMissionDefinition.h"
#include "History/DabdabaHistorySubsystem.h"
#include "Character/DabdabaAppearance.h"
#include "Net/DabdabaServerTravelSubsystem.h"
#include "Net/UnrealNetwork.h"
#include "Rules/DialogueRules.h"
#include "Story/DabdabaAncestorLibrary.h"
#include "Story/DabdabaStoryDirector.h"
#include "Story/DabdabaStoryTypes.h"
#include "TimerManager.h"
#include "UI/DabdabaText.h"

UDabdabaHistoryPlayerComponent::UDabdabaHistoryPlayerComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UDabdabaHistoryPlayerComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UDabdabaHistoryPlayerComponent, SideId);
	DOREPLIFETIME(UDabdabaHistoryPlayerComponent, Clothing);
	DOREPLIFETIME(UDabdabaHistoryPlayerComponent, CarriedItems);
	DOREPLIFETIME(UDabdabaHistoryPlayerComponent, bWeaponsEnabled);
	DOREPLIFETIME(UDabdabaHistoryPlayerComponent, Suspicion);
	DOREPLIFETIME_CONDITION(UDabdabaHistoryPlayerComponent, HeroName, COND_OwnerOnly);
}

APlayerController* UDabdabaHistoryPlayerComponent::GetController() const
{
	return Cast<APlayerController>(GetOwner());
}

APawn* UDabdabaHistoryPlayerComponent::GetPawn() const
{
	const APlayerController* Controller = GetController();
	return Controller ? Controller->GetPawn() : nullptr;
}

ADabdabaHistoryGameMode* UDabdabaHistoryPlayerComponent::GetGameMode() const
{
	return GetWorld() ? GetWorld()->GetAuthGameMode<ADabdabaHistoryGameMode>() : nullptr;
}

void UDabdabaHistoryPlayerComponent::ServerInteract_Implementation(AActor* Target)
{
	ADabdabaHistoryGameMode* GameMode = GetGameMode();
	if (GameMode && IsValid(Target))
	{
		GameMode->HandleInteract(*this, *Target);
	}
}

void UDabdabaHistoryPlayerComponent::ServerSetDialInput_Implementation(float MetresPerSecond)
{
	// The radio rules clamp the rate; only a non-finite value could get past a clamp.
	DialInput = FMath::IsFinite(MetresPerSecond) ? MetresPerSecond : 0.f;
}

void UDabdabaHistoryPlayerComponent::ServerSetOnAir_Implementation(bool bOn)
{
	if (ADabdabaHistoryGameMode* GameMode = GetGameMode())
	{
		GameMode->HandleSetOnAir(*this, bOn);
	}
}

void UDabdabaHistoryPlayerComponent::ServerChooseSide_Implementation(FName NewSideId)
{
	if (ADabdabaHistoryGameMode* GameMode = GetGameMode())
	{
		GameMode->HandleChooseSide(*this, NewSideId);
	}
}

void UDabdabaHistoryPlayerComponent::ServerSetReady_Implementation()
{
	bReady = true;
}

void UDabdabaHistoryPlayerComponent::ServerSubmitQuiz_Implementation(const TArray<int32>& Answers)
{
	if (ADabdabaHistoryGameMode* GameMode = GetGameMode())
	{
		GameMode->HandleQuiz(*this, Answers);
	}
}

const UDabdabaHistoryMissionDefinition* UDabdabaHistoryPlayerComponent::GetMission() const
{
	const UDabdabaHistorySubsystem* History = UDabdabaHistorySubsystem::Get(this);
	const ADabdabaHistoryGameState* State = GetWorld() ? GetWorld()->GetGameState<ADabdabaHistoryGameState>() : nullptr;
	return History && State ? History->GetMission(State->GetMissionId()) : nullptr;
}

void UDabdabaHistoryPlayerComponent::ClientPlayLine_Implementation(FName LineId)
{
	LineQueue.Add(LineId);
	if (!GetWorld()->GetTimerManager().IsTimerActive(LineTimer))
	{
		PlayNextLine();
	}
}

FText UDabdabaHistoryPlayerComponent::GetLineText(const FDabdabaHistoryDialogueLine& Line) const
{
	const UDabdabaHistoryMissionDefinition* Mission = GetMission();
	const FText Table = DabdabaText::GetLanguage() == TEXT("hi") && !Line.Hindi.IsEmpty() ? Line.Hindi : Line.English;
	if (!Mission)
	{
		return Table;
	}
	const APawn* Pawn = GetPawn();
	const UDabdabaAppearanceComponent* Look = Pawn ? Pawn->FindComponentByClass<UDabdabaAppearanceComponent>() : nullptr;
	const FName Ancestor = Mission->PresentObjectives.Contains(Line.Objective) ? FName() : Mission->Ancestor;
	const dabdaba::rules::story::EGrammar Grammar = UDabdabaAncestorLibrary::GrammarOf(this, Look ? Look->GetAppearance().Voice : FName(), Ancestor);
	const FString Base = FString::Printf(TEXT("History.%s.%s"), *Mission->MissionId.ToString(), *Line.Id.ToString());
	const FString Key = UTF8_TO_TCHAR(dabdaba::rules::story::VariantKey(TCHAR_TO_UTF8(*Base), Grammar).c_str());
	const FString Words = DabdabaText::Has(Key) ? DabdabaText::Get(Key).ToString() : Table.ToString();
	return FText::FromString(UTF8_TO_TCHAR(dabdaba::rules::story::FillLine(TCHAR_TO_UTF8(*Words), TCHAR_TO_UTF8(*HeroName)).c_str()));
}

void UDabdabaHistoryPlayerComponent::PlayNextLine()
{
	const UDabdabaHistoryMissionDefinition* Mission = GetMission();
	const FDabdabaHistoryDialogueLine* Line = nullptr;
	while (Mission && !Line && LineQueue.Num() > 0)
	{
		const FName LineId = LineQueue[0];
		LineQueue.RemoveAt(0);
		Line = Mission->Dialogue.FindByPredicate([LineId](const FDabdabaHistoryDialogueLine& Each) { return Each.Id == LineId; });
	}
	if (!Line)
	{
		return;
	}
	UDabdabaStoryDirector* Director = UDabdabaStoryDirector::Get(this);
	const ADabdabaHistoryGameState* State = GetWorld()->GetGameState<ADabdabaHistoryGameState>();
	const FDabdabaAncestorRow* Ancestor = UDabdabaAncestorLibrary::FindAncestor(this, Mission->Ancestor);
	if (Director && Ancestor && State && !State->IsPresentDay() && !bLullabyPlayed)
	{
		// The family's lullaby as this ancestor knew it opens every chapter.
		bLullabyPlayed = true;
		Director->PlayLullaby(FName(*Ancestor->Lullaby));
	}
	OnLinePlayed.Broadcast(*Line);
	const double Seconds = dabdaba::rules::story::ReadingSeconds(TCHAR_TO_UTF8(*GetLineText(*Line).ToString()));
	GetWorld()->GetTimerManager().SetTimer(LineTimer, this, &UDabdabaHistoryPlayerComponent::PlayNextLine, static_cast<float>(Seconds), false);
}

void UDabdabaHistoryPlayerComponent::ClientNotice_Implementation(const FText& Message)
{
	OnNotice.Broadcast(Message);
}

void UDabdabaHistoryPlayerComponent::ClientMissionCompleted_Implementation(const FDabdabaHistoryCompletion& Completion)
{
	if (UDabdabaHistorySubsystem* History = UDabdabaHistorySubsystem::Get(this))
	{
		History->NotifyMissionCompleted(Completion);
	}
}

void UDabdabaHistoryPlayerComponent::ClientReturnToCity_Implementation()
{
	ReturnToCity();
}

void UDabdabaHistoryPlayerComponent::ReturnToCity()
{
	const APlayerController* Controller = GetController();
	UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	if (!Controller || !Controller->IsLocalController() || !GameInstance)
	{
		return;
	}
	// The travel subsystem kept the transform given to TravelToSession, so the player lands on the same spot.
	if (UDabdabaServerTravelSubsystem* Travel = GameInstance->GetSubsystem<UDabdabaServerTravelSubsystem>())
	{
		Travel->ReturnToCity();
	}
}

void UDabdabaHistoryPlayerComponent::SetSide(FName InSideId, const TArray<FName>& InClothing, bool bInWeaponsEnabled)
{
	SideId = InSideId;
	Clothing = InClothing;
	bWeaponsEnabled = bInWeaponsEnabled;
	OnRep_Player();
}

void UDabdabaHistoryPlayerComponent::SetCarriedItems(const TArray<FName>& Items)
{
	CarriedItems = Items;
	OnRep_Player();
}

void UDabdabaHistoryPlayerComponent::AddItem(FName ItemId)
{
	CarriedItems.Add(ItemId);
	OnRep_Player();
}

bool UDabdabaHistoryPlayerComponent::RemoveItem(FName ItemId)
{
	if (CarriedItems.RemoveSingle(ItemId) == 0)
	{
		return false;
	}
	OnRep_Player();
	return true;
}

void UDabdabaHistoryPlayerComponent::SetSuspicion(float Value)
{
	Suspicion = Value;
}

int32 UDabdabaHistoryPlayerComponent::CountContraband(const FDabdabaHistoryMechanics& Mechanics) const
{
	int32 Count = 0;
	for (const FName& Item : CarriedItems)
	{
		Count += Mechanics.ContrabandItems.FindRef(Item);
	}
	return Count;
}

float UDabdabaHistoryPlayerComponent::GetConcealment(const FDabdabaHistoryMechanics& Mechanics) const
{
	float Best = 0.f;
	for (const FName& Item : CarriedItems)
	{
		Best = FMath::Max(Best, Mechanics.ConcealmentItems.FindRef(Item));
	}
	return Best;
}

void UDabdabaHistoryPlayerComponent::OnRep_Player()
{
	OnPlayerStateChanged.Broadcast();
}
