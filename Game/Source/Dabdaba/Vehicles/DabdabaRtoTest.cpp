// Copyright DABDABA. All rights reserved.

#include "Vehicles/DabdabaRtoTest.h"

#include "Character/DabdabaCharacter.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/DabdabaComponentInjection.h"
#include "Core/DabdabaContentSubsystem.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Law/DabdabaGameplayHelpers.h"
#include "Net/DabdabaPlayerController.h"
#include "Net/DabdabaPlayerState.h"
#include "Vehicles/DabdabaTwoWheelerComponent.h"
#include "Vehicles/DabdabaVehicleDamageComponent.h"
#include "Vehicles/DabdabaVehicleDocumentsComponent.h"
#include "Vehicles/DabdabaVehicleInteractionComponent.h"

#define LOCTEXT_NAMESPACE "DabdabaRto"

DABDABA_INJECT_COMPONENT(ADabdabaPlayerController, UDabdabaRtoTestComponent, EDabdabaInjectWhere::Server);

namespace Rules = dabdaba::rules;

const FName ADabdabaRtoCourse::ConeTag(TEXT("RtoCone"));

namespace
{
	const FName QuizRow(TEXT("learner"));
}

FText ADabdabaRtoDesk::GetInteractionLabel(APawn* User) const
{
	return CanInteract(User) ? LOCTEXT("Desk", "RTO counter") : FText::GetEmpty();
}

// ------------------------------------------------------------------------------------------------- course

ADabdabaRtoCourse::ADabdabaRtoCourse()
{
	// Every machine loads it with the level; clients name it in an RPC, so it needs a stable net address.
	bReplicates = true;
	NetDormancy = DORM_Initial;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

int32 ADabdabaRtoCourse::FindCrossedGate(const FVector& From, const FVector& To) const
{
	for (int32 Index = 0; Index < Gates.Num(); ++Index)
	{
		const FTransform World = Gates[Index].Transform * GetActorTransform();
		const FVector A = World.InverseTransformPositionNoScale(From);
		const FVector B = World.InverseTransformPositionNoScale(To);
		if (A.X < 0.0 && B.X >= 0.0)
		{
			const FVector At = FMath::Lerp(A, B, A.X / (A.X - B.X));
			if (FMath::Abs(At.Y) <= Gates[Index].HalfWidthCm && FMath::Abs(At.Z) < 400.0)
			{
				return Index;
			}
		}
	}
	return INDEX_NONE;
}

// ------------------------------------------------------------------------------------------------- component

UDabdabaRtoTestComponent::UDabdabaRtoTestComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickInterval = 0.05f;
	SetIsReplicatedByDefault(true);
}

void UDabdabaRtoTestComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopWatching();
	Super::EndPlay(EndPlayReason);
}

ADabdabaCharacter* UDabdabaRtoTestComponent::GetCharacter() const
{
	const ADabdabaPlayerController* PC = Cast<ADabdabaPlayerController>(GetOwner());
	return PC ? PC->GetDabdabaCharacter() : nullptr;
}

const UDataTable* UDabdabaRtoTestComponent::GetTable(FName TableId) const
{
	const UGameInstance* GameInstance = GetWorld()->GetGameInstance();
	const UDabdabaContentSubsystem* Content = GameInstance ? GameInstance->GetSubsystem<UDabdabaContentSubsystem>() : nullptr;
	return Content ? Content->GetTable(TableId) : nullptr;
}

bool UDabdabaRtoTestComponent::IsAt(const AActor* Place, double RangeCm) const
{
	const ADabdabaCharacter* Character = GetCharacter();
	return IsValid(Place) && Character && !Character->IsDowned() && FVector::DistSquared(Place->GetActorLocation(), Character->GetActorLocation()) <= FMath::Square(RangeCm);
}

