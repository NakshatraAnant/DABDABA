// Copyright [Working title]. All rights reserved.

#include "Vehicles/BharatRtoTest.h"

#include "Character/BharatCharacter.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/BharatComponentInjection.h"
#include "Core/BharatContentSubsystem.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Law/BharatGameplayHelpers.h"
#include "Net/BharatPlayerController.h"
#include "Net/BharatPlayerState.h"
#include "Vehicles/BharatTwoWheelerComponent.h"
#include "Vehicles/BharatVehicleDamageComponent.h"
#include "Vehicles/BharatVehicleDocumentsComponent.h"
#include "Vehicles/BharatVehicleInteractionComponent.h"

#define LOCTEXT_NAMESPACE "BharatRto"

BHARAT_INJECT_COMPONENT(ABharatPlayerController, UBharatRtoTestComponent, EBharatInjectWhere::Server);

namespace Rules = bharat::rules;

const FName ABharatRtoCourse::ConeTag(TEXT("RtoCone"));

namespace
{
	const FName QuizRow(TEXT("learner"));
}

FText ABharatRtoDesk::GetInteractionLabel(APawn* User) const
{
	return CanInteract(User) ? LOCTEXT("Desk", "RTO counter") : FText::GetEmpty();
}

// ------------------------------------------------------------------------------------------------- course

ABharatRtoCourse::ABharatRtoCourse()
{
	// Every machine loads it with the level; clients name it in an RPC, so it needs a stable net address.
	bReplicates = true;
	NetDormancy = DORM_Initial;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

int32 ABharatRtoCourse::FindCrossedGate(const FVector& From, const FVector& To) const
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

UBharatRtoTestComponent::UBharatRtoTestComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickInterval = 0.05f;
	SetIsReplicatedByDefault(true);
}

void UBharatRtoTestComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopWatching();
	Super::EndPlay(EndPlayReason);
}

ABharatCharacter* UBharatRtoTestComponent::GetCharacter() const
{
	const ABharatPlayerController* PC = Cast<ABharatPlayerController>(GetOwner());
	return PC ? PC->GetBharatCharacter() : nullptr;
}

const UDataTable* UBharatRtoTestComponent::GetTable(FName TableId) const
{
	const UGameInstance* GameInstance = GetWorld()->GetGameInstance();
	const UBharatContentSubsystem* Content = GameInstance ? GameInstance->GetSubsystem<UBharatContentSubsystem>() : nullptr;
	return Content ? Content->GetTable(TableId) : nullptr;
}

bool UBharatRtoTestComponent::IsAt(const AActor* Place, double RangeCm) const
{
	const ABharatCharacter* Character = GetCharacter();
	return IsValid(Place) && Character && !Character->IsDowned() && FVector::DistSquared(Place->GetActorLocation(), Character->GetActorLocation()) <= FMath::Square(RangeCm);
}

TArray<FName> UBharatRtoTestComponent::MakePaper(const UDataTable& Questions, int32 Count, uint64 Seed)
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

