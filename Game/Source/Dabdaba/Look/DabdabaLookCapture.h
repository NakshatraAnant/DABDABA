// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Look/DabdabaLookTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Tickable.h"

#include "DabdabaLookCapture.generated.h"

/** One picture to take: a photo-match shot, in its own light or in another preset's. */
struct DABDABA_API FDabdabaLookShot
{
	FString File;
	FString Map;
	FName CameraTag;
	FDabdabaLookScene Scene;
	/** A history map shows its period, or the site as it is today. */
	bool bHistoryMap = false;
	bool bToday = true;
};

/**
 * Takes the photo-match pictures. Exists only when the game starts with -LookCapture, in test builds, on a PC or a phone.
 * Goes through the 12 bookmarks of look.json: opens the map, waits until it has streamed in, sets the light and saves
 * Saved/LookCapture/<tier>/<shot>.png. Then it closes the game, with exit code 1 if a picture is missing.
 *
 *   -LookCapture [-LookShots=sea_face_sunset,docks_dawn] [-LookAllPresets]
 *
 * The camera of a shot is a camera actor with the tag LookShot.<shot id> (docs/manual/M14_photo_match.md).
 */
UCLASS()
class DABDABA_API UDabdabaLookCaptureSubsystem : public UGameInstanceSubsystem, public FTickableGameObject
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;

	virtual void Tick(float DeltaTime) override;
	virtual bool IsTickable() const override { return !IsTemplate() && !bFinished; }
	virtual TStatId GetStatId() const override;
	virtual UWorld* GetTickableGameObjectWorld() const override;

	/** Every picture to take. Only holds the shots to keep, or all when it is empty. */
	static TArray<FDabdabaLookShot> PlanShots(const TArray<const FDabdabaLookBookmarkRow*>& Bookmarks, const TArray<const FDabdabaLookPresetRow*>& Presets, const TArray<FString>& Only, bool bAllPresets);

	static FString OutputDir(const FString& Tier);

private:
	enum class EStep : uint8
	{
		Plan,
		OpenMap,
		Stream,
		Settle,
		Save
	};

	void Plan();
	void OpenMap();
	void Stream();
	void Save();
	void Next(bool bTaken);
	void Finish();

	TArray<FDabdabaLookShot> Shots;
	int32 Index = 0;
	int32 Missing = 0;
	EStep Step = EStep::Plan;
	double StepStarted = 0.0;
	FString Folder;
	bool bFinished = false;
};
