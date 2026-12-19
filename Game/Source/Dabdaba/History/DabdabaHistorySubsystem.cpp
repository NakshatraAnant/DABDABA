// Copyright DABDABA. All rights reserved.

#include "History/DabdabaHistorySubsystem.h"

#include "Backend/DabdabaBackendSubsystem.h"
#include "Backend/DabdabaBackendTypes.h"
#include "Core/DabdabaContentSubsystem.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "History/DabdabaHeritageSite.h"
#include "History/DabdabaHistoryGameMode.h"
#include "History/DabdabaHistoryGameState.h"
#include "History/DabdabaHistoryMissionDefinition.h"
#include "History/DabdabaHistoryRulesBridge.h"
#include "Story/DabdabaStoryComponent.h"
#include "Story/DabdabaStoryDirector.h"
#include "UI/DabdabaClientSettings.h"
#include "Net/DabdabaServerTravelSubsystem.h"
#include "TimerManager.h"
#include "UI/DabdabaText.h"

#define LOCTEXT_NAMESPACE "DabdabaHistory"

namespace
{
	const FName HistoryMissionsTable(TEXT("HistoryMissions"));
	const FName HistoryPlacesTable(TEXT("HistoryPlaces"));
	/** A session server takes up to about a minute to deploy. */
	constexpr float SessionPollSeconds = 3.f;
	constexpr int32 MaxSessionPolls = 40;
}

UDabdabaHistorySubsystem* UDabdabaHistorySubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UDabdabaHistorySubsystem>() : nullptr;
}

void UDabdabaHistorySubsystem::Deinitialize()
{
	Missions.Reset();
	Places.Reset();
	RuleProblems.Reset();
	ActiveMission = nullptr;
	Super::Deinitialize();
}

void UDabdabaHistorySubsystem::EnsureLoaded() const
{
	if (bLoaded)
	{
		return;
	}
	const UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	const UDabdabaContentSubsystem* Content = GameInstance ? GameInstance->GetSubsystem<UDabdabaContentSubsystem>() : nullptr;
	if (!Content)
	{
		// No game instance yet (e.g. editor preview worlds): try again on the next call.
		return;
	}
	bLoaded = true;

	TArray<const FDabdabaHistoryPlaceRow*> PlaceRows = Content->GetAllRows<FDabdabaHistoryPlaceRow>(HistoryPlacesTable);
	for (const FDabdabaHistoryPlaceRow* Row : PlaceRows)
	{
		Places.Add(FName(*Row->Id), *Row);
	}

	UObject* Outer = const_cast<UDabdabaHistorySubsystem*>(this);
	for (const FDabdabaHistoryMissionRow* Row : Content->GetAllRows<FDabdabaHistoryMissionRow>(HistoryMissionsTable))
	{
		UDabdabaHistoryMissionDefinition* Definition = NewObject<UDabdabaHistoryMissionDefinition>(Outer);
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
		AssetManager->GetPrimaryAssetIdList(UDabdabaHistoryMissionDefinition::PrimaryAssetType, AssetIds);
		for (const FPrimaryAssetId& AssetId : AssetIds)
		{
			const FSoftObjectPath Path = AssetManager->GetPrimaryAssetPath(AssetId);
			if (UDabdabaHistoryMissionDefinition* Asset = Cast<UDabdabaHistoryMissionDefinition>(Path.TryLoad()))
			{
				Missions.Add(Asset->MissionId, Asset);
				RuleProblems.Remove(Asset->MissionId);
			}
		}
	}

	for (const TPair<FName, TObjectPtr<UDabdabaHistoryMissionDefinition>>& Pair : Missions)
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
			UE_LOG(LogDabdabaHistory, Error, TEXT("Mission %s blocked: %s"), *Pair.Key.ToString(), *Problem);
		}
	}
	UE_LOG(LogDabdabaHistory, Log, TEXT("History: %d places, %d missions (%d blocked by the rules)"), Places.Num(), Missions.Num(), RuleProblems.Num());
}

UDabdabaHistoryMissionDefinition* UDabdabaHistorySubsystem::GetMission(FName MissionId) const
{
	EnsureLoaded();
	const TObjectPtr<UDabdabaHistoryMissionDefinition>* Found = Missions.Find(MissionId);
	return Found ? Found->Get() : nullptr;
}

