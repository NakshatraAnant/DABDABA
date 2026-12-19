// Copyright DABDABA. All rights reserved.

#include "Law/DabdabaJailSubsystem.h"

#include "Character/DabdabaCharacter.h"
#include "Components/SceneComponent.h"
#include "Core/DabdabaContentSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "HAL/IConsoleManager.h"
#include "Jobs/DabdabaJobSubsystem.h"
#include "Law/DabdabaArrestComponent.h"
#include "Law/DabdabaEvidenceSubsystem.h"
#include "Law/DabdabaGameplayHelpers.h"
#include "Law/DabdabaLawTypes.h"
#include "Law/DabdabaWantedComponent.h"
#include "Net/DabdabaGameMode.h"
#include "TimerManager.h"

#define LOCTEXT_NAMESPACE "DabdabaJail"

ADabdabaJailPoint::ADabdabaJailPoint()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void ADabdabaJailPoint::BeginPlay()
{
	Super::BeginPlay();
	if (UDabdabaJailSubsystem* Jail = GetWorld()->GetSubsystem<UDabdabaJailSubsystem>())
	{
		Jail->RegisterPoint(this);
	}
}

void ADabdabaJailPoint::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UDabdabaJailSubsystem* Jail = GetWorld() ? GetWorld()->GetSubsystem<UDabdabaJailSubsystem>() : nullptr)
	{
		Jail->UnregisterPoint(this);
	}
	Super::EndPlay(EndPlayReason);
}

bool UDabdabaJailSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UDabdabaJailSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (InWorld.GetNetMode() != NM_Client)
	{
		InWorld.GetTimerManager().SetTimer(SentenceTimer, FTimerDelegate::CreateUObject(this, &UDabdabaJailSubsystem::TickSentences), 1.f, true);
		InWorld.GetTimerManager().SetTimer(AdRewardTimer, FTimerDelegate::CreateUObject(this, &UDabdabaJailSubsystem::PollAdRewards),
			FMath::Max(5.f, FDabdabaTuning::Get(this, TEXT("law.ad_reward_poll_s"))), true);
		if (ADabdabaGameMode* GameMode = InWorld.GetAuthGameMode<ADabdabaGameMode>())
		{
			GameMode->OnPlayerReady.AddUObject(this, &UDabdabaJailSubsystem::HandlePlayerReady);
		}
	}
}

void UDabdabaJailSubsystem::HandlePlayerReady(ADabdabaCharacter* Character, const TSharedPtr<FJsonObject>& SessionPayload)
{
	// Logging out does not end a sentence: an open record puts the player back in the yard for its full time.
	const TSharedPtr<FJsonObject>* Record = nullptr;
	if (!Character || !SessionPayload.IsValid() || !SessionPayload->TryGetObjectField(TEXT("jail"), Record) || !Record || !Record->IsValid())
	{
		return;
	}
	double Minutes = 0.0;
	double Skipped = 0.0;
	double FirLevel = 1.0;
	(*Record)->TryGetNumberField(TEXT("jail_minutes"), Minutes);
	(*Record)->TryGetNumberField(TEXT("jail_minutes_skipped"), Skipped);
	(*Record)->TryGetNumberField(TEXT("fir_level"), FirLevel);
	StartSentence(Character, FMath::RoundToInt(Minutes), FMath::RoundToInt(FirLevel), DabdabaGameplay::NowUnix(this));
	if (Skipped >= 1.0)
	{
		ApplyAdMinuteSkip(Character);
	}
}

