// Copyright [Working title]. All rights reserved.

#include "History/BharatHistorySubsystem.h"

#include "Backend/BharatBackendSubsystem.h"
#include "Backend/BharatBackendTypes.h"
#include "Core/BharatContentSubsystem.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "History/BharatHeritageSite.h"
#include "History/BharatHistoryGameMode.h"
#include "History/BharatHistoryMissionDefinition.h"
#include "History/BharatHistoryRulesBridge.h"
#include "Net/BharatServerTravelSubsystem.h"
#include "TimerManager.h"
#include "UI/BharatText.h"

#define LOCTEXT_NAMESPACE "BharatHistory"

namespace
{
	const FName HistoryMissionsTable(TEXT("HistoryMissions"));
	const FName HistoryPlacesTable(TEXT("HistoryPlaces"));
	/** A session server takes up to about a minute to deploy. */
	constexpr float SessionPollSeconds = 3.f;
	constexpr int32 MaxSessionPolls = 40;
}

UBharatHistorySubsystem* UBharatHistorySubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UBharatHistorySubsystem>() : nullptr;
}

void UBharatHistorySubsystem::Deinitialize()
{
	Missions.Reset();
	Places.Reset();
	RuleProblems.Reset();
	ActiveMission = nullptr;
	Super::Deinitialize();
}

void UBharatHistorySubsystem::EnsureLoaded() const
{
	if (bLoaded)
	{
		return;
	}
	const UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	const UBharatContentSubsystem* Content = GameInstance ? GameInstance->GetSubsystem<UBharatContentSubsystem>() : nullptr;
	if (!Content)
	{
		// No game instance yet (e.g. editor preview worlds): try again on the next call.
		return;
	}
	bLoaded = true;

	TArray<const FBharatHistoryPlaceRow*> PlaceRows = Content->GetAllRows<FBharatHistoryPlaceRow>(HistoryPlacesTable);
	for (const FBharatHistoryPlaceRow* Row : PlaceRows)
	{
		Places.Add(FName(*Row->Id), *Row);
	}

	UObject* Outer = const_cast<UBharatHistorySubsystem*>(this);
	for (const FBharatHistoryMissionRow* Row : Content->GetAllRows<FBharatHistoryMissionRow>(HistoryMissionsTable))
	{
		UBharatHistoryMissionDefinition* Definition = NewObject<UBharatHistoryMissionDefinition>(Outer);
		TArray<FString> ParseProblems;
		Definition->InitFromRow(*Row, ParseProblems);
		Missions.Add(Definition->MissionId, Definition);
		if (ParseProblems.Num() > 0)
		{
			RuleProblems.FindOrAdd(Definition->MissionId).Append(ParseProblems);
		}
	}

	// An authored asset of primary type HistoryMission replaces the table-built definition with the same id.
	if (UAssetManager* AssetManager = UAssetManager::GetIfInitialized())
	{
		TArray<FPrimaryAssetId> AssetIds;
		AssetManager->GetPrimaryAssetIdList(UBharatHistoryMissionDefinition::PrimaryAssetType, AssetIds);
		for (const FPrimaryAssetId& AssetId : AssetIds)
		{
			const FSoftObjectPath Path = AssetManager->GetPrimaryAssetPath(AssetId);
			if (UBharatHistoryMissionDefinition* Asset = Cast<UBharatHistoryMissionDefinition>(Path.TryLoad()))
			{
				Missions.Add(Asset->MissionId, Asset);
				RuleProblems.Remove(Asset->MissionId);
			}
		}
	}

	for (const TPair<FName, TObjectPtr<UBharatHistoryMissionDefinition>>& Pair : Missions)
	{
		const TArray<FString> Problems = Pair.Value->ValidateAgainstRules(PlaceRows);
		if (Problems.Num() > 0)
		{
			RuleProblems.FindOrAdd(Pair.Key).Append(Problems);
		}
	}
	for (const TPair<FName, TArray<FString>>& Pair : RuleProblems)
	{
		for (const FString& Problem : Pair.Value)
		{
			UE_LOG(LogBharatHistory, Error, TEXT("Mission %s blocked: %s"), *Pair.Key.ToString(), *Problem);
		}
	}
	UE_LOG(LogBharatHistory, Log, TEXT("History: %d places, %d missions (%d blocked by the rules)"), Places.Num(), Missions.Num(), RuleProblems.Num());
}

