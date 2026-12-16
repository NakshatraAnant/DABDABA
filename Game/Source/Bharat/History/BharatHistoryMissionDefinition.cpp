// Copyright [Working title]. All rights reserved.

#include "History/BharatHistoryMissionDefinition.h"

#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "History/BharatHistoryRulesBridge.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

const FPrimaryAssetType UBharatHistoryMissionDefinition::PrimaryAssetType(TEXT("HistoryMission"));

namespace
{
	/** Parses a "<Field>Json" column (CONTRACTS section 2: lists of objects arrive as JSON strings). */
	bool ParseArray(const FString& Text, const TCHAR* Column, TArray<TSharedPtr<FJsonValue>>& Out, TArray<FString>& Problems)
	{
		Out.Reset();
		if (Text.IsEmpty())
		{
			return true;
		}
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
		if (!FJsonSerializer::Deserialize(Reader, Out))
		{
			Problems.Add(FString::Printf(TEXT("%s is not a JSON array"), Column));
			return false;
		}
		return true;
	}

	FString Str(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field)
	{
		FString Value;
		Object->TryGetStringField(Field, Value);
		return Value;
	}

	FText Txt(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field)
	{
		// Data text is shown as is; translation goes through String Tables (DECISIONS.md D-012), keyed by mission and field.
		return FText::FromString(Str(Object, Field));
	}

	bool Bool(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field, bool bDefault = false)
	{
		bool Value = bDefault;
		Object->TryGetBoolField(Field, Value);
		return Value;
	}

	double Num(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field, double Default = 0.0)
	{
		double Value = Default;
		Object->TryGetNumberField(Field, Value);
		return Value;
	}

	TArray<FName> Names(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field)
	{
		TArray<FName> Result;
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (Object->TryGetArrayField(Field, Values))
		{
			for (const TSharedPtr<FJsonValue>& Value : *Values)
			{
				FString Text;
				if (Value.IsValid() && Value->TryGetString(Text))
				{
					Result.Add(FName(*Text));
				}
			}
		}
		return Result;
	}

	TArray<FString> Strings(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field)
	{
		TArray<FString> Result;
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (Object->TryGetArrayField(Field, Values))
		{
			for (const TSharedPtr<FJsonValue>& Value : *Values)
			{
				FString Text;
				if (Value.IsValid() && Value->TryGetString(Text))
				{
					Result.Add(Text);
				}
			}
		}
		return Result;
	}

	TSharedPtr<FJsonObject> AsObject(const TSharedPtr<FJsonValue>& Value)
	{
		return Value.IsValid() && Value->Type == EJson::Object ? Value->AsObject() : nullptr;
	}
}

FPrimaryAssetId UBharatHistoryMissionDefinition::GetPrimaryAssetId() const
{
	return FPrimaryAssetId(PrimaryAssetType, MissionId.IsNone() ? GetFName() : MissionId);
}