TArray<FName> UDabdabaRtoTestComponent::MakePaper(const UDataTable& Questions, int32 Count, uint64 Seed)
{
	TArray<FName> Names = Questions.GetRowNames();
	Names.Sort(FNameLexicalLess());
	TArray<FName> Picked;
	for (int Index : Rules::PickQuizQuestions(Names.Num(), Count, Seed))
	{
		Picked.Add(Names[Index]);
	}
	return Picked;
}

void UDabdabaRtoTestComponent::ServerStartQuiz_Implementation(ADabdabaRtoDesk* Desk, EDabdabaLicenceClass LicenceClass)
{
	UDabdabaVehicleInteractionComponent* Screen = GetOwner()->FindComponentByClass<UDabdabaVehicleInteractionComponent>();
	const UDataTable* Questions = GetTable(DabdabaVehicleTables::RtoQuestions);
	const UDataTable* QuizTable = GetTable(DabdabaVehicleTables::RtoQuiz);
	const FDabdabaRtoQuizRow* Quiz = QuizTable ? QuizTable->FindRow<FDabdabaRtoQuizRow>(QuizRow, TEXT("RTO")) : nullptr;
	if (!IsAt(Desk, 800.0) || !Questions || !Quiz || LicenceClass == EDabdabaLicenceClass::None || LicenceClass > EDabdabaLicenceClass::Lmv)
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now < QuizAllowedAt)
	{
		if (Screen)
		{
			Screen->Tell(FText::Format(LOCTEXT("Wait", "You can try again in {0} minutes."), FText::AsNumber(FMath::CeilToInt((QuizAllowedAt - Now) / 60.0))));
		}
		return;
	}
	Paper = MakePaper(*Questions, Quiz->QuestionsPerTest, static_cast<uint64>(FMath::Rand32()) << 32 | FMath::Rand32());
	QuizClass = LicenceClass;
	QuizStartedAt = Now;
	// Counts from the start, so leaving the paper half done is an attempt too.
	QuizAllowedAt = Now + Quiz->RetryCooldownS;
	ClientQuizStarted(Paper, Quiz->TimeLimitS);
}

void UDabdabaRtoTestComponent::ServerSubmitQuiz_Implementation(const TArray<int32>& Answers)
{
	const UDataTable* Questions = GetTable(DabdabaVehicleTables::RtoQuestions);
	const UDataTable* QuizTable = GetTable(DabdabaVehicleTables::RtoQuiz);
	const FDabdabaRtoQuizRow* Quiz = QuizTable ? QuizTable->FindRow<FDabdabaRtoQuizRow>(QuizRow, TEXT("RTO")) : nullptr;
	if (Paper.Num() == 0 || Answers.Num() != Paper.Num() || !Questions || !Quiz)
	{
		return;
	}
	std::vector<int> Given;
	std::vector<int> Correct;
	for (int32 Index = 0; Index < Paper.Num(); ++Index)
	{
		const FDabdabaRtoQuestionRow* Question = Questions->FindRow<FDabdabaRtoQuestionRow>(Paper[Index], TEXT("RTO"));
		Given.push_back(Answers[Index]);
		// A question that vanished from the table cannot be answered right or wrong by accident: -2 matches nothing.
		Correct.push_back(Question ? Question->Correct : -2);
	}
	Rules::FRtoQuizConfig Config;
	Config.QuestionsPerTest = Paper.Num();
	Config.PassCorrect = Quiz->PassCorrect;
	// A few seconds for the network, so the last tap is not lost.
	Config.TimeLimitSeconds = Quiz->TimeLimitS + 5;
	const Rules::FRtoQuizResult Result = Rules::ScoreQuiz(Given, Correct, Config, static_cast<int>(GetWorld()->GetTimeSeconds() - QuizStartedAt));
	const int32 Count = Paper.Num();
	Paper.Reset();
	ClientQuizFinished(Result.bPassed, Result.Correct, Count);
	if (Result.bPassed)
	{
		GrantLicence(QuizClass, false);
	}
}