UBharatHistoryMissionDefinition* UBharatHistorySubsystem::GetMission(FName MissionId) const
{
	EnsureLoaded();
	const TObjectPtr<UBharatHistoryMissionDefinition>* Found = Missions.Find(MissionId);
	return Found ? Found->Get() : nullptr;
}

TArray<UBharatHistoryMissionDefinition*> UBharatHistorySubsystem::GetAllMissions() const
{
	EnsureLoaded();
	TArray<UBharatHistoryMissionDefinition*> Result;
	for (const TPair<FName, TObjectPtr<UBharatHistoryMissionDefinition>>& Pair : Missions)
	{
		Result.Add(Pair.Value.Get());
	}
	return Result;
}

TArray<FName> UBharatHistorySubsystem::GetMissionsAtPlace(FName PlaceId) const
{
	EnsureLoaded();
	TArray<FName> Result;
	for (const TPair<FName, TObjectPtr<UBharatHistoryMissionDefinition>>& Pair : Missions)
	{
		if (Pair.Value->PlaceIds.Contains(PlaceId) && !RuleProblems.Contains(Pair.Key))
		{
			Result.Add(Pair.Key);
		}
	}
	return Result;
}

bool UBharatHistorySubsystem::GetPlace(FName PlaceId, FBharatHistoryPlaceRow& OutPlace) const
{
	EnsureLoaded();
	if (const FBharatHistoryPlaceRow* Found = Places.Find(PlaceId))
	{
		OutPlace = *Found;
		return true;
	}
	return false;
}

TArray<FString> UBharatHistorySubsystem::GetRuleProblems(FName MissionId) const
{
	EnsureLoaded();
	const TArray<FString>* Found = RuleProblems.Find(MissionId);
	return Found ? *Found : TArray<FString>();
}

int32 UBharatHistorySubsystem::ValidateAllMissions() const
{
	bLoaded = false;
	Missions.Reset();
	Places.Reset();
	RuleProblems.Reset();
	EnsureLoaded();
	return RuleProblems.Num();
}

bool UBharatHistorySubsystem::CanStartMission(FName MissionId, FText& OutReason) const
{
	const UBharatHistoryMissionDefinition* Mission = GetMission(MissionId);
	if (!Mission)
	{
		OutReason = LOCTEXT("UnknownMission", "This flashback does not exist.");
		return false;
	}
	if (RuleProblems.Contains(MissionId))
	{
		// Covers High-sensitivity places too: they never pass the rules (CLAUDE.md hard stop).
		OutReason = LOCTEXT("Blocked", "This flashback is not available.");
		return false;
	}
	if (!Mission->bFullyAuthored)
	{
		OutReason = LOCTEXT("ComingLater", "This flashback is still being prepared.");
		return false;
	}
	if (bStartPending)
	{
		OutReason = LOCTEXT("Pending", "A flashback is already starting.");
		return false;
	}
	if (PartyUserIds.Num() + 1 > Mission->MaxPlayers)
	{
		OutReason = FText::Format(LOCTEXT("PartyTooBig", "This flashback takes at most {0} players."), Mission->MaxPlayers);
		return false;
	}
	const ABharatHeritageSite* Site = ActiveSite.Get();
	const APlayerController* Controller = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	if (!Site || Site->MissionId != MissionId || !Pawn || !Site->ContainsLocation(Pawn->GetActorLocation()))
	{
		OutReason = LOCTEXT("NotAtSite", "Go to the site to step into its flashback.");
		return false;
	}
	OutReason = FText::GetEmpty();
	return true;
}