void UDabdabaJailSubsystem::PollAdRewards()
{
	// The ad is verified by Nakama; the world only learns about the minute by asking. Only inmates are asked about.
	for (const FInmate& Inmate : Inmates)
	{
		if (Inmate.SkippedMinutes > 0 || Inmate.CharacterId.IsEmpty() || !Inmate.Pawn.IsValid())
		{
			continue;
		}
		TWeakObjectPtr<UDabdabaJailSubsystem> WeakThis(this);
		TWeakObjectPtr<APawn> WeakPawn(Inmate.Pawn);
		DabdabaGameplay::CallServerRpc(this, TEXT("srv_ad_rewards_pending"), DabdabaGameplay::CharacterPayload(Inmate.CharacterId), FDabdabaRpcComplete::CreateLambda([WeakThis, WeakPawn](const FDabdabaRpcResult& Result)
		{
			UDabdabaJailSubsystem* Self = WeakThis.Get();
			const TArray<TSharedPtr<FJsonValue>>* Rewards = nullptr;
			if (!Self || !WeakPawn.IsValid() || !Result.bOk || !Result.Payload.IsValid() || !Result.Payload->TryGetArrayField(TEXT("rewards"), Rewards) || !Rewards)
			{
				return;
			}
			for (const TSharedPtr<FJsonValue>& Value : *Rewards)
			{
				const TSharedPtr<FJsonObject>* Reward = nullptr;
				FString RewardId;
				if (!Value.IsValid() || !Value->TryGetObject(Reward) || !Reward || !(*Reward)->TryGetStringField(TEXT("reward_id"), RewardId))
				{
					continue;
				}
				if (RewardId == TEXT("skip_jail_minute"))
				{
					Self->ApplyAdMinuteSkip(WeakPawn.Get());
				}
				else
				{
					// The call collects every pending reward at once, so pass on the ones that are not ours.
					Self->OnOtherAdReward.Broadcast(WeakPawn.Get(), FName(*RewardId));
				}
			}
		}));
	}
}

void UDabdabaJailSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(SentenceTimer);
		World->GetTimerManager().ClearTimer(AdRewardTimer);
	}
	Inmates.Reset();
	Super::Deinitialize();
}

void UDabdabaJailSubsystem::RegisterPoint(ADabdabaJailPoint* Point)
{
	Points.AddUnique(Point);
}

void UDabdabaJailSubsystem::UnregisterPoint(ADabdabaJailPoint* Point)
{
	Points.Remove(Point);
}

ADabdabaJailPoint* UDabdabaJailSubsystem::FindPoint(EDabdabaJailPointKind Kind, const FVector& Near) const
{
	ADabdabaJailPoint* Best = nullptr;
	double BestDist = TNumericLimits<double>::Max();
	for (const TWeakObjectPtr<ADabdabaJailPoint>& Point : Points)
	{
		if (Point.IsValid() && Point->Kind == Kind)
		{
			const double Dist = FVector::DistSquared(Point->GetActorLocation(), Near);
			if (Dist < BestDist)
			{
				BestDist = Dist;
				Best = Point.Get();
			}
		}
	}
	return Best;
}

bool UDabdabaJailSubsystem::IsAtLockup(const FVector& Location) const
{
	const ADabdabaJailPoint* Lockup = FindPoint(EDabdabaJailPointKind::Lockup, Location);
	const float Radius = FDabdabaTuning::Get(this, TEXT("law.lockup_radius_m")) * 100.f;
	return Lockup && FVector::DistSquared(Lockup->GetActorLocation(), Location) <= FMath::Square(Radius);
}

void UDabdabaJailSubsystem::MovePawnTo(APawn* Pawn, EDabdabaJailPointKind Kind) const
{
	if (const ADabdabaJailPoint* Point = Pawn ? FindPoint(Kind, Pawn->GetActorLocation()) : nullptr)
	{
		Pawn->TeleportTo(Point->GetActorLocation(), Point->GetActorRotation());
	}
	else if (Pawn)
	{
		UE_LOG(LogDabdabaLaw, Error, TEXT("No jail point of kind %d in the level (docs/manual/WS-F.md)"), static_cast<int32>(Kind));
	}
}