TArray<UDabdabaHistoryMissionDefinition*> UDabdabaHistorySubsystem::GetAllMissions() const
{
	EnsureLoaded();
	TArray<UDabdabaHistoryMissionDefinition*> Result;
	for (const TPair<FName, TObjectPtr<UDabdabaHistoryMissionDefinition>>& Pair : Missions)
	{
		Result.Add(Pair.Value.Get());
	}
	return Result;
}

TArray<FName> UDabdabaHistorySubsystem::GetMissionsAtPlace(FName PlaceId) const
{
	EnsureLoaded();
	TArray<FName> Result;
	for (const TPair<FName, TObjectPtr<UDabdabaHistoryMissionDefinition>>& Pair : Missions)
	{
		if (Pair.Value->PlaceIds.Contains(PlaceId) && !RuleProblems.Contains(Pair.Key))
		{
			Result.Add(Pair.Key);
		}
	}
	return Result;
}

bool UDabdabaHistorySubsystem::GetPlace(FName PlaceId, FDabdabaHistoryPlaceRow& OutPlace) const
{
	EnsureLoaded();
	if (const FDabdabaHistoryPlaceRow* Found = Places.Find(PlaceId))
	{
		OutPlace = *Found;
		return true;
	}
	return false;
}

TArray<FString> UDabdabaHistorySubsystem::GetRuleProblems(FName MissionId) const
{
	EnsureLoaded();
	const TArray<FString>* Found = RuleProblems.Find(MissionId);
	return Found ? *Found : TArray<FString>();
}

int32 UDabdabaHistorySubsystem::ValidateAllMissions() const
{
	bLoaded = false;
	Missions.Reset();
	Places.Reset();
	RuleProblems.Reset();
	EnsureLoaded();
	return RuleProblems.Num();
}

bool UDabdabaHistorySubsystem::CanStartMission(FName MissionId, FText& OutReason) const
{
	const UDabdabaHistoryMissionDefinition* Mission = GetMission(MissionId);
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
	const ADabdabaHeritageSite* Site = ActiveSite.Get();
	const APlayerController* Controller = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	if (!Pawn || (!IsOpenChapter(MissionId) && (!Site || Site->MissionId != MissionId || !Site->ContainsLocation(Pawn->GetActorLocation()))))
	{
		OutReason = LOCTEXT("NotAtSite", "Go to the site to step into its flashback.");
		return false;
	}
	OutReason = FText::GetEmpty();
	return true;
}

bool UDabdabaHistorySubsystem::IsOpenChapter(FName MissionId) const
{
	const UDabdabaStoryComponent* Story = GetWorld() ? UDabdabaStoryComponent::Get(GetWorld()->GetFirstPlayerController()) : nullptr;
	const UDabdabaStoryDirector* Director = UDabdabaStoryDirector::Get(GetWorld());
	const UDabdabaStoryMissionDefinition* Chapter = Story && Director ? Director->GetMission(Story->GetView().OpenChapter) : nullptr;
	return Chapter && Chapter->HistoryMission == MissionId;
}

void UDabdabaHistorySubsystem::StartMission(FName MissionId)
{
	FText Reason;
	if (!CanStartMission(MissionId, Reason))
	{
		OnStartFailed.Broadcast(Reason);
		return;
	}
	const ADabdabaHeritageSite* Site = ActiveSite.Get();
	const APawn* Pawn = GetWorld()->GetFirstPlayerController()->GetPawn();
	const FTransform ReturnTransform = Pawn->GetActorTransform();
	const UDabdabaClientSettings* Settings = GetWorld()->GetGameInstance() ? GetWorld()->GetGameInstance()->GetSubsystem<UDabdabaClientSettings>() : nullptr;
	const FString CityServerId = Site ? Site->CityServerId : Settings ? Settings->GetPrefs().LastServerId : FString();
	const FDabdabaHistoryReturnSpot Spot = FDabdabaHistoryReturnSpot::FromTransform(CityServerId.IsEmpty() ? FString(TEXT("local")) : CityServerId, ReturnTransform);

	UDabdabaBackendSubsystem* Backend = GetWorld()->GetGameInstance() ? GetWorld()->GetGameInstance()->GetSubsystem<UDabdabaBackendSubsystem>() : nullptr;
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
	Backend->CallRpc(TEXT("history_start_session"), Payload, FDabdabaRpcComplete::CreateWeakLambda(this, [this, ReturnTransform](const FDabdabaRpcResult& Result)
	{
		HandleSessionGrant(Result, ReturnTransform);
	}));
}