void UDabdabaRtoTestComponent::GrantLicence(EDabdabaLicenceClass LicenceClass, bool bFull)
{
	const FString CharacterId = DabdabaGameplay::GetCharacterId(GetCharacter());
	if (CharacterId.IsEmpty() || bGranting)
	{
		return;
	}
	EarnedClass = LicenceClass;
	bEarnedFull = bFull;
	bGranting = true;
	const TSharedRef<FJsonObject> Payload = DabdabaGameplay::KeyedPayload(CharacterId);
	Payload->SetStringField(TEXT("licence_class"), FDabdabaVehicleStatics::LicenceToId(LicenceClass).ToString());
	Payload->SetStringField(TEXT("kind"), bFull ? TEXT("full") : TEXT("learner"));
	DabdabaGameplay::CallServerRpc(this, TEXT("srv_licence_grant"), Payload, FDabdabaRpcComplete::CreateWeakLambda(this, [this, LicenceClass, bFull](const FDabdabaRpcResult& Result)
	{
		HandleLicenceAnswer(Result, LicenceClass, bFull);
	}));
}

void UDabdabaRtoTestComponent::HandleLicenceAnswer(const FDabdabaRpcResult& Result, EDabdabaLicenceClass LicenceClass, bool bFull)
{
	bGranting = false;
	ADabdabaCharacter* Character = GetCharacter();
	const FText Title = LOCTEXT("Office", "RTO");
	if (Result.bOk || Result.Reason == TEXT("already_owned"))
	{
		EarnedClass = EDabdabaLicenceClass::None;
		ADabdabaPlayerState* State = DabdabaGameplay::GetDabdabaPlayerState(Character);
		if (State && bFull && !State->GetProfile().Licences.Contains(LicenceClass))
		{
			FDabdabaPlayerProfile Profile = State->GetProfile();
			Profile.Licences.Add(LicenceClass);
			State->SetProfile(Profile);
		}
		if (const ADabdabaVehiclePawn* Vehicle = Character ? Cast<ADabdabaVehiclePawn>(Character->GetCurrentVehicle()) : nullptr)
		{
			Vehicle->GetDocuments()->Invalidate();
		}
		DabdabaGameplay::Notify(Character, TEXT("kaagaz"), Title, bFull ? LOCTEXT("Full", "Your driving licence is ready. Drive safely.") : LOCTEXT("Learner", "Your learner's licence is ready. Fit an L plate and take no passengers."));
		return;
	}
	if (Result.Reason == TEXT("nothing_due"))
	{
		DabdabaGameplay::Notify(Character, TEXT("kaagaz"), Title, LOCTEXT("NoPass", "There is no test result waiting for you."));
	}
	else if (Result.Reason == TEXT("insufficient_items"))
	{
		DabdabaGameplay::Notify(Character, TEXT("kaagaz"), Title, LOCTEXT("NoReceipt", "You passed the test. Pay the licence fee at the RTO counter, then collect your licence there."));
	}
	else if (Result.Reason == TEXT("licence_suspended"))
	{
		DabdabaGameplay::Notify(Character, TEXT("kaagaz"), Title, LOCTEXT("Suspended", "Your licence is suspended. Come back when the suspension ends."));
	}
	else
	{
		DabdabaGameplay::Notify(Character, TEXT("kaagaz"), Title, LOCTEXT("Later", "The office computer is down. Your result is kept; collect the licence later."));
	}
}