void UDabdabaJailSubsystem::BookSuspect(APawn* Suspect, APawn* Officer)
{
	UDabdabaWantedComponent* Wanted = UDabdabaWantedComponent::Get(Suspect);
	const FString SuspectId = DabdabaGameplay::GetCharacterId(Suspect);
	if (!Wanted || SuspectId.IsEmpty() || IsJailed(Suspect))
	{
		return;
	}
	UDabdabaEvidenceSubsystem* Evidence = GetWorld()->GetSubsystem<UDabdabaEvidenceSubsystem>();
	FDabdabaWarrant Warrant;
	const bool bWarrant = Evidence && Evidence->FindWarrant(SuspectId, Warrant);

	// The level for bail and jail: the current FIR, or the warrant's crime when the FIR had already cleared.
	int32 FirLevel = Wanted->GetFirLevel();
	// The record lists each offence once (the backend takes at most 20).
	TArray<FName> Charges;
	for (const FName& Charge : Wanted->GetActiveCharges())
	{
		if (Charges.Num() < 19)
		{
			Charges.AddUnique(Charge);
		}
	}
	if (bWarrant)
	{
		if (const FDabdabaCase* Case = Evidence->FindCase(Warrant.CaseId))
		{
			Charges.AddUnique(Case->CrimeId);
			if (const FDabdabaCrimeRow* Crime = DabdabaLaw::FindCrime(this, Case->CrimeId))
			{
				FirLevel = FMath::Max(FirLevel, Crime->FirLevel);
			}
		}
	}
	FirLevel = FMath::Clamp(FirLevel, 1, 5);
	const FString OfficerId = DabdabaGameplay::GetCharacterId(Officer);

	TSharedRef<FJsonObject> Payload = DabdabaGameplay::KeyedPayload(SuspectId);
	TArray<TSharedPtr<FJsonValue>> ChargeValues;
	for (const FName& Charge : Charges)
	{
		ChargeValues.Add(MakeShared<FJsonValueString>(Charge.ToString()));
	}
	Payload->SetArrayField(TEXT("charges"), ChargeValues);
	Payload->SetNumberField(TEXT("fir_level"), FirLevel);
	Payload->SetStringField(TEXT("arresting_officer"), OfficerId.IsEmpty() ? TEXT("npc_police") : OfficerId);
	if (bWarrant)
	{
		Payload->SetStringField(TEXT("warrant_id"), Warrant.WarrantId);
	}

	if (const UDabdabaContentSubsystem* Content = Charges.Num() == 0 ? DabdabaGameplay::GetContent(this) : nullptr)
	{
		// Only a level set from the console comes without a charge; the record still needs one that fits the level.
		for (const FDabdabaCrimeRow* Row : Content->GetAllRows<FDabdabaCrimeRow>(DabdabaLawTables::Crimes))
		{
			if (Row->FirLevel == FirLevel || Charges.Num() == 0)
			{
				Charges = {FName(*Row->Id)};
			}
		}
	}

	// Local state changes now so the suspect cannot walk away while the record is written.
	const int32 FallbackMinutes = dabdaba::rules::JailMinutesForLevel(DabdabaLaw::BuildFirTable(this), FirLevel);
	Wanted->ClearWanted();
	const int32 ClosedCases = Evidence ? Evidence->CloseCasesFor(SuspectId) : 0;
	StartSentence(Suspect, FallbackMinutes, FirLevel, DabdabaGameplay::NowUnix(this));

	TWeakObjectPtr<UDabdabaJailSubsystem> WeakThis(this);
	TWeakObjectPtr<APawn> WeakSuspect(Suspect);
	TWeakObjectPtr<APawn> WeakOfficer(OfficerId.IsEmpty() ? nullptr : Officer);
	DabdabaGameplay::CallServerRpc(this, TEXT("srv_arrest_record"), Payload, FDabdabaRpcComplete::CreateLambda([WeakThis, WeakSuspect, WeakOfficer, bWarrant, ClosedCases](const FDabdabaRpcResult& Result)
	{
		UDabdabaJailSubsystem* Self = WeakThis.Get();
		if (!Self || !Result.bOk || !Result.Payload.IsValid())
		{
			UE_LOG(LogDabdabaLaw, Warning, TEXT("srv_arrest_record failed (%s); serving the table's jail minutes"), *Result.Reason);
			return;
		}
		// Bonuses wait for the record: its id is the unique reference Nakama pays once.
		FString RecordId;
		UDabdabaJobSubsystem* Jobs = Self->GetWorld()->GetSubsystem<UDabdabaJobSubsystem>();
		if (Result.Payload->TryGetStringField(TEXT("record_id"), RecordId) && Jobs && WeakOfficer.IsValid())
		{
			Jobs->ReportPoliceBonus(WeakOfficer.Get(), bWarrant ? TEXT("arrest_with_warrant") : TEXT("arrest"), RecordId);
			for (int32 Index = 0; Index < ClosedCases; ++Index)
			{
				Jobs->ReportPoliceBonus(WeakOfficer.Get(), TEXT("case_closed"), FString::Printf(TEXT("%s:%d"), *RecordId, Index));
			}
		}
		// The backend's record decides the sentence.
		double Minutes = -1.0;
		Result.Payload->TryGetNumberField(TEXT("jail_minutes"), Minutes);
		if (FInmate* Inmate = Minutes >= 0.0 ? Self->FindInmate(WeakSuspect.Get()) : nullptr)
		{
			Inmate->JailMinutes = FMath::RoundToInt(Minutes);
			if (UDabdabaArrestComponent* Arrest = UDabdabaArrestComponent::Get(WeakSuspect.Get()))
			{
				Arrest->AuthoritySetJailRelease(Inmate->StartUnix + 60 * static_cast<int64>(FMath::Max(0, Inmate->JailMinutes - Inmate->SkippedMinutes)));
			}
		}
	}));
	UE_LOG(LogDabdabaLaw, Log, TEXT("Booked %s (FIR %d, %d charges, warrant %d) by %s"), *SuspectId, FirLevel, Charges.Num(), bWarrant ? 1 : 0, *GetNameSafe(Officer));
}

