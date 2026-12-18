// Copyright [Working title]. All rights reserved.

#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "Vehicles/BharatVehiclePawn.h"
#include "Vehicles/BharatVehicleServicePoints.h"

#include "BharatRtoTest.generated.h"

/** The counter of the RTO office: learner's quiz and collecting a licence happen here. */
UCLASS()
class BHARAT_API ABharatRtoDesk : public ABharatVehiclePointBase
{
	GENERATED_BODY()

public:
	virtual FText GetInteractionLabel(APawn* User) const override;
};

/** One gate of a driving course, in order. */
USTRUCT(BlueprintType)
struct BHARAT_API FBharatRtoGate
{
	GENERATED_BODY()

	/** Relative to the course actor; the vehicle crosses along +X. */
	UPROPERTY(EditAnywhere, Category = "RTO", meta = (MakeEditWidget = true)) FTransform Transform = FTransform::Identity;
	UPROPERTY(EditAnywhere, Category = "RTO", meta = (ClampMin = "50")) float HalfWidthCm = 200.f;
	/** The turn before this gate must be signalled on this side. */
	UPROPERTY(EditAnywhere, Category = "RTO") EBharatIndicator RequiredIndicator = EBharatIndicator::Off;
	/** Hill start: rolling back before this gate is a fault. */
	UPROPERTY(EditAnywhere, Category = "RTO") bool bHillStart = false;
	/** Two-wheelers must ride to this gate without a foot on the road. */
	UPROPERTY(EditAnywhere, Category = "RTO") bool bNoFootDown = false;
};

/** A driving-test track. Cones are ordinary actors tagged "RtoCone". */
UCLASS()
class BHARAT_API ABharatRtoCourse : public AActor
{
	GENERATED_BODY()

public:
	ABharatRtoCourse();

	/** Row of RtoCourses ("course_mcwg"). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RTO")
	FName CourseId = TEXT("course_mcwog");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RTO")
	TArray<FBharatRtoGate> Gates;

	/** Leaving this circle ends the test. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RTO")
	float RadiusCm = 8000.f;

	/** Index of the gate the move From->To crossed forwards, or INDEX_NONE. */
	int32 FindCrossedGate(const FVector& From, const FVector& To) const;

	static const FName ConeTag;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FBharatRtoQuizStarted, const TArray<FName>&, QuestionIds, int32, SecondsAllowed);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FBharatRtoQuizFinished, bool, bPassed, int32, Correct, int32, Questions);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FBharatRtoCourseProgress, int32, NextGate, int32, GateCount, int32, MinorFaults, const FText&, LastFault);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FBharatRtoCourseFinished, bool, bPassed, const FText&, Reason);

/**
 * RTO licence tests of one player (DECISIONS.md D-022). On ABharatPlayerController. The server picks the questions,
 * marks the paper, watches the drive and asks Nakama for the licence (srv_licence_grant), which takes the fee receipt
 * the player bought at the counter.
 */
UCLASS(ClassGroup = (Bharat))
class BHARAT_API UBharatRtoTestComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBharatRtoTestComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Bharat|RTO")
	void ServerStartQuiz(ABharatRtoDesk* Desk, EBharatLicenceClass LicenceClass);

	/** One answer per question, 0-3, or -1 when left empty. */
	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Bharat|RTO")
	void ServerSubmitQuiz(const TArray<int32>& Answers);

	/** Starts the driving test in the vehicle the player is driving, at the first gate. */
	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Bharat|RTO")
	void ServerStartDrivingTest(ABharatRtoCourse* Course);

	/** Asks again for a licence that was earned but could not be issued (the fee receipt was missing). */
	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Bharat|RTO")
	void ServerCollectLicence(ABharatRtoDesk* Desk);

	UPROPERTY(BlueprintAssignable, Category = "Bharat|RTO") FBharatRtoQuizStarted OnQuizStarted;
	UPROPERTY(BlueprintAssignable, Category = "Bharat|RTO") FBharatRtoQuizFinished OnQuizFinished;
	UPROPERTY(BlueprintAssignable, Category = "Bharat|RTO") FBharatRtoCourseProgress OnCourseProgress;
	UPROPERTY(BlueprintAssignable, Category = "Bharat|RTO") FBharatRtoCourseFinished OnCourseFinished;

	static FText FaultText(bharat::rules::ERtoFault Fault);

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
	void HandleCrash(const FBharatCrashInfo& Crash);

	void BeginCourse(ABharatRtoCourse* Course, ABharatVehiclePawn* Vehicle);
	void AddFault(bharat::rules::ERtoFault Fault);
	void FinishCourse();
	void StopWatching();
	void GrantLicence(EBharatLicenceClass LicenceClass, bool bFull);
	void HandleLicenceAnswer(const struct FBharatRpcResult& Result, EBharatLicenceClass LicenceClass, bool bFull);
	ABharatCharacter* GetCharacter() const;
	const UDataTable* GetTable(FName TableId) const;
	bool IsAt(const AActor* Place, double RangeCm) const;

	// Quiz (server)
	TArray<FName> Paper;
	EBharatLicenceClass QuizClass = EBharatLicenceClass::None;
	double QuizStartedAt = 0.0;
	double QuizAllowedAt = 0.0;

	// Course (server)
	TWeakObjectPtr<ABharatRtoCourse> ActiveCourse;
	TWeakObjectPtr<ABharatVehiclePawn> TestVehicle;
	EBharatLicenceClass CourseClass = EBharatLicenceClass::None;
	bharat::rules::FRtoCourseConfig CourseConfig;
	bharat::rules::FRtoCourseState CourseState;
	FVector LastPosition = FVector::ZeroVector;
	float RollBackCm = 0.f;
	float FootDownSeconds = 0.f;
	bool bFootFaultGiven = false;
	bool bSignalledRight = false;
	bool bWasRunning = true;
	TMap<TWeakObjectPtr<AActor>, double> TouchedCones;
	bool bStarting = false;

	// Earned but not yet issued (server)
	EBharatLicenceClass EarnedClass = EBharatLicenceClass::None;
	bool bEarnedFull = false;
	bool bGranting = false;
};