bool UBharatHistoryMissionDefinition::InitFromRow(const FBharatHistoryMissionRow& Row, TArray<FString>& OutProblems)
{
	const int32 ProblemsBefore = OutProblems.Num();
	MissionId = FName(*Row.Id);
	DisplayName = FText::FromString(Row.DisplayName);
	Summary = FText::FromString(Row.Summary);
	PlaceIds.Reset();
	for (const FString& PlaceId : Row.PlaceIds)
	{
		PlaceIds.Add(FName(*PlaceId));
	}
	Era = Row.Era;
	Year = Row.Year;
	DateLabel = FText::FromString(Row.DateLabel);
	if (!BharatHistoryParse::MissionType(Row.MissionType, MissionType))
	{
		OutProblems.Add(FString::Printf(TEXT("unknown mission type '%s'"), *Row.MissionType));
	}
	bFlagship = Row.bFlagship;
	bFullyAuthored = Row.Status == TEXT("full");
	MaxPlayers = Row.MaxPlayers;
	DurationMinutesMin = Row.DurationMinutesMin;
	DurationMinutesMax = Row.DurationMinutesMax;
	Level = TSoftObjectPtr<UWorld>(FSoftObjectPath(Row.Level));
	EndingLevel = Row.EndingLevel.IsEmpty() ? TSoftObjectPtr<UWorld>() : TSoftObjectPtr<UWorld>(FSoftObjectPath(Row.EndingLevel));

	TArray<TSharedPtr<FJsonValue>> Values;

	Sides.Reset();
	if (ParseArray(Row.SidesJson, TEXT("SidesJson"), Values, OutProblems))
	{
		for (const TSharedPtr<FJsonValue>& Value : Values)
		{
			const TSharedPtr<FJsonObject> Object = AsObject(Value);
			if (!Object)
			{
				continue;
			}
			FBharatHistorySide Side;
			Side.Id = FName(*Str(Object, TEXT("id")));
			Side.Name = Txt(Object, TEXT("name"));
			if (!BharatHistoryParse::SideKind(Str(Object, TEXT("kind")), Side.Kind))
			{
				OutProblems.Add(FString::Printf(TEXT("side %s: unknown kind"), *Side.Id.ToString()));
			}
			Side.bPlayable = Bool(Object, TEXT("playable"));
			Side.Motive = Txt(Object, TEXT("motive"));
			const TArray<TSharedPtr<FJsonValue>>* Commanders = nullptr;
			if (Object->TryGetArrayField(TEXT("commanders"), Commanders))
			{
				for (const TSharedPtr<FJsonValue>& CommanderValue : *Commanders)
				{
					if (const TSharedPtr<FJsonObject> CommanderObject = AsObject(CommanderValue))
					{
						FBharatHistoryCommander Commander;
						Commander.Name = Str(CommanderObject, TEXT("name"));
						Commander.Role = Str(CommanderObject, TEXT("role"));
						Commander.bAttested = Bool(CommanderObject, TEXT("attested"), true);
						Side.Commanders.Add(Commander);
					}
				}
			}
			Sides.Add(Side);
		}
	}

	Characters.Reset();
	if (ParseArray(Row.CharactersJson, TEXT("CharactersJson"), Values, OutProblems))
	{
		for (const TSharedPtr<FJsonValue>& Value : Values)
		{
			if (const TSharedPtr<FJsonObject> Object = AsObject(Value))
			{
				FBharatHistoryCharacter Character;
				Character.Id = FName(*Str(Object, TEXT("id")));
				Character.Name = Txt(Object, TEXT("name"));
				if (!BharatHistoryParse::CharacterKind(Str(Object, TEXT("kind")), Character.Kind) || !BharatHistoryParse::Depiction(Str(Object, TEXT("depiction")), Character.Depiction))
				{
					OutProblems.Add(FString::Printf(TEXT("character %s: unknown kind or depiction"), *Character.Id.ToString()));
				}
				Character.bPlayable = Bool(Object, TEXT("playable"));
				Character.bCombatant = Bool(Object, TEXT("combatant"));
				Characters.Add(Character);
			}
		}
	}

	Objectives.Reset();
	if (ParseArray(Row.ObjectivesJson, TEXT("ObjectivesJson"), Values, OutProblems))
	{
		for (const TSharedPtr<FJsonValue>& Value : Values)
		{
			if (const TSharedPtr<FJsonObject> Object = AsObject(Value))
			{
				FBharatHistoryObjective Objective;
				Objective.Id = FName(*Str(Object, TEXT("id")));
				if (!BharatHistoryParse::ObjectiveKind(Str(Object, TEXT("kind")), Objective.Kind) || !BharatHistoryParse::TargetKind(Str(Object, TEXT("target_kind")), Objective.TargetKind))
				{
					OutProblems.Add(FString::Printf(TEXT("objective %s: unknown kind or target kind"), *Objective.Id.ToString()));
				}
				Objective.Title = Txt(Object, TEXT("title"));
				Objective.TitleHindi = Txt(Object, TEXT("title_hi"));
				Objective.Target = FName(*Str(Object, TEXT("target")));
				Objective.Count = FMath::Max(1, static_cast<int32>(Num(Object, TEXT("count"), 1.0)));
				Objective.DurationSeconds = static_cast<float>(Num(Object, TEXT("duration_s")));
				Objective.ScheduleSlotSeconds = static_cast<float>(Num(Object, TEXT("schedule_slot_s")));
				Objective.Requires = Names(Object, TEXT("requires"));
				Objective.bFinal = Bool(Object, TEXT("final"));
				Objective.bOptional = Bool(Object, TEXT("optional"));
				Objectives.Add(Objective);
			}
		}
	}

	Checkpoints.Reset();
	if (ParseArray(Row.CheckpointsJson, TEXT("CheckpointsJson"), Values, OutProblems))
	{
		for (const TSharedPtr<FJsonValue>& Value : Values)
		{
			if (const TSharedPtr<FJsonObject> Object = AsObject(Value))
			{
				FBharatHistoryCheckpoint Checkpoint;
				Checkpoint.Id = FName(*Str(Object, TEXT("id")));
				Checkpoint.AfterObjective = FName(*Str(Object, TEXT("after")));
				Checkpoint.Title = Txt(Object, TEXT("title"));
				Checkpoint.SpawnPoint = FName(*Str(Object, TEXT("spawn")));
				Checkpoints.Add(Checkpoint);
			}
		}
	}

	FailStates.Reset();
	if (ParseArray(Row.FailStatesJson, TEXT("FailStatesJson"), Values, OutProblems))
	{
		for (const TSharedPtr<FJsonValue>& Value : Values)
		{
			if (const TSharedPtr<FJsonObject> Object = AsObject(Value))
			{
				FBharatHistoryFailState Fail;
				Fail.Id = FName(*Str(Object, TEXT("id")));
				Fail.Trigger = FName(*Str(Object, TEXT("trigger")));
				Fail.Consequence = FName(*Str(Object, TEXT("consequence")));
				const FString Line = Str(Object, TEXT("line"));
				Fail.Line = Line.IsEmpty() ? NAME_None : FName(*Line);
				FailStates.Add(Fail);
			}
		}
	}

	Loadouts.Reset();
	if (ParseArray(Row.LoadoutsJson, TEXT("LoadoutsJson"), Values, OutProblems))
	{
		for (const TSharedPtr<FJsonValue>& Value : Values)
		{
			if (const TSharedPtr<FJsonObject> Object = AsObject(Value))
			{
				FBharatHistoryLoadout Loadout;
				Loadout.SideId = FName(*Str(Object, TEXT("side")));
				Loadout.Clothing = Names(Object, TEXT("clothing"));
				Loadout.Weapons = Names(Object, TEXT("weapons"));
				Loadout.Items = Names(Object, TEXT("items"));
				Loadouts.Add(Loadout);
			}
		}
	}

	WeatherSeason = FText::FromString(Row.WeatherSeason);
	WeatherCondition = FText::FromString(Row.WeatherCondition);
	WeatherMonth = FMath::Clamp(Row.WeatherMonth, 1, 12);
	SpokenLanguages = Row.LanguagesSpoken;
	SubtitleLanguages = Row.LanguagesSubtitles;

	Dialogue.Reset();
	if (ParseArray(Row.DialogueJson, TEXT("DialogueJson"), Values, OutProblems))
	{
		for (const TSharedPtr<FJsonValue>& Value : Values)
		{
			if (const TSharedPtr<FJsonObject> Object = AsObject(Value))
			{
				FBharatHistoryDialogueLine Line;
				Line.Id = FName(*Str(Object, TEXT("id")));
				Line.Objective = FName(*Str(Object, TEXT("objective")));
				Line.Speaker = FName(*Str(Object, TEXT("speaker")));
				Line.Language = Str(Object, TEXT("language"));
				Line.bAttested = Bool(Object, TEXT("attested"));
				Line.English = Txt(Object, TEXT("en"));
				Line.Hindi = Txt(Object, TEXT("hi"));
				Dialogue.Add(Line);
			}
		}
	}

	HistoricalOutcome = Row.HistoricalOutcome;
	bOutcomeLocked = Row.bOutcomeLocked;
	WhatReallyHappened = FText::FromString(Row.WhatReallyHappened);

	Sources.Reset();
	if (ParseArray(Row.SourcesJson, TEXT("SourcesJson"), Values, OutProblems))
	{
		for (const TSharedPtr<FJsonValue>& Value : Values)
		{
			if (const TSharedPtr<FJsonObject> Object = AsObject(Value))
			{
				FBharatHistorySource Source;
				Source.Author = Str(Object, TEXT("author"));
				Source.Title = Str(Object, TEXT("title"));
				Source.Year = static_cast<int32>(Num(Object, TEXT("year")));
				Source.Kind = Str(Object, TEXT("kind"));
				Sources.Add(Source);
			}
		}
	}

	Disagreements.Reset();
	if (ParseArray(Row.DisagreementsJson, TEXT("DisagreementsJson"), Values, OutProblems))
	{
		for (const TSharedPtr<FJsonValue>& Value : Values)
		{
			if (const TSharedPtr<FJsonObject> Object = AsObject(Value))
			{
				FBharatHistoryDisagreement Disagreement;
				Disagreement.Topic = Txt(Object, TEXT("topic"));
				Disagreement.Note = Txt(Object, TEXT("note"));
				Disagreements.Add(Disagreement);
			}
		}
	}

	Ending.PlaceId = Row.EndingPlaceId.IsEmpty() ? NAME_None : FName(*Row.EndingPlaceId);
	Ending.SiteToday = FText::FromString(Row.EndingSiteToday);
	Ending.Lat = Row.EndingLat;
	Ending.Lon = Row.EndingLon;
	Ending.Description = FText::FromString(Row.EndingDescription);
	ProtectedSites = Row.ProtectedSites;

	Rewards.Reset();
	if (ParseArray(Row.RewardsJson, TEXT("RewardsJson"), Values, OutProblems))
	{
		for (const TSharedPtr<FJsonValue>& Value : Values)
		{
			if (const TSharedPtr<FJsonObject> Object = AsObject(Value))
			{
				FBharatHistoryReward Reward;
				Reward.Kind = BharatHistoryParse::RewardKind(Str(Object, TEXT("kind")));
				Reward.Id = FName(*Str(Object, TEXT("id")));
				Reward.Name = Txt(Object, TEXT("name"));
				Rewards.Add(Reward);
			}
		}
	}

	Quiz.Reset();
	QuizPassPercent = FMath::Clamp(Row.QuizPassPercent, 1, 100);
	if (ParseArray(Row.QuizQuestionsJson, TEXT("QuizQuestionsJson"), Values, OutProblems))
	{
		for (const TSharedPtr<FJsonValue>& Value : Values)
		{
			if (const TSharedPtr<FJsonObject> Object = AsObject(Value))
			{
				FBharatHistoryQuizQuestion Question;
				Question.Question = Txt(Object, TEXT("q"));
				for (const FString& Option : Strings(Object, TEXT("options")))
				{
					Question.Options.Add(FText::FromString(Option));
				}
				Question.Answer = static_cast<int32>(Num(Object, TEXT("answer"), -1.0));
				if (!Question.Options.IsValidIndex(Question.Answer))
				{
					OutProblems.Add(TEXT("quiz question with an answer index out of range"));
				}
				Quiz.Add(Question);
			}
		}
	}

	bLegalReview = Row.bReviewLegalBns196299;
	bCommunityReview = Row.bReviewCommunityReaders;
	bLocationCheck = Row.bReviewLocationCheck;
	SensitivityNotes = FText::FromString(Row.SensitivityNotes);

	Mechanics.TargetWavelengthM = Row.MechanicsRadioTargetWavelengthM;
	Mechanics.ToleranceM = Row.MechanicsRadioToleranceM;
	Mechanics.DriftMPerSecond = Row.MechanicsRadioDriftMPerS;
	Mechanics.MaxDialRateMPerSecond = Row.MechanicsRadioMaxDialRateMPerS;
	Mechanics.MinSignalQuality = Row.MechanicsRadioMinSignalQuality;
	Mechanics.SegmentSeconds = Row.MechanicsRadioSegmentS;
	Mechanics.PartsRequired = Row.MechanicsRadioPartsRequired;
	Mechanics.ScheduleToleranceSeconds = Row.MechanicsRadioScheduleToleranceS;
	Mechanics.BaseErrorDeg = Row.MechanicsDirectionFindingBaseErrorDeg;
	Mechanics.MinErrorDeg = Row.MechanicsDirectionFindingMinErrorDeg;
	Mechanics.LockSeconds = Row.MechanicsDirectionFindingLockS;
	Mechanics.ErrorGrowthDistanceM = Row.MechanicsDirectionFindingErrorGrowthDistanceM;
	Mechanics.FixRadiusM = Row.MechanicsDirectionFindingFixRadiusM;
	Mechanics.BearingIntervalSeconds = Row.MechanicsDirectionFindingBearingIntervalS;
	Mechanics.VanCount = Row.MechanicsDirectionFindingVanCount;
	Mechanics.VanSpeedMps = Row.MechanicsDirectionFindingVanSpeedMps;
	Mechanics.ViewRangeM = Row.MechanicsStealthViewRangeM;
	Mechanics.ViewHalfAngleDeg = Row.MechanicsStealthViewHalfAngleDeg;
	Mechanics.BaseGainPerSecond = Row.MechanicsStealthBaseGainPerS;
	Mechanics.ContrabandGainPerItem = Row.MechanicsStealthContrabandGainPerItem;
	Mechanics.RunningMultiplier = Row.MechanicsStealthRunningMultiplier;
	Mechanics.CrowdCoverPerPerson = Row.MechanicsStealthCrowdCoverPerPerson;
	Mechanics.MaxCrowdCover = Row.MechanicsStealthMaxCrowdCover;
	Mechanics.DecayPerSecond = Row.MechanicsStealthDecayPerS;
	Mechanics.QuestionThreshold = Row.MechanicsStealthQuestionThreshold;
	Mechanics.SearchThreshold = Row.MechanicsStealthSearchThreshold;
	Mechanics.VansActiveDuring.Reset();
	for (const FString& ObjectiveId : Row.MechanicsDirectionFindingActiveDuring)
	{
		Mechanics.VansActiveDuring.Add(FName(*ObjectiveId));
	}
	Mechanics.RunningSpeedMps = Row.MechanicsStealthRunningSpeedMps;
	Mechanics.CrowdRadiusM = Row.MechanicsStealthCrowdRadiusM;
	Mechanics.EscortContraband = Row.MechanicsStealthEscortContraband;
	Mechanics.EscortConcealment = Row.MechanicsStealthEscortConcealment;
	Mechanics.InteractRangeM = Row.MechanicsStealthInteractRangeM;
	Mechanics.ConcealmentItems.Reset();
	if (ParseArray(Row.MechanicsConcealmentItemsJson, TEXT("MechanicsConcealmentItemsJson"), Values, OutProblems))
	{
		for (const TSharedPtr<FJsonValue>& Value : Values)
		{
			if (const TSharedPtr<FJsonObject> Object = AsObject(Value))
			{
				Mechanics.ConcealmentItems.Add(FName(*Str(Object, TEXT("id"))), FMath::Clamp(static_cast<float>(Num(Object, TEXT("concealment"))), 0.f, 1.f));
			}
		}
	}
	Mechanics.ContrabandItems.Reset();
	if (ParseArray(Row.MechanicsContrabandItemsJson, TEXT("MechanicsContrabandItemsJson"), Values, OutProblems))
	{
		for (const TSharedPtr<FJsonValue>& Value : Values)
		{
			if (const TSharedPtr<FJsonObject> Object = AsObject(Value))
			{
				Mechanics.ContrabandItems.Add(FName(*Str(Object, TEXT("id"))), FMath::Max(0, static_cast<int32>(Num(Object, TEXT("count")))));
			}
		}
	}
	Mechanics.BasePoints = Row.ScoringBasePoints;
	Mechanics.PointsPerOptional = Row.ScoringPointsPerOptional;
	Mechanics.PenaltyPerRestart = Row.ScoringPenaltyPerRestart;
	Mechanics.PenaltyPerDetection = Row.ScoringPenaltyPerDetection;

	return OutProblems.Num() == ProblemsBefore;
}

