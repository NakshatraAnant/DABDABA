// Copyright DABDABA. All rights reserved.

#include "Jobs/DabdabaPoliceJob.h"

#include "Character/DabdabaCharacter.h"
#include "Jobs/DabdabaJobSubsystem.h"
#include "Law/DabdabaFactionComponent.h"

#define LOCTEXT_NAMESPACE "DabdabaPoliceJob"

void UDabdabaPoliceJob::SetDuty(bool bOnDuty) const
{
	if (UDabdabaFactionComponent* Faction = UDabdabaFactionComponent::Get(GetWorker()))
	{
		Faction->SetOnDutyAuthority(bOnDuty);
	}
}

void UDabdabaPoliceJob::BeginShift()
{
	Super::BeginShift();
	EditState().Stage = EDabdabaJobStage::OnDuty;
	EditState().Instruction = LOCTEXT("OnDuty", "On duty. Patrol, answer calls and log evidence.");
	SetDuty(true);
}

void UDabdabaPoliceJob::TickJob(float DeltaSeconds)
{
	const int32 MinMinutes = DabdabaJobs::GetJobsRules(this).ShiftMinMinutesForSalary;
	if (!bSalaryReady && dabdaba::rules::IsSalaryEligible(NowS() - ShiftStartS, MinMinutes))
	{
		bSalaryReady = true;
		Tell(LOCTEXT("SalaryReady", "You have earned this shift's salary. It is paid when you go off duty."));
	}
}

void UDabdabaPoliceJob::EndShift()
{
	const double OnDutyS = NowS() - ShiftStartS;
	if (dabdaba::rules::IsSalaryEligible(OnDutyS, DabdabaJobs::GetJobsRules(this).ShiftMinMinutesForSalary))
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
