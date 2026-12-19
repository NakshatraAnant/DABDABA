// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "Engine/DeveloperSettings.h"

#include "DabdabaSocialTypes.generated.h"

class USoundClass;
class USoundMix;

DABDABA_API DECLARE_LOG_CATEGORY_EXTERN(LogDabdabaSocial, Log, All);

/** Chat channels, matching dabdaba::rules::EChatChannelKind. "Local" chat is the zone channel. */
UENUM(BlueprintType)
enum class EDabdabaChatKind : uint8
{
	City,
	Zone,
	Crew,
	FactionRadio,
	PublicRadio,
	Direct
};

UENUM(BlueprintType)
enum class EDabdabaVoiceMode : uint8
{
	Whisper,
	Talk,
	Shout
};

/** Why voice is on or off. The HUD and Settings show this in plain words. */
UENUM(BlueprintType)
enum class EDabdabaVoiceStatus : uint8
{
	Available,
	/** No trusted proof of age yet (D-035, D-223). Everyone is here until a trusted check exists. */
	NeedsAgeCheck,
	TurnedOff,
	NoMicrophone,
	/** Eligible, but the voice room is not connected. */
	NotConnected
};

/** One emote (data/tables/emotes.json). */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaEmoteRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Emote") FString Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Emote") FString DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Emote") FString Category;
	/** Package path of the montage. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Emote") FString Anim;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Emote") float DurationS = 3.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Emote") bool bLoop = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Emote") bool bDefaultOwned = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Emote") bool bAllowedInVehicle = false;
	/** Cosmetic that unlocks it when it is not default-owned. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Emote") FString Cosmetic;
};

USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaChatLine
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Chat") EDabdabaChatKind Kind = EDabdabaChatKind::City;
	UPROPERTY(BlueprintReadOnly, Category = "Chat") FString MessageId;
	UPROPERTY(BlueprintReadOnly, Category = "Chat") FString SenderId;
	UPROPERTY(BlueprintReadOnly, Category = "Chat") FString SenderName;
	UPROPERTY(BlueprintReadOnly, Category = "Chat") FString Text;
	UPROPERTY(BlueprintReadOnly, Category = "Chat") int64 CreatedAtUnix = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Chat") bool bMine = false;
	/** Direct messages: the other player. */
	UPROPERTY(BlueprintReadOnly, Category = "Chat") FString PeerId;
};

/** Voice audio assets (Project Settings > Game > Dabdaba Voice). Set in the editor; ducking is skipped while empty. */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Dabdaba Voice"))
class DABDABA_API UDabdabaVoiceSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	UPROPERTY(Config, EditAnywhere, Category = "Ducking") TSoftObjectPtr<USoundMix> DuckMix;
	UPROPERTY(Config, EditAnywhere, Category = "Ducking") TArray<TSoftObjectPtr<USoundClass>> DuckedClasses;
};
