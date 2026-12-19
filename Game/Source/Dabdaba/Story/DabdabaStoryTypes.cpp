// Copyright DABDABA. All rights reserved.

#include "Story/DabdabaStoryTypes.h"

#include "Core/DabdabaContentSubsystem.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

DEFINE_LOG_CATEGORY(LogDabdabaStory);

DABDABA_REGISTER_CONTENT_TABLE("Campaign", FDabdabaStoryMissionRow, "Campaign.json");
DABDABA_REGISTER_CONTENT_TABLE("CampaignChoices", FDabdabaStoryChoiceRow, "CampaignChoices.json");
DABDABA_REGISTER_CONTENT_TABLE("CampaignAncestors", FDabdabaAncestorRow, "CampaignAncestors.json");
DABDABA_REGISTER_CONTENT_TABLE("CampaignLullabies", FDabdabaLullabyRow, "CampaignLullabies.json");
DABDABA_REGISTER_CONTENT_TABLE("CampaignLines", FDabdabaStoryLineRow, "CampaignLines.json");
DABDABA_REGISTER_CONTENT_TABLE("BahiPages", FDabdabaBahiPageRow, "BahiPages.json");
DABDABA_REGISTER_CONTENT_TABLE("BahiScripts", FDabdabaBahiScriptRow, "BahiScripts.json");
DABDABA_REGISTER_CONTENT_TABLE("BahiMaterials", FDabdabaBahiMaterialRow, "BahiMaterials.json");

namespace DabdabaStoryTypesPrivate
{
	FName ToName(const FString& Text)
	{
		return Text.IsEmpty() ? FName() : FName(*Text);
	}

	TArray<FName> ToNames(const TArray<FString>& Texts)
	{
		TArray<FName> Names;
		for (const FString& Text : Texts)
		{
			Names.Add(ToName(Text));
		}
		return Names;
	}

	std::string ToStd(FName Name)
	{
		return Name.IsNone() ? std::string() : std::string(TCHAR_TO_UTF8(*Name.ToString()));
	}

	bool ParseJsonArray(const FString& Text, TArray<TSharedPtr<FJsonValue>>& Out)
	{
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
		return FJsonSerializer::Deserialize(Reader, Out);
	}

	TArray<FName> NamesIn(const FJsonObject& Json, const TCHAR* Field)
	{
		TArray<FString> Texts;
		Json.TryGetStringArrayField(Field, Texts);
		return ToNames(Texts);
	}
}

namespace StoryPrivate = DabdabaStoryTypesPrivate;

TArray<FName> FDabdabaStoryChoiceRow::GetOptions() const
{
	TArray<FName> Options;
	TArray<TSharedPtr<FJsonValue>> Values;
	StoryPrivate::ParseJsonArray(OptionsJson, Values);
	for (const TSharedPtr<FJsonValue>& Value : Values)
	{
		const TSharedPtr<FJsonObject>* Object = nullptr;
		FString OptionId;
		if (Value.IsValid() && Value->TryGetObject(Object) && (*Object)->TryGetStringField(TEXT("id"), OptionId))
		{
			Options.Add(FName(*OptionId));
		}
	}
	return Options;
}

static const TMap<FString, EDabdabaStoryObjectiveKind>& StoryKinds()
{
	using EKind = EDabdabaStoryObjectiveKind;
	static const TMap<FString, EKind> Kinds = {
		{TEXT("reach"), EKind::Reach}, {TEXT("speak"), EKind::Speak}, {TEXT("interact"), EKind::Interact}, {TEXT("drive"), EKind::Drive},
		{TEXT("gather"), EKind::Gather}, {TEXT("stealth_avoid"), EKind::StealthAvoid}, {TEXT("witness"), EKind::Witness}, {TEXT("event"), EKind::Event},
		{TEXT("choose"), EKind::Choose}, {TEXT("history"), EKind::History}, {TEXT("chase"), EKind::Chase}, {TEXT("race"), EKind::Race},
		{TEXT("defend"), EKind::Defend}, {TEXT("broadcast"), EKind::Broadcast}};
	return Kinds;
}

FString UDabdabaStoryMissionDefinition::KindText(EDabdabaStoryObjectiveKind Kind)
{
	const FString* Found = StoryKinds().FindKey(Kind);
	return Found ? *Found : FString();
}