void UBharatRtoTestComponent::ServerStartQuiz_Implementation(ABharatRtoDesk* Desk, EBharatLicenceClass LicenceClass)
{
	UBharatVehicleInteractionComponent* Screen = GetOwner()->FindComponentByClass<UBharatVehicleInteractionComponent>();
	const UDataTable* Questions = GetTable(BharatVehicleTables::RtoQuestions);
	const UDataTable* QuizTable = GetTable(BharatVehicleTables::RtoQuiz);
	const FBharatRtoQuizRow* Quiz = QuizTable ? QuizTable->FindRow<FBharatRtoQuizRow>(QuizRow, TEXT("RTO")) : nullptr;
	if (!IsAt(Desk, 800.0) || !Questions || !Quiz || LicenceClass == EBharatLicenceClass::None || LicenceClass > EBharatLicenceClass::Lmv)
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

void UBharatRtoTestComponent::ServerSubmitQuiz_Implementation(const TArray<int32>& Answers)
{
	const UDataTable* Questions = GetTable(BharatVehicleTables::RtoQuestions);
	const UDataTable* QuizTable = GetTable(BharatVehicleTables::RtoQuiz);
	const FBharatRtoQuizRow* Quiz = QuizTable ? QuizTable->FindRow<FBharatRtoQuizRow>(QuizRow, TEXT("RTO")) : nullptr;
	if (Paper.Num() == 0 || Answers.Num() != Paper.Num() || !Questions || !Quiz)
	{
		return;
	}
	std::vector<int> Given;
	std::vector<int> Correct;
	for (int32 Index = 0; Index < Paper.Num(); ++Index)
	{
		const FBharatRtoQuestionRow* Question = Questions->FindRow<FBharatRtoQuestionRow>(Paper[Index], TEXT("RTO"));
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

void UBharatRtoTestComponent::GrantLicence(EBharatLicenceClass LicenceClass, bool bFull)
{
	const FString CharacterId = BharatGameplay::GetCharacterId(GetCharacter());
	if (CharacterId.IsEmpty() || bGranting)
	{
		return;
	}
	EarnedClass = LicenceClass;
	bEarnedFull = bFull;
	bGranting = true;
	const TSharedRef<FJsonObject> Payload = BharatGameplay::KeyedPayload(CharacterId);
	Payload->SetStringField(TEXT("licence_class"), FBharatVehicleStatics::LicenceToId(LicenceClass).ToString());
	Payload->SetStringField(TEXT("kind"), bFull ? TEXT("full") : TEXT("learner"));
	BharatGameplay::CallServerRpc(this, TEXT("srv_licence_grant"), Payload, FBharatRpcComplete::CreateWeakLambda(this, [this, LicenceClass, bFull](const FBharatRpcResult& Result)
	{
		HandleLicenceAnswer(Result, LicenceClass, bFull);
	}));
}

void UBharatRtoTestComponent::HandleLicenceAnswer(const FBharatRpcResult& Result, EBharatLicenceClass LicenceClass, bool bFull)
{
	bGranting = false;
	ABharatCharacter* Character = GetCharacter();
	const FText Title = LOCTEXT("Office", "RTO");
	if (Result.bOk || Result.Reason == TEXT("already_owned"))
	{
		EarnedClass = EBharatLicenceClass::None;
		ABharatPlayerState* State = BharatGameplay::GetBharatPlayerState(Character);
		if (State && bFull && !State->GetProfile().Licences.Contains(LicenceClass))
		{
			FBharatPlayerProfile Profile = State->GetProfile();
			Profile.Licences.Add(LicenceClass);
			State->SetProfile(Profile);
		}
		if (const ABharatVehiclePawn* Vehicle = Character ? Cast<ABharatVehiclePawn>(Character->GetCurrentVehicle()) : nullptr)
		{
			Vehicle->GetDocuments()->Invalidate();
		}
		BharatGameplay::Notify(Character, TEXT("kaagaz"), Title, bFull ? LOCTEXT("Full", "Your driving licence is ready. Drive safely.") : LOCTEXT("Learner", "Your learner's licence is ready. Fit an L plate and take no passengers."));
		return;
	}
	if (Result.Reason == TEXT("nothing_due"))
	{
		BharatGameplay::Notify(Character, TEXT("kaagaz"), Title, LOCTEXT("NoPass", "There is no test result waiting for you."));
	}
	else if (Result.Reason == TEXT("insufficient_items"))
	{
		BharatGameplay::Notify(Character, TEXT("kaagaz"), Title, LOCTEXT("NoReceipt", "You passed the test. Pay the licence fee at the RTO counter, then collect your licence there."));
	}
	else if (Result.Reason == TEXT("licence_suspended"))
	{
		BharatGameplay::Notify(Character, TEXT("kaagaz"), Title, LOCTEXT("Suspended", "Your licence is suspended. Come back when the suspension ends."));
	}
	else
	{
		BharatGameplay::Notify(Character, TEXT("kaagaz"), Title, LOCTEXT("Later", "The office computer is down. Your result is kept; collect the licence later."));
	}
}

void UBharatRtoTestComponent::ServerCollectLicence_Implementation(ABharatRtoDesk* Desk)
{
	const FString CharacterId = BharatGameplay::GetCharacterId(GetCharacter());
	if (!IsAt(Desk, 800.0) || CharacterId.IsEmpty() || bGranting)
	{
		return;
	}
	if (EarnedClass != EBharatLicenceClass::None)
	{
		GrantLicence(EarnedClass, bEarnedFull);
		return;
	}
	// Passed on an earlier visit: Nakama remembers the test.
	bGranting = true;
	BharatGameplay::CallServerRpc(this, TEXT("srv_licence_collect"), BharatGameplay::KeyedPayload(CharacterId), FBharatRpcComplete::CreateWeakLambda(this, [this](const FBharatRpcResult& Result)
	{
		FString ClassId;
		FString Kind;
		if (Result.bOk && Result.Payload.IsValid())
		{
			Result.Payload->TryGetStringField(TEXT("licence_class"), ClassId);
			Result.Payload->TryGetStringField(TEXT("kind"), Kind);
		}
		HandleLicenceAnswer(Result, FBharatVehicleStatics::LicenceFromId(ClassId), Kind == TEXT("full"));
	}));
}

// ------------------------------------------------------------------------------------------------- driving test

void UBharatRtoTestComponent::ServerStartDrivingTest_Implementation(ABharatRtoCourse* Course)
{
	ABharatCharacter* Character = GetCharacter();
	ABharatVehiclePawn* Vehicle = BharatGameplay::GetDrivenVehicle(Character);
	UBharatVehicleInteractionComponent* Screen = GetOwner()->FindComponentByClass<UBharatVehicleInteractionComponent>();
	const UDataTable* Courses = GetTable(BharatVehicleTables::RtoCourses);
	const FBharatRtoCourseRow* Row = Courses && IsValid(Course) ? Courses->FindRow<FBharatRtoCourseRow>(Course->CourseId, TEXT("RTO")) : nullptr;
	const FBharatVehicleRow* VehicleRow = Vehicle ? Vehicle->GetRow() : nullptr;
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
	const TWeakObjectPtr<ABharatRtoCourse> WeakCourse = Course;
	const TWeakObjectPtr<ABharatVehiclePawn> WeakVehicle = Vehicle;
	const EBharatLicenceClass Class = FBharatVehicleStatics::LicenceFromId(Row->Licence);
	const FString FeeItem = Row->FeeItem;
	Vehicle->GetDocuments()->Invalidate();
	Vehicle->GetDocuments()->RequestDocuments(Character, FBharatDocumentsReady::CreateWeakLambda(this, [this, WeakCourse, WeakVehicle, Class, FeeItem](const FBharatVehicleDocuments& Papers)
	{
		UBharatVehicleInteractionComponent* Out = GetOwner()->FindComponentByClass<UBharatVehicleInteractionComponent>();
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
		const TSharedRef<FJsonObject> Payload = BharatGameplay::KeyedPayload(BharatGameplay::GetCharacterId(GetCharacter()));
		Payload->SetStringField(TEXT("item_id"), FeeItem);
		Payload->SetNumberField(TEXT("quantity"), 1);
		BharatGameplay::CallServerRpc(this, TEXT("srv_item_consume"), Payload, FBharatRpcComplete::CreateWeakLambda(this, [this, WeakCourse, WeakVehicle, Class](const FBharatRpcResult& Result)
		{
			bStarting = false;
			if (Result.bOk && WeakCourse.IsValid() && WeakVehicle.IsValid() && WeakVehicle->GetDriver() == GetCharacter())
			{
				CourseClass = Class;
				BeginCourse(WeakCourse.Get(), WeakVehicle.Get());
			}
			else if (UBharatVehicleInteractionComponent* Screen2 = GetOwner()->FindComponentByClass<UBharatVehicleInteractionComponent>())
			{
				Screen2->Tell(LOCTEXT("PayFee", "Pay the driving test fee at the RTO counter first."));
			}
		}));
	}));
}

void UBharatRtoTestComponent::BeginCourse(ABharatRtoCourse* Course, ABharatVehiclePawn* Vehicle)
{
	const UDataTable* Courses = GetTable(BharatVehicleTables::RtoCourses);
	const FBharatRtoCourseRow* Row = Courses ? Courses->FindRow<FBharatRtoCourseRow>(Course->CourseId, TEXT("RTO")) : nullptr;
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
	Vehicle->GetMesh()->OnComponentHit.AddUniqueDynamic(this, &UBharatRtoTestComponent::HandleVehicleHit);
	Vehicle->OnCrash.AddUniqueDynamic(this, &UBharatRtoTestComponent::HandleCrash);
	SetComponentTickEnabled(true);
	ClientCourseProgress(0, CourseState.GateCount, 0, FText::GetEmpty());
}

void UBharatRtoTestComponent::StopWatching()
{
	if (ABharatVehiclePawn* Vehicle = TestVehicle.Get())
	{
		Vehicle->GetMesh()->OnComponentHit.RemoveDynamic(this, &UBharatRtoTestComponent::HandleVehicleHit);
		Vehicle->OnCrash.RemoveDynamic(this, &UBharatRtoTestComponent::HandleCrash);
	}
	ActiveCourse.Reset();
	TestVehicle.Reset();
	SetComponentTickEnabled(false);
}

void UBharatRtoTestComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const ABharatRtoCourse* Course = ActiveCourse.Get();
	ABharatVehiclePawn* Vehicle = TestVehicle.Get();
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
		const FBharatRtoGate& Next = Course->Gates[CourseState.NextGate];
		bSignalledRight |= Next.RequiredIndicator != EBharatIndicator::Off && Vehicle->GetIndicator() == Next.RequiredIndicator;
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
				if (Next.RequiredIndicator != EBharatIndicator::Off && !bSignalledRight)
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

void UBharatRtoTestComponent::AddFault(Rules::ERtoFault Fault)
{
	if (CourseState.Outcome == Rules::ERtoOutcome::InProgress)
	{
		Rules::RecordFault(CourseState, Fault, CourseConfig);
		ClientCourseProgress(CourseState.NextGate, CourseState.GateCount, CourseState.MinorFaults, FaultText(Fault));
	}
}

void UBharatRtoTestComponent::FinishCourse()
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

void UBharatRtoTestComponent::HandleVehicleHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit)
{
	if (!OtherActor || !OtherActor->ActorHasTag(ABharatRtoCourse::ConeTag))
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

void UBharatRtoTestComponent::HandleCrash(const FBharatCrashInfo& Crash)
{
	const AActor* Other = Crash.OtherActor.Get();
	if (!Other || !Other->ActorHasTag(ABharatRtoCourse::ConeTag))
	{
		AddFault(Rules::ERtoFault::Collision);
	}
}

FText UBharatRtoTestComponent::FaultText(Rules::ERtoFault Fault)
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

void UBharatRtoTestComponent::ClientQuizStarted_Implementation(const TArray<FName>& QuestionIds, int32 SecondsAllowed)
{
	OnQuizStarted.Broadcast(QuestionIds, SecondsAllowed);
}

void UBharatRtoTestComponent::ClientQuizFinished_Implementation(bool bPassed, int32 Correct, int32 Questions)
{
	OnQuizFinished.Broadcast(bPassed, Correct, Questions);
}

void UBharatRtoTestComponent::ClientCourseProgress_Implementation(int32 NextGate, int32 GateCount, int32 MinorFaults, const FText& LastFault)
{
	OnCourseProgress.Broadcast(NextGate, GateCount, MinorFaults, LastFault);
}

void UBharatRtoTestComponent::ClientCourseFinished_Implementation(bool bPassed, const FText& Reason)
{
	OnCourseFinished.Broadcast(bPassed, Reason);
}

#if BHARAT_WITH_DEBUG_COMMANDS
static FAutoConsoleCommandWithWorldAndArgs GBharatRtoPaperCommand(
	TEXT("Bharat.Vehicles.RtoPaper"),
	TEXT("Bharat.Vehicles.RtoPaper <seed>: prints the learner's paper of a seed with its answers."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
		const UBharatContentSubsystem* Content = GameInstance ? GameInstance->GetSubsystem<UBharatContentSubsystem>() : nullptr;
		const UDataTable* Questions = Content ? Content->GetTable(BharatVehicleTables::RtoQuestions) : nullptr;
		if (!Questions)
		{
			UE_LOG(LogBharatVehicles, Warning, TEXT("RtoQuestions is not loaded"));
			return;
		}
		for (const FName& Id : UBharatRtoTestComponent::MakePaper(*Questions, 15, Args.Num() > 0 ? FCString::Strtoui64(*Args[0], nullptr, 10) : 1))
		{
			const FBharatRtoQuestionRow* Question = Questions->FindRow<FBharatRtoQuestionRow>(Id, TEXT("RTO"));
			UE_LOG(LogBharatVehicles, Display, TEXT("%s %s -> %d"), *Id.ToString(), *Question->TextEn, Question->Correct);
		}
	}));
#endif

#undef LOCTEXT_NAMESPACE
