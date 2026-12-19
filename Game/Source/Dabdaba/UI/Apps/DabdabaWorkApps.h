// Jobs (board, shift and task actions), Faction (applying, duty, police desk, shared bank) and Taxi.

#pragma once

#include "CoreMinimal.h"
#include "Jobs/DabdabaJobTypes.h"
#include "Law/DabdabaArrestComponent.h"
#include "UI/DabdabaScreen.h"
#include "DabdabaWorkApps.generated.h"

UCLASS()
class DABDABA_API UDabdabaJobsApp : public UDabdabaAppScreen
{
	GENERATED_BODY()

public:
	virtual void OnShown() override;

	/** Actions that make sense for a job at a stage, in the order shown (docs/manual/WS-F.md, "Jobs"). */
	static TArray<EDabdabaJobAction> ActionsFor(FName JobId, EDabdabaJobStage Stage, bool bHasCart);

	/** Why a job is locked, from the codes job_list sends: level_3, licence_lmv, permit, faction, street_rep. */
	static FText ExplainLock(const FString& Reason, int32 UnlockLevel);

protected:
	virtual UWidget* BuildApp(const FDabdabaUI& UI) override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual FName GetAppName() const override { return TEXT("Jobs"); }

private:
	struct FOffer
	{
		FName Id;
		bool bUnlocked = false;
		FString Reason;
		int32 UnlockLevel = 0;
		int64 PayLow = 0;
		int64 PayHigh = 0;
	};

	void Act(EDabdabaJobAction Action, AActor* Target = nullptr, FName Arg = NAME_None, double Value = 0.0);
	UWidget* BuildShift(const FDabdabaUI& UI);
	UWidget* BuildMinigame(const FDabdabaUI& UI, const FDabdabaJobTaskState& Task);
	AActor* FindRepairTarget() const;
	const class ADabdabaVendorCart* FindCart() const;
	double ServerClock() const;

	UFUNCTION() void HandleJob(FName JobId);
	UFUNCTION() void HandleTask(const FDabdabaJobTaskState& State);
	UFUNCTION() void HandlePaid(const FDabdabaJobPayment& Payment);

	TArray<FOffer> Offers;
	bool bLoaded = false;
	int32 BargainPercent = 0;
	EDabdabaJobStage ShownStage = EDabdabaJobStage::Idle;
	int32 ShownQueue = -1;
	UPROPERTY() TObjectPtr<UDabdabaCanvas> Beat;
};

UCLASS()
class DABDABA_API UDabdabaFactionApp : public UDabdabaAppScreen
{
	GENERATED_BODY()

public:
	virtual void OnShown() override;

protected:
	virtual UWidget* BuildApp(const FDabdabaUI& UI) override;
	virtual void Poll() override;
	virtual FName GetAppName() const override { return TEXT("Faction"); }

private:
	struct FApplicant
	{
		FString Id;
		FString Name;
		int32 Level = 0;
		int64 Civic = 0;
		int64 Street = 0;
	};

	struct FMember
	{
		FString Id;
		FString Name;
		int32 Level = 0;
		int32 Rank = 0;
		bool bOnDuty = false;
	};

	UWidget* BuildJoin(const FDabdabaUI& UI);
	UWidget* BuildMember(const FDabdabaUI& UI);
	UWidget* BuildPolice(const FDabdabaUI& UI);
	/** The roster, with promote, demote and remove for leaders, and the log of who did what. */
	void BuildMembers(const FDabdabaUI& UI, TArray<FDabdabaItem>& Rows);
	void SetRank(const FMember& Member, int32 Rank);
	void LoadMembers();
	void LoadLog();
	void LoadApplicants();
	void MoveMoney(const TCHAR* RpcId);

	UFUNCTION() void HandleCases(const TArray<FDabdabaCaseSummary>& InCases);
	UFUNCTION() void HandleDuty(bool bOnDuty);

	TArray<FApplicant> Applicants;
	TArray<FMember> Members;
	TArray<FText> Log;
	int32 MyRank = 0;
	bool bCanManage = false;
	TArray<FDabdabaCaseSummary> Cases;
	int64 Amount = 0;
	int64 FactionBank = -1;
	uint32 Shown = 0;
};

UCLASS()
class DABDABA_API UDabdabaTaxiApp : public UDabdabaAppScreen
{
	GENERATED_BODY()

protected:
	virtual UWidget* BuildApp(const FDabdabaUI& UI) override;
	virtual void Poll() override;
	virtual FName GetAppName() const override { return TEXT("Taxi"); }

private:
	class ADabdabaCharacter* FindDriver() const;
	FString Query;
	bool bShownInAuto = false;
};