bool UDabdabaStoryMissionDefinition::ParseKind(const FString& Text, EDabdabaStoryObjectiveKind& Out)
{
	const EDabdabaStoryObjectiveKind* Found = StoryKinds().Find(Text);
	if (Found)
	{
		Out = *Found;
	}
	return Found != nullptr;
}

bool UDabdabaStoryMissionDefinition::IsUsed(EDabdabaStoryObjectiveKind Kind)
{
	return Kind == EDabdabaStoryObjectiveKind::Speak || Kind == EDabdabaStoryObjectiveKind::Interact || Kind == EDabdabaStoryObjectiveKind::Gather || Kind == EDabdabaStoryObjectiveKind::Choose;
}

void UDabdabaStoryMissionDefinition::InitFromRow(const FDabdabaStoryMissionRow& Row, TArray<FString>& OutProblems)
{
	MissionId = StoryPrivate::ToName(Row.Id);
	Number = Row.Number;
	Act = StoryPrivate::ToName(Row.Act);
	Zone = StoryPrivate::ToName(Row.Zone);
	bPlayable = Row.bPlayable;
	bNonViolent = Row.bNonviolent;
	Requires = StoryPrivate::ToNames(Row.Requires);
	Unlocks = StoryPrivate::ToNames(Row.Unlocks);
	BahiPages = StoryPrivate::ToNames(Row.BahiPages);
	HistoryMission = StoryPrivate::ToName(Row.HistoryMission);
	Ancestor = StoryPrivate::ToName(Row.Ancestor);
	Objectives.Reset();

	TArray<TSharedPtr<FJsonValue>> Values;
	if (!StoryPrivate::ParseJsonArray(Row.ObjectivesJson, Values))
	{
		OutProblems.Add(FString::Printf(TEXT("%s: the objectives are not valid JSON"), *Row.Id));
		return;
	}
	for (const TSharedPtr<FJsonValue>& Value : Values)
	{
		const TSharedPtr<FJsonObject>* Json = nullptr;
		if (!Value.IsValid() || !Value->TryGetObject(Json))
		{
			OutProblems.Add(FString::Printf(TEXT("%s: an objective is not an object"), *Row.Id));
			continue;
		}
		FDabdabaStoryObjective Objective;
		FString Text;
		double Number64 = 0.0;
		(*Json)->TryGetStringField(TEXT("id"), Text);
		Objective.Id = StoryPrivate::ToName(Text);
		Text.Reset();
		(*Json)->TryGetStringField(TEXT("kind"), Text);
		if (!ParseKind(Text, Objective.Kind) || (bPlayable && !IsKindSupported(Objective.Kind)))
		{
			OutProblems.Add(FString::Printf(TEXT("%s/%s: the game cannot run a '%s' objective"), *Row.Id, *Objective.Id.ToString(), *Text));
		}
		Text.Reset();
		(*Json)->TryGetStringField(TEXT("target"), Text);
		Objective.Target = StoryPrivate::ToName(Text);
		Text.Reset();
		(*Json)->TryGetStringField(TEXT("scene"), Text);
		Objective.Scene = StoryPrivate::ToName(Text);
		// A drive, a search and a task of another system talk while the player works; the others talk on arrival.
		const bool bTalksWhileWorking = Objective.Kind == EDabdabaStoryObjectiveKind::Drive || Objective.Kind == EDabdabaStoryObjectiveKind::Gather || Objective.Kind == EDabdabaStoryObjectiveKind::Event;
		Text.Reset();
		(*Json)->TryGetStringField(TEXT("scene_at"), Text);
		Objective.SceneMoment = Text == TEXT("start") || (Text.IsEmpty() && bTalksWhileWorking) ? EDabdabaStorySceneMoment::Start : EDabdabaStorySceneMoment::Arrive;
		if ((*Json)->TryGetNumberField(TEXT("count"), Number64))
		{
			Objective.Count = FMath::Max(1, FMath::RoundToInt32(Number64));
		}
		if ((*Json)->TryGetNumberField(TEXT("min_seconds"), Number64))
		{
			Objective.MinSeconds = static_cast<float>(Number64);
		}
		if ((*Json)->TryGetNumberField(TEXT("duration_s"), Number64))
		{
			Objective.DurationSeconds = static_cast<float>(Number64);
		}
		(*Json)->TryGetBoolField(TEXT("checkpoint"), Objective.bCheckpoint);
		(*Json)->TryGetBoolField(TEXT("optional"), Objective.bOptional);
		if (Objective.Id.IsNone() || Objective.Target.IsNone())
		{
			OutProblems.Add(FString::Printf(TEXT("%s: an objective has no id or no target"), *Row.Id));
		}
		Objectives.Add(Objective);
	}
}