void UBharatHistorySubsystem::StartMission(FName MissionId)
{
	FText Reason;
	if (!CanStartMission(MissionId, Reason))
	{
		OnStartFailed.Broadcast(Reason);
		return;
	}
	const ABharatHeritageSite* Site = ActiveSite.Get();
	const APawn* Pawn = GetWorld()->GetFirstPlayerController()->GetPawn();
	const FTransform ReturnTransform = Pawn->GetActorTransform();
	const FBharatHistoryReturnSpot Spot = FBharatHistoryReturnSpot::FromTransform(Site->CityServerId, ReturnTransform);

	UBharatBackendSubsystem* Backend = GetWorld()->GetGameInstance() ? GetWorld()->GetGameInstance()->GetSubsystem<UBharatBackendSubsystem>() : nullptr;
	if (!Backend)
	{
		OnStartFailed.Broadcast(LOCTEXT("NoBackend", "Not connected."));
		return;
	}

	TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetStringField(TEXT("mission_id"), MissionId.ToString());
	TArray<TSharedPtr<FJsonValue>> Party;
	for (const FString& UserId : PartyUserIds)
	{
		Party.Add(MakeShared<FJsonValueString>(UserId));
	}
	Payload->SetArrayField(TEXT("party_user_ids"), Party);
	Payload->SetObjectField(TEXT("return"), Spot.ToJson());

	bStartPending = true;
	PollsLeft = MaxSessionPolls;
	Backend->CallRpc(TEXT("history_start_session"), Payload, FBharatRpcComplete::CreateWeakLambda(this, [this, ReturnTransform](const FBharatRpcResult& Result)
	{
		HandleSessionGrant(Result, ReturnTransform);
	}));
}

void UBharatHistorySubsystem::JoinSession(const FString& SessionId)
{
	const APlayerController* Controller = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	if (bStartPending || SessionId.IsEmpty() || !Pawn)
	{
		OnStartFailed.Broadcast(LOCTEXT("CannotJoin", "You cannot join the flashback right now."));
		return;
	}
	bStartPending = true;
	PollsLeft = MaxSessionPolls;
	PollSession(SessionId, Pawn->GetActorTransform());
}

void UBharatHistorySubsystem::FailStart(const FText& Reason)
{
	bStartPending = false;
	OnStartFailed.Broadcast(Reason);
}

void UBharatHistorySubsystem::PollSession(FString SessionId, FTransform ReturnTransform)
{
	UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	UBharatBackendSubsystem* Backend = GameInstance ? GameInstance->GetSubsystem<UBharatBackendSubsystem>() : nullptr;
	if (!Backend)
	{
		FailStart(LOCTEXT("NoBackend", "Not connected."));
		return;
	}
	TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetStringField(TEXT("session_id"), SessionId);
	Backend->CallRpc(TEXT("history_session_status"), Payload, FBharatRpcComplete::CreateWeakLambda(this, [this, ReturnTransform](const FBharatRpcResult& Result)
	{
		HandleSessionGrant(Result, ReturnTransform);
	}));
}