void UDabdabaJailSubsystem::StartSentence(APawn* Inmate, int32 JailMinutes, int32 FirLevel, int64 StartUnix)
{
	if (!Inmate)
	{
		return;
	}
	Inmates.RemoveAll([Inmate](const FInmate& Existing) { return Existing.Pawn.Get() == Inmate; });
	FInmate Entry;
	Entry.Pawn = Inmate;
	Entry.CharacterId = DabdabaGameplay::GetCharacterId(Inmate);
	Entry.StartUnix = StartUnix;
	Entry.JailMinutes = JailMinutes;
	Entry.FirLevel = FirLevel;
	Inmates.Add(Entry);

	if (UDabdabaArrestComponent* Arrest = UDabdabaArrestComponent::Get(Inmate))
	{
		Arrest->AuthoritySetCuffed(false, nullptr);
		Arrest->AuthoritySetJailRelease(StartUnix + 60 * static_cast<int64>(JailMinutes));
	}
	MovePawnTo(Inmate, EDabdabaJailPointKind::JailYard);
	OnInmateJailed.Broadcast(Inmate, JailMinutes);
	DabdabaGameplay::Notify(Inmate, TEXT("Police"), LOCTEXT("JailedTitle", "Jail"),
		FText::Format(LOCTEXT("JailedBody", "You are in jail for {0} minutes. You can pay bail from the jail phone."), JailMinutes));
}

UDabdabaJailSubsystem::FInmate* UDabdabaJailSubsystem::FindInmate(const APawn* Pawn)
{
	return Inmates.FindByPredicate([Pawn](const FInmate& Inmate) { return Pawn && Inmate.Pawn.Get() == Pawn; });
}

const UDabdabaJailSubsystem::FInmate* UDabdabaJailSubsystem::FindInmate(const APawn* Pawn) const
{
	return Inmates.FindByPredicate([Pawn](const FInmate& Inmate) { return Pawn && Inmate.Pawn.Get() == Pawn; });
}

bool UDabdabaJailSubsystem::IsJailed(const APawn* Pawn) const
{
	return FindInmate(Pawn) != nullptr;
}

float UDabdabaJailSubsystem::GetSecondsRemaining(const APawn* Pawn) const
{
	const FInmate* Inmate = FindInmate(Pawn);
	return Inmate ? static_cast<float>(dabdaba::rules::JailSecondsRemaining(static_cast<double>(Inmate->StartUnix), Inmate->JailMinutes,
		static_cast<double>(DabdabaGameplay::NowUnix(this)), Inmate->SkippedMinutes)) : 0.f;
}

bool UDabdabaJailSubsystem::ApplyAdMinuteSkip(APawn* Inmate)
{
	FInmate* Entry = FindInmate(Inmate);
	if (!Entry || Entry->SkippedMinutes >= 1)
	{
		return false;
	}
	Entry->SkippedMinutes = 1;
	if (UDabdabaArrestComponent* Arrest = UDabdabaArrestComponent::Get(Inmate))
	{
		Arrest->AuthoritySetJailRelease(Entry->StartUnix + 60 * static_cast<int64>(FMath::Max(0, Entry->JailMinutes - 1)));
	}
	return true;
}