const FDabdabaStoryObjective* UDabdabaStoryMissionDefinition::FindObjective(FName ObjectiveId) const
{
	return Objectives.FindByPredicate([ObjectiveId](const FDabdabaStoryObjective& Each) { return Each.Id == ObjectiveId; });
}

dabdaba::rules::story::FStoryMission UDabdabaStoryMissionDefinition::ToRules() const
{
	dabdaba::rules::story::FStoryMission Out;
	Out.Id = StoryPrivate::ToStd(MissionId);
	Out.bPlayable = bPlayable;
	Out.bHistory = IsChapter();
	for (const FName Id : Requires)
	{
		Out.Requires.push_back(StoryPrivate::ToStd(Id));
	}
	for (const FDabdabaStoryObjective& Objective : Objectives)
	{
		dabdaba::rules::story::FStoryObjective Each;
		Each.Id = StoryPrivate::ToStd(Objective.Id);
		Each.Kind = TCHAR_TO_UTF8(*KindText(Objective.Kind));
		Each.Target = StoryPrivate::ToStd(Objective.Target);
		Each.Count = Objective.Count;
		Each.bOptional = Objective.bOptional;
		Each.bCheckpoint = Objective.bCheckpoint;
		Each.MinSeconds = Objective.MinSeconds;
		Out.Objectives.push_back(Each);
	}
	return Out;
}

FDabdabaStoryState FDabdabaStoryState::FromJson(const FJsonObject& Json)
{
	FDabdabaStoryState Out;
	Json.TryGetBoolField(TEXT("is_hero"), Out.bIsHero);
	Json.TryGetBoolField(TEXT("online_city"), Out.bOnlineCity);
	Json.TryGetBoolField(TEXT("bahi_app"), Out.bBahiApp);
	Out.Done = StoryPrivate::NamesIn(Json, TEXT("done"));
	Out.Open = StoryPrivate::NamesIn(Json, TEXT("open"));
	Out.Pages = StoryPrivate::NamesIn(Json, TEXT("pages"));
	Out.Flags = StoryPrivate::NamesIn(Json, TEXT("flags"));
	const TSharedPtr<FJsonObject>* Choices = nullptr;
	if (Json.TryGetObjectField(TEXT("choices"), Choices))
	{
		for (const auto& Pair : (*Choices)->Values)
		{
			FString Option;
			if (Pair.Value.IsValid() && Pair.Value->TryGetString(Option))
			{
				Out.Choices.Add(FName(*FString(Pair.Key)), FName(*Option));
			}
		}
	}
	const TArray<TSharedPtr<FJsonValue>>* Active = nullptr;
	if (Json.TryGetArrayField(TEXT("active"), Active))
	{
		for (const TSharedPtr<FJsonValue>& Value : *Active)
		{
			const TSharedPtr<FJsonObject>* Row = nullptr;
			const TSharedPtr<FJsonObject>* Reached = nullptr;
			FString Mission;
			if (!Value.IsValid() || !Value->TryGetObject(Row) || !(*Row)->TryGetStringField(TEXT("mission_id"), Mission))
			{
				continue;
			}
			TMap<FName, int32>& Counts = Out.Active.Add(FName(*Mission));
			if ((*Row)->TryGetObjectField(TEXT("objectives"), Reached))
			{
				for (const auto& Pair : (*Reached)->Values)
				{
					double Count = 0.0;
					if (Pair.Value.IsValid() && Pair.Value->TryGetNumber(Count))
					{
						Counts.Add(FName(*FString(Pair.Key)), FMath::RoundToInt32(Count));
					}
				}
			}
		}
	}
	return Out;
}