void UDabdabaRtoTestComponent::ServerCollectLicence_Implementation(ADabdabaRtoDesk* Desk)
{
	const FString CharacterId = DabdabaGameplay::GetCharacterId(GetCharacter());
	if (!IsAt(Desk, 800.0) || CharacterId.IsEmpty() || bGranting)
	{
		return;
	}
	if (EarnedClass != EDabdabaLicenceClass::None)
	{
		GrantLicence(EarnedClass, bEarnedFull);
		return;
	}
	// Passed on an earlier visit: Nakama remembers the test.
	bGranting = true;
	DabdabaGameplay::CallServerRpc(this, TEXT("srv_licence_collect"), DabdabaGameplay::KeyedPayload(CharacterId), FDabdabaRpcComplete::CreateWeakLambda(this, [this](const FDabdabaRpcResult& Result)
	{
		FString ClassId;
		FString Kind;
		if (Result.bOk && Result.Payload.IsValid())
		{
			Result.Payload->TryGetStringField(TEXT("licence_class"), ClassId);
			Result.Payload->TryGetStringField(TEXT("kind"), Kind);
		}
		HandleLicenceAnswer(Result, FDabdabaVehicleStatics::LicenceFromId(ClassId), Kind == TEXT("full"));
	}));
}

// ------------------------------------------------------------------------------------------------- driving test

void UDabdabaRtoTestComponent::ServerStartDrivingTest_Implementation(ADabdabaRtoCourse* Course)
{
	ADabdabaCharacter* Character = GetCharacter();
	ADabdabaVehiclePawn* Vehicle = DabdabaGameplay::GetDrivenVehicle(Character);
	UDabdabaVehicleInteractionComponent* Screen = GetOwner()->FindComponentByClass<UDabdabaVehicleInteractionComponent>();
	const UDataTable* Courses = GetTable(DabdabaVehicleTables::RtoCourses);
	const FDabdabaRtoCourseRow* Row = Courses && IsValid(Course) ? Courses->FindRow<FDabdabaRtoCourseRow>(Course->CourseId, TEXT("RTO")) : nullptr;
	const FDabdabaVehicleRow* VehicleRow = Vehicle ? Vehicle->GetRow() : nullptr;
	if (!Row || !Screen || bStarting || ActiveCourse.IsValid() || Course->Gates.Num() == 0)
	{
		return;
	}
	if (!VehicleRow || VehicleRow->Licence != Row->Licence)
	{
		Screen->Tell(LOCTEXT("WrongVehicle", "Bring a vehicle of the class you are being tested for."));
		return;
	}
	if (FVector::Dist2D(Vehicle->GetActorLocation(), Course->GetActorLocation()) > Course->RadiusCm || Vehicle->GetSpeedKmh() > 5.f)
	{
		Screen->Tell(LOCTEXT("AtStart", "Stop at the start line first."));
		return;
	}
	if (Vehicle->GetPassengers().Num() > 0)
	{
		Screen->Tell(LOCTEXT("Alone", "You take the test alone."));
		return;
	}
	bStarting = true;
	const TWeakObjectPtr<ADabdabaRtoCourse> WeakCourse = Course;
	const TWeakObjectPtr<ADabdabaVehiclePawn> WeakVehicle = Vehicle;
	const EDabdabaLicenceClass Class = FDabdabaVehicleStatics::LicenceFromId(Row->Licence);
	const FString FeeItem = Row->FeeItem;
	Vehicle->GetDocuments()->Invalidate();
	Vehicle->GetDocuments()->RequestDocuments(Character, FDabdabaDocumentsReady::CreateWeakLambda(this, [this, WeakCourse, WeakVehicle, Class, FeeItem](const FDabdabaVehicleDocuments& Papers)
	{
		UDabdabaVehicleInteractionComponent* Out = GetOwner()->FindComponentByClass<UDabdabaVehicleInteractionComponent>();
		if (!Papers.bKnown || Papers.bLicenceSuspended || !Papers.LearnerLicences.Contains(Class))
		{
			bStarting = false;
			if (Out)
			{
				Out->Tell(!Papers.bKnown ? LOCTEXT("Busy", "The office computer is down. Try again in a moment.") : LOCTEXT("NeedLearner", "Pass the learner's test for this class first."));
			}
			return;
		}
		// The fee was paid at the counter; the test uses up its receipt.
		const TSharedRef<FJsonObject> Payload = DabdabaGameplay::KeyedPayload(DabdabaGameplay::GetCharacterId(GetCharacter()));
		Payload->SetStringField(TEXT("item_id"), FeeItem);
		Payload->SetNumberField(TEXT("quantity"), 1);
		DabdabaGameplay::CallServerRpc(this, TEXT("srv_item_consume"), Payload, FDabdabaRpcComplete::CreateWeakLambda(this, [this, WeakCourse, WeakVehicle, Class](const FDabdabaRpcResult& Result)
		{
			bStarting = false;
			if (Result.bOk && WeakCourse.IsValid() && WeakVehicle.IsValid() && WeakVehicle->GetDriver() == GetCharacter())
			{
				CourseClass = Class;
				BeginCourse(WeakCourse.Get(), WeakVehicle.Get());
			}
			else if (UDabdabaVehicleInteractionComponent* Screen2 = GetOwner()->FindComponentByClass<UDabdabaVehicleInteractionComponent>())
			{
				Screen2->Tell(LOCTEXT("PayFee", "Pay the driving test fee at the RTO counter first."));
			}
		}));
	}));
}

