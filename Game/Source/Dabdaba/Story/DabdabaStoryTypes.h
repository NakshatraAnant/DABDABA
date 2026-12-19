// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Engine/DataTable.h"
#include "Rules/AncestorRules.h"
#include "Rules/CampaignRules.h"

#include "DabdabaStoryTypes.generated.h"

class FJsonObject;

DABDABA_API DECLARE_LOG_CATEGORY_EXTERN(LogDabdabaStory, Log, All);

namespace DabdabaStoryTables
{
	inline const FName Campaign(TEXT("Campaign"));
	inline const FName Choices(TEXT("CampaignChoices"));
	inline const FName Ancestors(TEXT("CampaignAncestors"));
	inline const FName Lullabies(TEXT("CampaignLullabies"));
	inline const FName Lines(TEXT("CampaignLines"));
	inline const FName BahiPages(TEXT("BahiPages"));
	inline const FName BahiScripts(TEXT("BahiScripts"));
	inline const FName BahiMaterials(TEXT("BahiMaterials"));
}

/** data/tables/campaign.json "missions" (Content/Data/Generated/Campaign.json). Titles come from the DabdabaStory table. */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaStoryMissionRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") FString Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") int32 Number = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") bool bPlayable = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") FString Kind;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") FString Act;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") FString Title;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") FString TitleHi;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") FString Zone;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") TArray<FString> Requires;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") TArray<FString> Flags;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") TArray<FString> Unlocks;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") TArray<FString> BahiPages;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") TArray<FString> Cosmetics;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") TArray<FString> Beats;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") int32 ReputationCivic = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") int32 ReputationStreet = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") bool bNonviolent = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") bool bEnding = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") FString HistoryMission;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") FString Ancestor;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") FString CarryForward;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") FString OrderNote;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") FString ObjectivesJson;
};

USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaStoryLineRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") FString Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") FString Mission;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") FString Scene;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") int32 Order = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") FString Speaker;
};

USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaStoryChoiceRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") FString Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") FString Mission;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") bool bPermanent = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") FString Prompt;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") FString PromptHi;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") FString OptionsJson;

	TArray<FName> GetOptions() const;
};

USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaAncestorRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ancestor") FString Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ancestor") FString DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ancestor") FString NameHi;
	/** "hero", "feminine" or "masculine". */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ancestor") FString Gender;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ancestor") int32 Year = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ancestor") int32 Age = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ancestor") FString Role;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ancestor") FString HistoryMission;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ancestor") FString Region;
	/** "MorphName=weight" for every face slider. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ancestor") TArray<FString> EraMorphs;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ancestor") int32 EraSkinTone = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ancestor") float HeightCm = 165.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ancestor") float WeightKg = 60.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ancestor") FString Hair;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ancestor") FString HairColour;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ancestor") FString FacialHair;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ancestor") float AgeLines = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ancestor") TArray<FString> Scars;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ancestor") FString Outfit;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ancestor") FString EraLook;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ancestor") FString Lullaby;
	/** "adult" or "child". */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ancestor") FString Body;
};

/** One version of the family lullaby. The recording comes later; an empty path plays nothing. */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaLullabyRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") FString Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") FString DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") FString EraLook;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") FString Instruments;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") int32 TempoBpm = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") FString Sound;
};

USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaBahiPageRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bahi") FString Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bahi") FString Ancestor;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bahi") FString Mission;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bahi") FString YearLabel;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bahi") FString Script;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bahi") FString Language;
	/** The page in its period script. The translations are in the DabdabaStory string table. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bahi") FString Original;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bahi") FString Material;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bahi") FString PlateHiddenIn;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bahi") bool bPlayable = false;
	/** "ltr" or "rtl". */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bahi") FString Direction;
};

USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaBahiScriptRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bahi") FString Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bahi") FString Font;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bahi") FString Asset;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bahi") FString Licence;
};

USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaBahiMaterialRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bahi") FString Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bahi") FString Asset;
};

/** How an objective is done. The game handles the first ten; the rest belong to acts that are outlines today. */
UENUM(BlueprintType)
enum class EDabdabaStoryObjectiveKind : uint8
{
	/** Get to a place. */
	Reach,
	/** Use a person; their scene plays. */
	Speak,
	Interact,
	/** Pass the gates of a route in a vehicle, in order. */
	Drive,
	/** Use several points with the same id, each once. */
	Gather,
	/** Get to a place without a guard seeing you. */
	StealthAvoid,
	/** Stay and watch. */
	Witness,
	/** Wait for another system to report something. */
	Event,
	/** Pick one option of a choice. */
	Choose,
	/** Finished by the chapter's own session server. */
	History,
	Chase,
	Race,
	Defend,
	Broadcast
};

/** When an objective's scene plays. */
UENUM(BlueprintType)
enum class EDabdabaStorySceneMoment : uint8
{
	/** As soon as the objective begins. */
	Start,
	/** When the player uses the point or gets to the place; the objective ends with the scene. */
	Arrive
};

USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaStoryObjective
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") FName Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") EDabdabaStoryObjectiveKind Kind = EDabdabaStoryObjectiveKind::Reach;
	/** Story point id, event id, choice id or history mission id. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") FName Target;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story", meta = (ClampMin = "1")) int32 Count = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") FName Scene;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") EDabdabaStorySceneMoment SceneMoment = EDabdabaStorySceneMoment::Arrive;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") bool bCheckpoint = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") bool bOptional = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") float MinSeconds = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") float DurationSeconds = 0.f;

	/** "Objective.<id>" in the DabdabaStory string table. */
	FString TitleKey() const { return TEXT("Objective.") + Id.ToString(); }
};

/**
 * One mission of the campaign. A designer may author it as an asset at /Game/Story/Missions/DA_<MissionId>; otherwise
 * the director builds it from the Campaign table. The backend reads the same rows and checks every step.
 */
UCLASS(BlueprintType)
class DABDABA_API UDabdabaStoryMissionDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") FName MissionId;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") int32 Number = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") FName Act;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") FName Zone;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") bool bPlayable = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") bool bNonViolent = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") TArray<FName> Requires;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") TArray<FName> Unlocks;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") TArray<FName> BahiPages;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") TArray<FDabdabaStoryObjective> Objectives;
	/** History chapters: the mission that the session server runs, and whose eyes it is seen through. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") FName HistoryMission;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") FName Ancestor;

	virtual FPrimaryAssetId GetPrimaryAssetId() const override { return FPrimaryAssetId(TEXT("StoryMission"), MissionId); }

	/** Fills the definition from a table row. Problems are content mistakes; an empty list means it can run. */
	void InitFromRow(const FDabdabaStoryMissionRow& Row, TArray<FString>& OutProblems);

	const FDabdabaStoryObjective* FindObjective(FName ObjectiveId) const;
	bool IsChapter() const { return !HistoryMission.IsNone(); }
	FString TitleKey() const { return TEXT("Mission.") + MissionId.ToString(); }

	dabdaba::rules::story::FStoryMission ToRules() const;

	static bool ParseKind(const FString& Text, EDabdabaStoryObjectiveKind& Out);
	static FString KindText(EDabdabaStoryObjectiveKind Kind);
	/** False for kinds only outline missions use today. */
	static bool IsKindSupported(EDabdabaStoryObjectiveKind Kind) { return Kind <= EDabdabaStoryObjectiveKind::History; }
	/** Speak, interact, gather and choose need the context button. */
	static bool IsUsed(EDabdabaStoryObjectiveKind Kind);
};

/** Progress of the objective on the HUD. Sent only to the player it belongs to. */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaStoryView
{
	GENERATED_BODY()

	/** False until the backend has answered, and for characters that are not the story's hero. */
	UPROPERTY(BlueprintReadOnly, Category = "Story") bool bActive = false;
	UPROPERTY(BlueprintReadOnly, Category = "Story") bool bOnlineCity = true;
	UPROPERTY(BlueprintReadOnly, Category = "Story") bool bBahiApp = false;
	UPROPERTY(BlueprintReadOnly, Category = "Story") FName MissionId;
	UPROPERTY(BlueprintReadOnly, Category = "Story") FName ObjectiveId;
	UPROPERTY(BlueprintReadOnly, Category = "Story") int32 Progress = 0;
	/** A history chapter that may be started now, or none. */
	UPROPERTY(BlueprintReadOnly, Category = "Story") FName OpenChapter;
	UPROPERTY(BlueprintReadOnly, Category = "Story") bool bHasTarget = false;
	UPROPERTY(BlueprintReadOnly, Category = "Story") FVector_NetQuantize Target = FVector::ZeroVector;
	/** 0 to 1 while a guard is watching. */
	UPROPERTY(BlueprintReadOnly, Category = "Story") float Suspicion = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Story") TArray<FName> Done;
	UPROPERTY(BlueprintReadOnly, Category = "Story") TArray<FName> Pages;

	bool IsSameStep(const FDabdabaStoryView& Other) const { return MissionId == Other.MissionId && ObjectiveId == Other.ObjectiveId; }
};

/** What srv_campaign_load and the other srv_campaign_* calls return. */
struct DABDABA_API FDabdabaStoryState
{
	bool bIsHero = true;
	bool bOnlineCity = false;
	bool bBahiApp = false;
	TArray<FName> Done;
	TArray<FName> Open;
	TArray<FName> Pages;
	TArray<FName> Flags;
	TMap<FName, FName> Choices;
	/** Progress of started missions: mission id, then objective id. */
	TMap<FName, TMap<FName, int32>> Active;

	static FDabdabaStoryState FromJson(const FJsonObject& Json);
};
