// Copyright DABDABA. All rights reserved.

#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "Rules/CampaignRules.h"
#include "Rules/DialogueRules.h"
#include "Rules/HistoryMechanics.h"
#include "Story/DabdabaStoryTypes.h"

#include "DabdabaStoryComponent.generated.h"

class ADabdabaCharacter;
class ADabdabaPlayerController;
class ADabdabaStoryPoint;
class ADabdabaVehiclePawn;
class UDabdabaStoryDirector;
struct FDabdabaRpcResult;

/** One spoken line, ready to show: the right language and grammar, with the hero's name filled in. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FDabdabaStoryLineSpoken, const FText&, Speaker, const FText&, Words, float, Seconds);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FDabdabaStoryNotice, const FText&, Message);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FDabdabaStoryChoiceOffered, FName, ChoiceId);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FDabdabaStoryChanged);

/**
 * One player's way through the campaign, on the player controller. The server watches the objectives and reports every
 * step to Nakama, which checks it again, saves it and alone gives rewards. The client only asks to use something, makes
 * a choice, and plays the scenes it is told to play.
 */
UCLASS(ClassGroup = (Dabdaba), meta = (BlueprintSpawnableComponent))
class DABDABA_API UDabdabaStoryComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDabdabaStoryComponent();

	/** Works with a controller, a body or a driven vehicle. */
	static UDabdabaStoryComponent* Get(const AActor* Player);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// ---- Owning client -----------------------------------------------------------------------------------------

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Story")
	const FDabdabaStoryView& GetView() const { return View; }

	/** Title of the running objective with its count, empty when there is none. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Story")
	FText GetObjectiveText() const;

	/** Metres to the objective, or -1 when it has no place. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Story")
	float GetDistanceM() const;

	bool CanUse(const ADabdabaStoryPoint& Point) const;
	FText GetUseLabel() const;

	/** Jumps to the next line of the scene being played. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Story")
	void SkipLine();

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Story")
	bool IsSceneRunning() const { return Scene.IsPlaying(); }

	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Dabdaba|Story")
	void ServerUse(ADabdabaStoryPoint* Point);

	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Dabdaba|Story")
	void ServerChoose(FName OptionId);

	/** The scene has been heard or skipped. It never finishes an objective early: the server keeps its own clock. */
	UFUNCTION(Server, Reliable)
	void ServerSceneDone(FName ObjectiveId);

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Story") FDabdabaStoryLineSpoken OnLine;
	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Story") FDabdabaStoryNotice OnNotice;
	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Story") FDabdabaStoryChoiceOffered OnChoiceOffered;
	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Story") FDabdabaStoryChanged OnStoryChanged;

	// ---- Server ------------------------------------------------------------------------------------------------

	/** Loads the saved story and starts or resumes the next mission. */
	void BeginStory(const FString& InCharacterId);

	/** Another system reports something an objective may wait for, such as a paid job task. */
	void ReportEvent(FName EventId);

	/** Test builds: resets the story, or marks everything up to a mission as done. */
	void DebugJump(const FString& CompleteThrough);

protected:
	UFUNCTION() void OnRep_View();

	UFUNCTION(Client, Reliable) void ClientPlayScene(FName MissionId, FName SceneId, FName ObjectiveId);
	UFUNCTION(Client, Reliable) void ClientNotice(const FString& TextKey);
	UFUNCTION(Client, Reliable) void ClientOfferChoice(FName ChoiceId);

	UPROPERTY(ReplicatedUsing = OnRep_View)
	FDabdabaStoryView View;

private:
	ADabdabaPlayerController* GetController() const;
	ADabdabaCharacter* GetBody() const;
	UDabdabaStoryDirector* GetDirector() const;
	const FDabdabaStoryObjective* GetObjective() const;

	// Server
	void Load();
	void HandleState(const FDabdabaRpcResult& Result, bool bStarted);
	void ApplyState(const FDabdabaStoryState& State);
	void ChooseMission();
	void EnterObjective(FName ObjectiveId);
	void TickServer(float DeltaSeconds);
	void TickObjective(const FDabdabaStoryObjective& Objective, float DeltaSeconds);
	void TickGuards(const FDabdabaStoryObjective& Objective, float DeltaSeconds);
	/** The player is there, or has used the thing: plays the scene if there is one, and then counts it. */
	void Arrive(const FDabdabaStoryObjective& Objective);
	void AddProgress(const FDabdabaStoryObjective& Objective, int32 Amount);
	void SendProgress();
	void SendBack();
	void ProvideVehicle(const FDabdabaStoryObjective& Objective);
	void PublishView();

	// Client
	void TickClient(float DeltaSeconds);
	void SpeakCurrentLine();

	// Server state
	FString CharacterId;
	FDabdabaStoryState Saved;
	const UDabdabaStoryMissionDefinition* Mission = nullptr;
	dabdaba::rules::story::FReached Reached;
	FName ObjectiveId;
	double ObjectiveSince = 0.0;
	double NextSend = 0.0;
	double NextPoll = 0.0;
	double NextEvent = 0.0;
	bool bBusy = false;
	bool bDirty = false;
	bool bSceneAsked = false;
	bool bSceneHeard = false;
	double SceneLimit = 0.0;
	float WitnessSeconds = 0.f;
	TSet<int32> UsedPoints;
	FVector Checkpoint = FVector::ZeroVector;
	bool bHasCheckpoint = false;
	TMap<FName, dabdaba::rules::history::FStealthState> Watched;
	TWeakObjectPtr<ADabdabaVehiclePawn> LentVehicle;

	// Client state
	struct FLineToSpeak
	{
		FName Speaker;
		FString Words;
	};
	TMap<FString, FLineToSpeak> SceneLines;
	TArray<TTuple<FName, FName, FName>> SceneQueue;
	dabdaba::rules::story::FScenePlayer Scene;
	dabdaba::rules::story::EGrammar SceneGrammar = dabdaba::rules::story::EGrammar::Feminine;
	FName SceneObjective;
	FName HeroVoice;
};