void UDabdabaJailSubsystem::PayBail(APawn* Inmate)
{
	const FInmate* Entry = FindInmate(Inmate);
	if (!Entry || Entry->CharacterId.IsEmpty())
	{
		return;
	}
	if (dabdaba::rules::BailItemForLevel(DabdabaLaw::BuildFirTable(this), Entry->FirLevel).empty())
	{
		DabdabaGameplay::Notify(Inmate, TEXT("Police"), LOCTEXT("NoBailTitle", "Bail"), LOCTEXT("NoBailBody", "No bail at this FIR level. You must serve the sentence."));
		return;
	}
	const TSharedRef<FJsonObject> Payload = DabdabaGameplay::KeyedPayload(Entry->CharacterId);
	TWeakObjectPtr<UDabdabaJailSubsystem> WeakThis(this);
	TWeakObjectPtr<APawn> WeakInmate(Inmate);
	DabdabaGameplay::CallServerRpc(this, TEXT("srv_bail_pay"), Payload, FDabdabaRpcComplete::CreateLambda([WeakThis, WeakInmate](const FDabdabaRpcResult& Result)
	{
		UDabdabaJailSubsystem* Self = WeakThis.Get();
		APawn* Pawn = WeakInmate.Get();
		if (!Self || !Pawn)
		{
			return;
		}
		if (Result.bOk)
		{
			Self->Release(Pawn, true);
		}
		else
		{
			DabdabaGameplay::Notify(Pawn, TEXT("Bank"), LOCTEXT("BailFailedTitle", "Bail"), FText::Format(LOCTEXT("BailFailedBody", "Bail was not paid: {0}"), FText::FromString(Result.Reason)));
		}
	}));
}

void UDabdabaJailSubsystem::Release(APawn* Inmate, bool bBailed)
{
	const FInmate* Entry = FindInmate(Inmate);
	if (!Entry)
	{
		return;
	}
	if (!bBailed && !Entry->CharacterId.IsEmpty())
	{
		// Time served closes the record; without this the sentence would start again at the next login.
		DabdabaGameplay::CallServerRpc(this, TEXT("srv_jail_release"), DabdabaGameplay::CharacterPayload(Entry->CharacterId), FDabdabaRpcComplete::CreateLambda([](const FDabdabaRpcResult& Result)
		{
			UE_CLOG(!Result.bOk, LogDabdabaLaw, Warning, TEXT("srv_jail_release failed: %s"), *Result.Reason);
		}));
	}
	Inmates.RemoveAll([Inmate](const FInmate& Other) { return Other.Pawn.Get() == Inmate; });
	if (UDabdabaArrestComponent* Arrest = UDabdabaArrestComponent::Get(Inmate))
	{
		Arrest->AuthoritySetJailRelease(0);
	}
	MovePawnTo(Inmate, EDabdabaJailPointKind::Release);
	OnInmateReleased.Broadcast(Inmate);
	DabdabaGameplay::Notify(Inmate, TEXT("Police"), LOCTEXT("ReleasedTitle", "Released"),
		bBailed ? LOCTEXT("ReleasedBail", "Bail paid. You are free to go.") : LOCTEXT("ReleasedTime", "You have served your time."));
}

void UDabdabaJailSubsystem::TickSentences()
{
	const double Now = static_cast<double>(DabdabaGameplay::NowUnix(this));
	TArray<APawn*> Done;
	for (int32 Index = Inmates.Num() - 1; Index >= 0; --Index)
	{
		const FInmate& Inmate = Inmates[Index];
		if (!Inmate.Pawn.IsValid())
		{
			// Disconnected: the backend's record keeps the sentence; it resumes through StartSentence on rejoin.
			Inmates.RemoveAt(Index);
			continue;
		}
		if (dabdaba::rules::JailSecondsRemaining(static_cast<double>(Inmate.StartUnix), Inmate.JailMinutes, Now, Inmate.SkippedMinutes) <= 0.0)
		{
			Done.Add(Inmate.Pawn.Get());
		}
	}
	for (APawn* Pawn : Done)
	{
		Release(Pawn, false);
	}
}

#if DABDABA_WITH_DEBUG_COMMANDS
static FAutoConsoleCommandWithWorldAndArgs GDabdabaJailReleaseCommand(
	TEXT("Dabdaba.Law.ReleaseAll"),
	TEXT("Releases every inmate (server)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		UDabdabaJailSubsystem* Jail = World ? World->GetSubsystem<UDabdabaJailSubsystem>() : nullptr;
		if (!Jail)
		{
			return;
		}
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			if (APawn* Pawn = It->Get() ? It->Get()->GetPawn() : nullptr; Pawn && Jail->IsJailed(Pawn))
			{
				Jail->Release(Pawn, false);
			}
		}
	}));
#endif

#undef LOCTEXT_NAMESPACE