void UDabdabaRtoTestComponent::BeginCourse(ADabdabaRtoCourse* Course, ADabdabaVehiclePawn* Vehicle)
{
	const UDataTable* Courses = GetTable(DabdabaVehicleTables::RtoCourses);
	const FDabdabaRtoCourseRow* Row = Courses ? Courses->FindRow<FDabdabaRtoCourseRow>(Course->CourseId, TEXT("RTO")) : nullptr;
	if (!Row)
	{
		return;
	}
	ActiveCourse = Course;
	TestVehicle = Vehicle;
	CourseConfig = Row->ToConfig();
	CourseState = Rules::FRtoCourseState();
	CourseState.GateCount = Course->Gates.Num();
	LastPosition = Vehicle->GetActorLocation();
	RollBackCm = 0.f;
	FootDownSeconds = 0.f;
	bFootFaultGiven = false;
	bSignalledRight = false;
	bWasRunning = true;
	TouchedCones.Reset();
	Vehicle->GetMesh()->OnComponentHit.AddUniqueDynamic(this, &UDabdabaRtoTestComponent::HandleVehicleHit);
	Vehicle->OnCrash.AddUniqueDynamic(this, &UDabdabaRtoTestComponent::HandleCrash);
	SetComponentTickEnabled(true);
	ClientCourseProgress(0, CourseState.GateCount, 0, FText::GetEmpty());
}

void UDabdabaRtoTestComponent::StopWatching()
{
	if (ADabdabaVehiclePawn* Vehicle = TestVehicle.Get())
	{
		Vehicle->GetMesh()->OnComponentHit.RemoveDynamic(this, &UDabdabaRtoTestComponent::HandleVehicleHit);
		Vehicle->OnCrash.RemoveDynamic(this, &UDabdabaRtoTestComponent::HandleCrash);
	}
	ActiveCourse.Reset();
	TestVehicle.Reset();
	SetComponentTickEnabled(false);
}

void UDabdabaRtoTestComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const ADabdabaRtoCourse* Course = ActiveCourse.Get();
	ADabdabaVehiclePawn* Vehicle = TestVehicle.Get();
	if (!Course || !Vehicle)
	{
		if (!ActiveCourse.IsExplicitlyNull())
		{
			StopWatching();
			ClientCourseFinished(false, LOCTEXT("Cancelled", "The test was cancelled."));
		}
		return;
	}
	const FVector Position = Vehicle->GetActorLocation();
	const double Forward = FVector::DotProduct(Vehicle->GetVelocity(), Vehicle->GetActorForwardVector());
	Rules::TickCourse(CourseState, DeltaTime, Vehicle->GetSpeedKmh(), CourseConfig);

	if (Vehicle->GetTwoWheeler()->IsFallen() || Vehicle->IsTippedOver())
	{
		AddFault(Rules::ERtoFault::Fall);
	}
	else if (Vehicle->GetDriver() != GetCharacter() || FVector::Dist2D(Position, Course->GetActorLocation()) > Course->RadiusCm)
	{
		AddFault(Rules::ERtoFault::LeftCourse);
	}
	const bool bRunning = !Vehicle->IsBrokenDown();
	if (bWasRunning && !bRunning)
	{
		AddFault(Rules::ERtoFault::Stall);
	}
	bWasRunning = bRunning;

	if (Course->Gates.IsValidIndex(CourseState.NextGate) && CourseState.Outcome == Rules::ERtoOutcome::InProgress)
	{
		const FDabdabaRtoGate& Next = Course->Gates[CourseState.NextGate];
		bSignalledRight |= Next.RequiredIndicator != EDabdabaIndicator::Off && Vehicle->GetIndicator() == Next.RequiredIndicator;
		if (Next.bHillStart && Forward < -5.0)
		{
			const float Before = RollBackCm;
			RollBackCm += static_cast<float>(-Forward * DeltaTime);
			if (Before < 50.f && RollBackCm >= 50.f)
			{
				AddFault(Rules::ERtoFault::RollBack);
			}
		}
		// Standing at the start line with a foot down is fine; a foot on the road on the way is not.
		FootDownSeconds = Next.bNoFootDown && CourseState.NextGate > 0 && Vehicle->GetTwoWheeler()->IsFootDown() ? FootDownSeconds + DeltaTime : 0.f;
		if (FootDownSeconds > 0.4f && !bFootFaultGiven)
		{
			bFootFaultGiven = true;
			AddFault(Rules::ERtoFault::FootDown);
		}
		const int32 Crossed = Course->FindCrossedGate(LastPosition, Position);
		if (Crossed != INDEX_NONE && CourseState.Outcome == Rules::ERtoOutcome::InProgress)
		{
			if (Crossed == CourseState.NextGate)
			{
				if (Next.RequiredIndicator != EDabdabaIndicator::Off && !bSignalledRight)
				{
					AddFault(Rules::ERtoFault::NoIndicator);
				}
				RollBackCm = 0.f;
				bFootFaultGiven = false;
				bSignalledRight = false;
			}
			Rules::PassGate(CourseState, Crossed, CourseConfig);
			ClientCourseProgress(CourseState.NextGate, CourseState.GateCount, CourseState.MinorFaults, FText::GetEmpty());
		}
	}
	LastPosition = Position;
	if (CourseState.Outcome != Rules::ERtoOutcome::InProgress)
	{
		FinishCourse();
	}
}

void UDabdabaRtoTestComponent::AddFault(Rules::ERtoFault Fault)
{
	if (CourseState.Outcome == Rules::ERtoOutcome::InProgress)
	{
		Rules::RecordFault(CourseState, Fault, CourseConfig);
		ClientCourseProgress(CourseState.NextGate, CourseState.GateCount, CourseState.MinorFaults, FaultText(Fault));
	}
}

void UDabdabaRtoTestComponent::FinishCourse()
{
	const bool bPassed = CourseState.Outcome == Rules::ERtoOutcome::Passed;
	const FText Reason = bPassed ? LOCTEXT("Passed", "You passed the driving test.") : FaultText(CourseState.FailingFault);
	StopWatching();
	ClientCourseFinished(bPassed, Reason);
	if (bPassed)
	{
		GrantLicence(CourseClass, true);
	}
}

void UDabdabaRtoTestComponent::HandleVehicleHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit)
{
	if (!OtherActor || !OtherActor->ActorHasTag(ADabdabaRtoCourse::ConeTag))
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	const double* Last = TouchedCones.Find(OtherActor);
	if (!Last || Now - *Last > 3.0)
	{
		TouchedCones.Add(OtherActor, Now);
		AddFault(Rules::ERtoFault::ConeTouched);
	}
}

