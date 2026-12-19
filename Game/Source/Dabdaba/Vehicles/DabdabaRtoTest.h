// Copyright DABDABA. All rights reserved.

#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "Vehicles/DabdabaVehiclePawn.h"
#include "Vehicles/DabdabaVehicleServicePoints.h"

#include "DabdabaRtoTest.generated.h"

/** The counter of the RTO office: learner's quiz and collecting a licence happen here. */
UCLASS()
class DABDABA_API ADabdabaRtoDesk : public ADabdabaVehiclePointBase
{
	GENERATED_BODY()

public:
	virtual FText GetInteractionLabel(APawn* User) const override;
};

/** One gate of a driving course, in order. */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaRtoGate
{
	GENERATED_BODY()

	/** Relative to the course actor; the vehicle crosses along +X. */
	UPROPERTY(EditAnywhere, Category = "RTO", meta = (MakeEditWidget = true)) FTransform Transform = FTransform::Identity;
	UPROPERTY(EditAnywhere, Category = "RTO", meta = (ClampMin = "50")) float HalfWidthCm = 200.f;
	/** The turn before this gate must be signalled on this side. */
	UPROPERTY(EditAnywhere, Category = "RTO") EDabdabaIndicator RequiredIndicator = EDabdabaIndicator::Off;
	/** Hill start: rolling back before this gate is a fault. */
	UPROPERTY(EditAnywhere, Category = "RTO") bool bHillStart = false;
	/** Two-wheelers must ride to this gate without a foot on the road. */
	UPROPERTY(EditAnywhere, Category = "RTO") bool bNoFootDown = false;
};

/** A driving-test track. Cones are ordinary actors tagged "RtoCone". */
UCLASS()
class DABDABA_API ADabdabaRtoCourse : public AActor
{
	GENERATED_BODY()

public:
	ADabdabaRtoCourse();

	/** Row of RtoCourses ("course_mcwg"). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RTO")
	FName CourseId = TEXT("course_mcwog");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RTO")
	TArray<FDabdabaRtoGate> Gates;

	/** Leaving this circle ends the test. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RTO")
	float RadiusCm = 8000.f;

	/** Index of the gate the move From->To crossed forwards, or INDEX_NONE. */
	int32 FindCrossedGate(const FVector& From, const FVector& To) const;

	static const FName ConeTag;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FDabdabaRtoQuizStarted, const TArray<FName>&, QuestionIds, int32, SecondsAllowed);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FDabdabaRtoQuizFinished, bool, bPassed, int32, Correct, int32, Questions);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FDabdabaRtoCourseProgress, int32, NextGate, int32, GateCount, int32, MinorFaults, const FText&, LastFault);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FDabdabaRtoCourseFinished, bool, bPassed, const FText&, Reason);

/**
 * RTO licence tests of one player (DECISIONS.md D-022). On ADabdabaPlayerController. The server picks the questions,
 * marks the paper, watches the drive and asks Nakama for the licence (srv_licence_grant), which takes the fee receipt
 * the player bought at the counter.
 */
UCLASS(ClassGroup = (Dabdaba))
class DABDABA_API UDabdabaRtoTestComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDabdabaRtoTestComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Dabdaba|RTO")
	void ServerStartQuiz(ADabdabaRtoDesk* Desk, EDabdabaLicenceClass LicenceClass);

	/** One answer per question, 0-3, or -1 when left empty. */
	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Dabdaba|RTO")
	void ServerSubmitQuiz(const TArray<int32>& Answers);

	/** Starts the driving test in the vehicle the player is driving, at the first gate. */
	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Dabdaba|RTO")
	void ServerStartDrivingTest(ADabdabaRtoCourse* Course);

	/** Asks again for a licence that was earned but could not be issued (the fee receipt was missing). */
	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Dabdaba|RTO")
	void ServerCollectLicence(ADabdabaRtoDesk* Desk);

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|RTO") FDabdabaRtoQuizStarted OnQuizStarted;
	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|RTO") FDabdabaRtoQuizFinished OnQuizFinished;
	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|RTO") FDabdabaRtoCourseProgress OnCourseProgress;
	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|RTO") FDabdabaRtoCourseFinished OnCourseFinished;

	static FText FaultText(dabdaba::rules::ERtoFault Fault);

	/** Question ids of a seeded paper, from the RtoQuestions table in row-name order. */
	static TArray<FName> MakePaper(const UDataTable& Questions, int32 Count, uint64 Seed);

private:
	UFUNCTION(Client, Reliable)
	void ClientQuizStarted(const TArray<FName>& QuestionIds, int32 SecondsAllowed);
	UFUNCTION(Client, Reliable)
	void ClientQuizFinished(bool bPassed, int32 Correct, int32 Questions);
	UFUNCTION(Client, Reliable)
	void ClientCourseProgress(int32 NextGate, int32 GateCount, int32 MinorFaults, const FText& LastFault);
	UFUNCTION(Client, Reliable)
	void ClientCourseFinished(bool bPassed, const FText& Reason);

	UFUNCTION()
	void HandleVehicleHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit);
	UFUNCTION()
	void HandleCrash(const FDabdabaCrashInfo& Crash);

	void BeginCourse(ADabdabaRtoCourse* Course, ADabdabaVehiclePawn* Vehicle);
	void AddFault(dabdaba::rules::ERtoFault Fault);
	void FinishCourse();
	void StopWatching();
	void GrantLicence(EDabdabaLicenceClass LicenceClass, bool bFull);
	void HandleLicenceAnswer(const struct FDabdabaRpcResult& Result, EDabdabaLicenceClass LicenceClass, bool bFull);
	ADabdabaCharacter* GetCharacter() const;
	const UDataTable* GetTable(FName TableId) const;
	bool IsAt(const AActor* Place, double RangeCm) const;

	// Quiz (server)
	TArray<FName> Paper;
	EDabdabaLicenceClass QuizClass = EDabdabaLicenceClass::None;
	double QuizStartedAt = 0.0;
	double QuizAllowedAt = 0.0;

	// Course (server)
	TWeakObjectPtr<ADabdabaRtoCourse> ActiveCourse;
	TWeakObjectPtr<ADabdabaVehiclePawn> TestVehicle;
	EDabdabaLicenceClass CourseClass = EDabdabaLicenceClass::None;
	dabdaba::rules::FRtoCourseConfig CourseConfig;
	dabdaba::rules::FRtoCourseState CourseState;
	FVector LastPosition = FVector::ZeroVector;
	float RollBackCm = 0.f;
	float FootDownSeconds = 0.f;
	bool bFootFaultGiven = false;
	bool bSignalledRight = false;
	bool bWasRunning = true;
	TMap<TWeakObjectPtr<AActor>, double> TouchedCones;
	bool bStarting = false;

	// Earned but not yet issued (server)
	EDabdabaLicenceClass EarnedClass = EDabdabaLicenceClass::None;
	bool bEarnedFull = false;
	bool bGranting = false;
};