void UBharatHistorySubsystem::HandleSessionGrant(const FBharatRpcResult& Result, FTransform ReturnTransform)
{
	FBharatHistorySessionGrant Grant;
	if (!Result.bOk || !FBharatHistorySessionGrant::FromJson(Result.Payload, Grant))
	{
		UE_LOG(LogBharatHistory, Warning, TEXT("History session request failed: %s"), *Result.Reason);
		FailStart(Result.bOk ? LOCTEXT("StartFailed", "The flashback could not start. Try again in a moment.") : BharatText::Reason(Result.Reason));
		return;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	if (!Grant.IsReady())
	{
		if (--PollsLeft <= 0)
		{
			FailStart(LOCTEXT("StartTimeout", "The flashback took too long to start. Try again in a moment."));
			return;
		}
		const FString SessionId = Grant.SessionId;
		World->GetTimerManager().SetTimer(PollTimer, FTimerDelegate::CreateWeakLambda(this, [this, SessionId, ReturnTransform]()
		{
			PollSession(SessionId, ReturnTransform);
		}), SessionPollSeconds, false);
		return;
	}
	UGameInstance* GameInstance = World->GetGameInstance();
	UBharatServerTravelSubsystem* Travel = GameInstance ? GameInstance->GetSubsystem<UBharatServerTravelSubsystem>() : nullptr;
	if (!Travel)
	{
		FailStart(LOCTEXT("NoTravel", "The flashback could not start."));
		return;
	}
	bStartPending = false;
	UE_LOG(LogBharatHistory, Log, TEXT("Travelling to history session %s"), *Grant.SessionId);
	Travel->TravelToSession(Grant.Host, Grant.Port, Grant.Ticket, ReturnTransform);
}

void UBharatHistorySubsystem::SetActiveHeritageSite(ABharatHeritageSite* Site)
{
	ActiveSite = Site;
	if (Site && Site->OffersMission())
	{
		const TArray<FName> Available = GetMissionsAtPlace(Site->PlaceId);
		if (Available.Contains(Site->MissionId))
		{
			OnMissionOffered.Broadcast(Site->MissionId, Site->PlaceId);
		}
	}
}

void UBharatHistorySubsystem::ClearActiveHeritageSite(ABharatHeritageSite* Site)
{
	if (ActiveSite.Get() == Site)
	{
		ActiveSite.Reset();
	}
}

void UBharatHistorySubsystem::RefreshProgress()
{
	UBharatBackendSubsystem* Backend = GetWorld() && GetWorld()->GetGameInstance() ? GetWorld()->GetGameInstance()->GetSubsystem<UBharatBackendSubsystem>() : nullptr;
	if (!Backend)
	{
		return;
	}
	Backend->CallRpc(TEXT("history_progress"), MakeShared<FJsonObject>(), FBharatRpcComplete::CreateWeakLambda(this, [this](const FBharatRpcResult& Result)
	{
		HandleProgress(Result);
	}));
}

void UBharatHistorySubsystem::HandleProgress(const FBharatRpcResult& Result)
{
	if (!Result.bOk || !Result.Payload.IsValid())
	{
		return;
	}
	// Each list holds objects: {badge_id, ...}, {mission_id, ...}, {place_id, knowledge, licensed}.
	const auto ReadNames = [&Result](const TCHAR* Field, const TCHAR* IdField, bool bLicensedOnly)
	{
		TArray<FName> Names;
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (Result.Payload->TryGetArrayField(Field, Values))
		{
			for (const TSharedPtr<FJsonValue>& Value : *Values)
			{
				const TSharedPtr<FJsonObject>* Object = nullptr;
				FString Text;
				if (!Value.IsValid() || !Value->TryGetObject(Object) || !(*Object)->TryGetStringField(IdField, Text) || Text.IsEmpty())
				{
					continue;
				}
				bool bLicensed = false;
				(*Object)->TryGetBoolField(TEXT("licensed"), bLicensed);
				if (!bLicensedOnly || bLicensed)
				{
					Names.AddUnique(FName(*Text));
				}
			}
		}
		return Names;
	};
	Badges = ReadNames(TEXT("badges"), TEXT("badge_id"), false);
	CompletedMissions = ReadNames(TEXT("completed_missions"), TEXT("mission_id"), false);
	GuideLicencePlaces = ReadNames(TEXT("guide_licences"), TEXT("place_id"), true);
	OnProgressUpdated.Broadcast();
}

bool UBharatHistorySubsystem::HasGuideLicence(FName PlaceId) const
{
	return GuideLicencePlaces.Contains(PlaceId);
}

bool UBharatHistorySubsystem::CanWorkAsGuide(FName PlaceId, FText& OutReason) const
{
	if (!HasGuideLicence(PlaceId))
	{
		OutReason = LOCTEXT("NoLicence", "Complete this site's flashback and pass its quiz to guide here.");
		return false;
	}
	const ABharatHeritageSite* Site = ActiveSite.Get();
	if (!Site || Site->PlaceId != PlaceId)
	{
		OutReason = LOCTEXT("GuideAtSite", "Guiding starts at the site.");
		return false;
	}
	OutReason = FText::GetEmpty();
	return true;
}

void UBharatHistorySubsystem::NotifyMissionCompleted(const FBharatHistoryCompletion& Completion)
{
	if (!CompletedMissions.Contains(Completion.MissionId))
	{
		CompletedMissions.Add(Completion.MissionId);
	}
	OnMissionCompleted.Broadcast(Completion);
}

void UBharatHistorySubsystem::SetActiveMission(UBharatHistoryMissionDefinition* Definition)
{
	ActiveMission = Definition;
}

bool UBharatHistorySubsystem::IsDamageAllowed(const AActor* Instigator, const AActor* Target) const
{
	namespace R = bharat::rules::history;
	const R::EActorRole TargetRole = BharatHistoryBridge::RoleOf(Target);
	if (R::IsAlwaysProtected(TargetRole))
	{
		return false;
	}
	if (BharatHistoryBridge::RoleOf(Instigator) == R::EActorRole::SacredFigure)
	{
		return false;
	}
	if (!ActiveMission)
	{
		// Live city: the Law system decides everything else (safe zones, new-player protection).
		return true;
	}
	return R::CanDamage(BharatHistoryBridge::ToRules(ActiveMission->MissionType), BharatHistoryBridge::RoleOf(Instigator), TargetRole);
}

void UBharatHistorySubsystem::ReportEnemyDefeated(AActor* Enemy)
{
	// Only the session server has a history game mode; in the city there is nothing to report to.
	if (ABharatHistoryGameMode* GameMode = GetWorld() ? GetWorld()->GetAuthGameMode<ABharatHistoryGameMode>() : nullptr)
	{
		GameMode->HandleEnemyDefeated(Enemy);
	}
}

#if BHARAT_WITH_DEBUG_COMMANDS
static FAutoConsoleCommandWithWorldAndArgs GBharatHistoryListCommand(
	TEXT("Bharat.History.List"),
	TEXT("Bharat.History.List: lists every history mission and whether the rules allow it."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		if (const UBharatHistorySubsystem* History = UBharatHistorySubsystem::Get(World))
		{
			for (const UBharatHistoryMissionDefinition* Mission : History->GetAllMissions())
			{
				const TArray<FString> Problems = History->GetRuleProblems(Mission->MissionId);
				UE_LOG(LogBharatHistory, Display, TEXT("%s (%s): %s"), *Mission->MissionId.ToString(), *FString::JoinBy(Mission->PlaceIds, TEXT(","), [](const FName& Id) { return Id.ToString(); }),
					Problems.Num() == 0 ? TEXT("ok") : *Problems[0]);
			}
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GBharatHistoryValidateCommand(
	TEXT("Bharat.History.Validate"),
	TEXT("Bharat.History.Validate: reloads and rechecks every mission against the history rules."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		if (const UBharatHistorySubsystem* History = UBharatHistorySubsystem::Get(World))
		{
			UE_LOG(LogBharatHistory, Display, TEXT("%d mission(s) blocked by the rules"), History->ValidateAllMissions());
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GBharatHistoryStartCommand(
	TEXT("Bharat.History.Start"),
	TEXT("Bharat.History.Start <MissionId>: starts a mission from the heritage site the player stands at."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		UBharatHistorySubsystem* History = UBharatHistorySubsystem::Get(World);
		if (!History || Args.Num() < 1)
		{
			UE_LOG(LogBharatHistory, Display, TEXT("Usage: Bharat.History.Start <MissionId>"));
			return;
		}
		FText Reason;
		if (!History->CanStartMission(FName(*Args[0]), Reason))
		{
			UE_LOG(LogBharatHistory, Display, TEXT("Cannot start: %s"), *Reason.ToString());
			return;
		}
		History->StartMission(FName(*Args[0]));
	}));

static FAutoConsoleCommandWithWorldAndArgs GBharatHistoryProgressCommand(
	TEXT("Bharat.History.Progress"),
	TEXT("Bharat.History.Progress: refreshes and prints badges, completed missions and guide licences."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		if (UBharatHistorySubsystem* History = UBharatHistorySubsystem::Get(World))
		{
			History->RefreshProgress();
			UE_LOG(LogBharatHistory, Display, TEXT("Badges %d, completed %d (refresh requested)"), History->GetBadges().Num(), History->GetCompletedMissions().Num());
		}
	}));
#endif

#undef LOCTEXT_NAMESPACE