TArray<FString> UBharatHistoryMissionDefinition::ValidateAgainstRules(const TArray<const FBharatHistoryPlaceRow*>& Places) const
{
	TArray<FString> Messages;
	const std::vector<bharat::rules::history::FRuleProblem> Problems =
		bharat::rules::history::ValidateMission(BharatHistoryBridge::ToRulesSpec(*this), BharatHistoryBridge::ToRulesPlaces(Places));
	for (const bharat::rules::history::FRuleProblem& Problem : Problems)
	{
		Messages.Add(FString::Printf(TEXT("[%s] %s"), UTF8_TO_TCHAR(Problem.Code.c_str()), UTF8_TO_TCHAR(Problem.Message.c_str())));
	}
	// Structure the rules do not see: quiz answers and the checkpoint respawn points.
	for (const FBharatHistoryQuizQuestion& Question : Quiz)
	{
		if (!Question.Options.IsValidIndex(Question.Answer))
		{
			Messages.Add(FString::Printf(TEXT("[quiz] %s: a question's answer index is out of range"), *MissionId.ToString()));
		}
	}
	for (const FBharatHistoryCheckpoint& Checkpoint : Checkpoints)
	{
		if (Checkpoint.SpawnPoint.IsNone())
		{
			Messages.Add(FString::Printf(TEXT("[checkpoint] %s: checkpoint %s has no spawn point"), *MissionId.ToString(), *Checkpoint.Id.ToString()));
		}
	}
	return Messages;
}

