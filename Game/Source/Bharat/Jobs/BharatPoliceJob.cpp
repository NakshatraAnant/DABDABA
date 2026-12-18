// Copyright [Working title]. All rights reserved.

#include "Jobs/BharatPoliceJob.h"

#include "Character/BharatCharacter.h"
#include "Jobs/BharatJobSubsystem.h"
#include "Law/BharatFactionComponent.h"

#define LOCTEXT_NAMESPACE "BharatPoliceJob"

void UBharatPoliceJob::SetDuty(bool bOnDuty) const
{
	if (UBharatFactionComponent* Faction = UBharatFactionComponent::Get(GetWorker()))
	{
		Faction->SetOnDutyAuthority(bOnDuty);
	}
}

void UBharatPoliceJob::BeginShift()
{
	Super::BeginShift();
	EditState().Stage = EBharatJobStage::OnDuty;
	EditState().Instruction = LOCTEXT("OnDuty", "On duty. Patrol, answer calls and log evidence.");
	SetDuty(true);
}

void UBharatPoliceJob::TickJob(float DeltaSeconds)
{
	const int32 MinMinutes = BharatJobs::GetJobsRules(this).ShiftMinMinutesForSalary;
	if (!bSalaryReady && bharat::rules::IsSalaryEligible(NowS() - ShiftStartS, MinMinutes))
	{
		bSalaryReady = true;
		Tell(LOCTEXT("SalaryReady", "You have earned this shift's salary. It is paid when you go off duty."));
	}
}

void UBharatPoliceJob::EndShift()
{
	const double OnDutyS = NowS() - ShiftStartS;
	if (bharat::rules::IsSalaryEligible(OnDutyS, BharatJobs::GetJobsRules(this).ShiftMinMinutesForSalary))
	{
		const TSharedRef<FJsonObject> Facts = MakeShared<FJsonObject>();
		Facts->SetStringField(TEXT("kind"), TEXT("salary"));
		Facts->SetNumberField(TEXT("on_duty_s"), FMath::Min(OnDutyS, 24.0 * 3600.0));
		Report(Facts);
	}
	SetDuty(false);
	Super::EndShift();
}

#undef LOCTEXT_NAMESPACE