void UDabdabaRtoTestComponent::HandleCrash(const FDabdabaCrashInfo& Crash)
{
	const AActor* Other = Crash.OtherActor.Get();
	if (!Other || !Other->ActorHasTag(ADabdabaRtoCourse::ConeTag))
	{
		AddFault(Rules::ERtoFault::Collision);
	}
}

FText UDabdabaRtoTestComponent::FaultText(Rules::ERtoFault Fault)
{
	switch (Fault)
	{
	case Rules::ERtoFault::Overspeed: return LOCTEXT("FOverspeed", "Too fast for the test track.");
	case Rules::ERtoFault::ConeTouched: return LOCTEXT("FCone", "You touched a cone.");
	case Rules::ERtoFault::FootDown: return LOCTEXT("FFoot", "You put a foot down.");
	case Rules::ERtoFault::RollBack: return LOCTEXT("FRoll", "You rolled back on the slope.");
	case Rules::ERtoFault::NoIndicator: return LOCTEXT("FIndicator", "You did not signal the turn.");
	case Rules::ERtoFault::MissedGate: return LOCTEXT("FGate", "You missed a gate.");
	case Rules::ERtoFault::Collision: return LOCTEXT("FCollision", "You hit something.");
	case Rules::ERtoFault::Fall: return LOCTEXT("FFall", "You fell.");
	case Rules::ERtoFault::Stall: return LOCTEXT("FStall", "The engine stopped.");
	case Rules::ERtoFault::LeftCourse: return LOCTEXT("FLeft", "You left the test track.");
	case Rules::ERtoFault::TimeOut: return LOCTEXT("FTime", "You ran out of time.");
	default: return LOCTEXT("FOther", "You did not pass.");
	}
}

void UDabdabaRtoTestComponent::ClientQuizStarted_Implementation(const TArray<FName>& QuestionIds, int32 SecondsAllowed)
{
	OnQuizStarted.Broadcast(QuestionIds, SecondsAllowed);
}

void UDabdabaRtoTestComponent::ClientQuizFinished_Implementation(bool bPassed, int32 Correct, int32 Questions)
{
	OnQuizFinished.Broadcast(bPassed, Correct, Questions);
}

void UDabdabaRtoTestComponent::ClientCourseProgress_Implementation(int32 NextGate, int32 GateCount, int32 MinorFaults, const FText& LastFault)
{
	OnCourseProgress.Broadcast(NextGate, GateCount, MinorFaults, LastFault);
}

void UDabdabaRtoTestComponent::ClientCourseFinished_Implementation(bool bPassed, const FText& Reason)
{
	OnCourseFinished.Broadcast(bPassed, Reason);
}

#if DABDABA_WITH_DEBUG_COMMANDS
static FAutoConsoleCommandWithWorldAndArgs GDabdabaRtoPaperCommand(
	TEXT("Dabdaba.Vehicles.RtoPaper"),
	TEXT("Dabdaba.Vehicles.RtoPaper <seed>: prints the learner's paper of a seed with its answers."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
		const UDabdabaContentSubsystem* Content = GameInstance ? GameInstance->GetSubsystem<UDabdabaContentSubsystem>() : nullptr;
		const UDataTable* Questions = Content ? Content->GetTable(DabdabaVehicleTables::RtoQuestions) : nullptr;
		if (!Questions)
		{
			UE_LOG(LogDabdabaVehicles, Warning, TEXT("RtoQuestions is not loaded"));
			return;
		}
		for (const FName& Id : UDabdabaRtoTestComponent::MakePaper(*Questions, 15, Args.Num() > 0 ? FCString::Strtoui64(*Args[0], nullptr, 10) : 1))
		{
			const FDabdabaRtoQuestionRow* Question = Questions->FindRow<FDabdabaRtoQuestionRow>(Id, TEXT("RTO"));
			UE_LOG(LogDabdabaVehicles, Display, TEXT("%s %s -> %d"), *Id.ToString(), *Question->TextEn, Question->Correct);
		}
	}));
#endif

#undef LOCTEXT_NAMESPACE