bool UBharatHistoryMissionDefinition::AllowsPlayerViolence() const
{
	return bharat::rules::history::MissionTypeAllowsPlayerViolence(BharatHistoryBridge::ToRules(MissionType));
}

bool UBharatHistoryMissionDefinition::HasDamageDealingObjective() const
{
	for (const FBharatHistoryObjective& Objective : Objectives)
	{
		if (bharat::rules::history::IsDamageDealingObjective(static_cast<bharat::rules::history::EObjectiveKind>(static_cast<int>(Objective.Kind))))
		{
			return true;
		}
	}
	return false;
}

const FBharatHistoryObjective* UBharatHistoryMissionDefinition::FindObjective(FName ObjectiveId) const
{
	return Objectives.FindByPredicate([ObjectiveId](const FBharatHistoryObjective& O) { return O.Id == ObjectiveId; });
}

const FBharatHistoryCheckpoint* UBharatHistoryMissionDefinition::FindCheckpointAfter(FName ObjectiveId) const
{
	return Checkpoints.FindByPredicate([ObjectiveId](const FBharatHistoryCheckpoint& C) { return C.AfterObjective == ObjectiveId; });
}

const FBharatHistoryCheckpoint* UBharatHistoryMissionDefinition::FindCheckpoint(FName CheckpointId) const
{
	return Checkpoints.FindByPredicate([CheckpointId](const FBharatHistoryCheckpoint& C) { return C.Id == CheckpointId; });
}

const FBharatHistoryLoadout* UBharatHistoryMissionDefinition::FindLoadout(FName SideId) const
{
	return Loadouts.FindByPredicate([SideId](const FBharatHistoryLoadout& L) { return L.SideId == SideId; });
}

const FBharatHistoryFailState* UBharatHistoryMissionDefinition::FindFailStateByTrigger(FName Trigger) const
{
	return FailStates.FindByPredicate([Trigger](const FBharatHistoryFailState& F) { return F.Trigger == Trigger; });
}

TArray<FBharatHistoryDialogueLine> UBharatHistoryMissionDefinition::GetDialogueForObjective(FName ObjectiveId) const
{
	return Dialogue.FilterByPredicate([ObjectiveId](const FBharatHistoryDialogueLine& Line) { return Line.Objective == ObjectiveId; });
}

FName UBharatHistoryMissionDefinition::GetFirstPlayableSide() const
{
	const FBharatHistorySide* Side = Sides.FindByPredicate([](const FBharatHistorySide& S) { return S.bPlayable; });
	return Side ? Side->Id : NAME_None;
}