void UDabdabaHistorySubsystem::JoinSession(const FString& SessionId)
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

void UDabdabaHistorySubsystem::FailStart(const FText& Reason)
{
	bStartPending = false;
	OnStartFailed.Broadcast(Reason);
}

void UDabdabaHistorySubsystem::PollSession(FString SessionId, FTransform ReturnTransform)
{
	UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	UDabdabaBackendSubsystem* Backend = GameInstance ? GameInstance->GetSubsystem<UDabdabaBackendSubsystem>() : nullptr;
	if (!Backend)
	{
		FailStart(LOCTEXT("NoBackend", "Not connected."));
		return;
	}
	TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetStringField(TEXT("session_id"), SessionId);
	Backend->CallRpc(TEXT("history_session_status"), Payload, FDabdabaRpcComplete::CreateWeakLambda(this, [this, ReturnTransform](const FDabdabaRpcResult& Result)
	{
		HandleSessionGrant(Result, ReturnTransform);
	}));
}

void UDabdabaHistorySubsystem::HandleSessionGrant(const FDabdabaRpcResult& Result, FTransform ReturnTransform)
{
	FDabdabaHistorySessionGrant Grant;
	if (!Result.bOk || !FDabdabaHistorySessionGrant::FromJson(Result.Payload, Grant))
	{
		UE_LOG(LogDabdabaHistory, Warning, TEXT("History session request failed: %s"), *Result.Reason);
		FailStart(Result.bOk ? LOCTEXT("StartFailed", "The flashback could not start. Try again in a moment.") : DabdabaText::Reason(Result.Reason));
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
	UDabdabaServerTravelSubsystem* Travel = GameInstance ? GameInstance->GetSubsystem<UDabdabaServerTravelSubsystem>() : nullptr;
	if (!Travel)
	{
		FailStart(LOCTEXT("NoTravel", "The flashback could not start."));
		return;
	}
	bStartPending = false;
	UE_LOG(LogDabdabaHistory, Log, TEXT("Travelling to history session %s"), *Grant.SessionId);
	Travel->TravelToSession(Grant.Host, Grant.Port, Grant.Ticket, ReturnTransform);
}

void UDabdabaHistorySubsystem::SetActiveHeritageSite(ADabdabaHeritageSite* Site)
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

void UDabdabaHistorySubsystem::ClearActiveHeritageSite(ADabdabaHeritageSite* Site)
{
	if (ActiveSite.Get() == Site)
	{
		ActiveSite.Reset();
	}
}

void UDabdabaHistorySubsystem::RefreshProgress()
{
	UDabdabaBackendSubsystem* Backend = GetWorld() && GetWorld()->GetGameInstance() ? GetWorld()->GetGameInstance()->GetSubsystem<UDabdabaBackendSubsystem>() : nullptr;
	if (!Backend)
	{
		return;
	}
	Backend->CallRpc(TEXT("history_progress"), MakeShared<FJsonObject>(), FDabdabaRpcComplete::CreateWeakLambda(this, [this](const FDabdabaRpcResult& Result)
	{
		HandleProgress(Result);
	}));
}

void UDabdabaHistorySubsystem::HandleProgress(const FDabdabaRpcResult& Result)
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

bool UDabdabaHistorySubsystem::HasGuideLicence(FName PlaceId) const
{
	return GuideLicencePlaces.Contains(PlaceId);
}

bool UDabdabaHistorySubsystem::CanWorkAsGuide(FName PlaceId, FText& OutReason) const
{
	if (!HasGuideLicence(PlaceId))
	{
		OutReason = LOCTEXT("NoLicence", "Complete this site's flashback and pass its quiz to guide here.");
		return false;
	}
	const ADabdabaHeritageSite* Site = ActiveSite.Get();
	if (!Site || Site->PlaceId != PlaceId)
	{
		OutReason = LOCTEXT("GuideAtSite", "Guiding starts at the site.");
		return false;
	}
	OutReason = FText::GetEmpty();
	return true;
}

void UDabdabaHistorySubsystem::NotifyMissionCompleted(const FDabdabaHistoryCompletion& Completion)
{
	if (!CompletedMissions.Contains(Completion.MissionId))
	{
		CompletedMissions.Add(Completion.MissionId);
	}
	OnMissionCompleted.Broadcast(Completion);
}

void UDabdabaHistorySubsystem::SetActiveMission(UDabdabaHistoryMissionDefinition* Definition)
{
	ActiveMission = Definition;
}

bool UDabdabaHistorySubsystem::IsDamageAllowed(const AActor* Instigator, const AActor* Target) const
{
	namespace R = dabdaba::rules::history;
	const R::EActorRole TargetRole = DabdabaHistoryBridge::RoleOf(Target);
	if (R::IsAlwaysProtected(TargetRole))
	{
		return false;
	}
	if (DabdabaHistoryBridge::RoleOf(Instigator) == R::EActorRole::SacredFigure)
	{
		return false;
	}
	if (!ActiveMission)
	{
		// Live city: the Law system decides everything else (safe zones, new-player protection).
		return true;
	}
	const ADabdabaHistoryGameState* State = GetWorld() ? GetWorld()->GetGameState<ADabdabaHistoryGameState>() : nullptr;
	if (State && State->IsUnarmed())
	{
		// The battle is over, or has not begun: what follows is only watched.
		return false;
	}
	return R::CanDamage(DabdabaHistoryBridge::ToRules(ActiveMission->MissionType), DabdabaHistoryBridge::RoleOf(Instigator), TargetRole);
}

void UDabdabaHistorySubsystem::ReportEnemyDefeated(AActor* Enemy)
{
	// Only the session server has a history game mode; in the city there is nothing to report to.
	if (ADabdabaHistoryGameMode* GameMode = GetWorld() ? GetWorld()->GetAuthGameMode<ADabdabaHistoryGameMode>() : nullptr)
	{
		GameMode->HandleEnemyDefeated(Enemy);
	}
}

#if DABDABA_WITH_DEBUG_COMMANDS
static FAutoConsoleCommandWithWorldAndArgs GDabdabaHistoryListCommand(
	TEXT("Dabdaba.History.List"),
	TEXT("Dabdaba.History.List: lists every history mission and whether the rules allow it."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		if (const UDabdabaHistorySubsystem* History = UDabdabaHistorySubsystem::Get(World))
		{
			for (const UDabdabaHistoryMissionDefinition* Mission : History->GetAllMissions())
			{
				const TArray<FString> Problems = History->GetRuleProblems(Mission->MissionId);
				UE_LOG(LogDabdabaHistory, Display, TEXT("%s (%s): %s"), *Mission->MissionId.ToString(), *FString::JoinBy(Mission->PlaceIds, TEXT(","), [](const FName& Id) { return Id.ToString(); }),
					Problems.Num() == 0 ? TEXT("ok") : *Problems[0]);
			}
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GDabdabaHistoryValidateCommand(
	TEXT("Dabdaba.History.Validate"),
	TEXT("Dabdaba.History.Validate: reloads and rechecks every mission against the history rules."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		if (const UDabdabaHistorySubsystem* History = UDabdabaHistorySubsystem::Get(World))
		{
			UE_LOG(LogDabdabaHistory, Display, TEXT("%d mission(s) blocked by the rules"), History->ValidateAllMissions());
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GDabdabaHistoryStartCommand(
	TEXT("Dabdaba.History.Start"),
	TEXT("Dabdaba.History.Start <MissionId>: starts a mission from the heritage site the player stands at."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		UDabdabaHistorySubsystem* History = UDabdabaHistorySubsystem::Get(World);
		if (!History || Args.Num() < 1)
		{
			UE_LOG(LogDabdabaHistory, Display, TEXT("Usage: Dabdaba.History.Start <MissionId>"));
			return;
		}
		FText Reason;
		if (!History->CanStartMission(FName(*Args[0]), Reason))
		{
			UE_LOG(LogDabdabaHistory, Display, TEXT("Cannot start: %s"), *Reason.ToString());
			return;
		}
		History->StartMission(FName(*Args[0]));
	}));

static FAutoConsoleCommandWithWorldAndArgs GDabdabaHistoryProgressCommand(
	TEXT("Dabdaba.History.Progress"),
	TEXT("Dabdaba.History.Progress: refreshes and prints badges, completed missions and guide licences."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		if (UDabdabaHistorySubsystem* History = UDabdabaHistorySubsystem::Get(World))
		{
			History->RefreshProgress();
			UE_LOG(LogDabdabaHistory, Display, TEXT("Badges %d, completed %d (refresh requested)"), History->GetBadges().Num(), History->GetCompletedMissions().Num());
		}
	}));
#endif

#undef LOCTEXT_NAMESPACE
