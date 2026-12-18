// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Law/BharatLawTypes.h"

#include "BharatArrestComponent.generated.h"

class ABharatEvidenceActor;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBharatCuffedChanged, bool, bCuffed);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBharatCasesReceived, const TArray<FBharatCaseSummary>&, Cases);

/** Why an arrest action was refused; shown on the officer's HUD. */
UENUM(BlueprintType)
enum class EBharatArrestBlock : uint8
{
	None,
	NotPolice,
	NoTarget,
	OutOfRange,
	NotWanted,
	AlreadyCuffed,
	NotCuffed,
	NotAtLockup,
	Busy,
	NotCompliant
};

/**
 * Arrest flow on every character (docs/01_Game_design.md "Arrest and court"): hands up, cuffing, frisking, escorting
 * and booking at the lock-up, plus the police actions on evidence (collect casings, dust vehicles, request warrants).
 * The officer's client sends requests; the server checks duty, range, FIR or warrant and does the work. NPC police
 * call the Authority* functions directly.
 */
UCLASS(ClassGroup = (Bharat), meta = (BlueprintSpawnableComponent))
class BHARAT_API UBharatArrestComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBharatArrestComponent();

	static UBharatArrestComponent* Get(const AActor* Actor);

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UFUNCTION(BlueprintPure, Category = "Bharat|Arrest") bool IsCuffed() const { return bCuffed; }
	UFUNCTION(BlueprintPure, Category = "Bharat|Arrest") bool IsHandsUp() const { return bHandsUp; }
	UFUNCTION(BlueprintPure, Category = "Bharat|Arrest") APawn* GetEscortedBy() const { return EscortedBy; }
	UFUNCTION(BlueprintPure, Category = "Bharat|Arrest") bool IsJailed() const { return JailReleaseUnix > 0; }
	/** Unix second of release while jailed (owner only), 0 when free. */
	UFUNCTION(BlueprintPure, Category = "Bharat|Arrest") int64 GetJailReleaseUnix() const { return JailReleaseUnix; }

	// ---- Requests from the owning client

	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Bharat|Arrest") void ServerSetHandsUp(bool bUp);
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Bharat|Arrest") void ServerCuff(APawn* Target);
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Bharat|Arrest") void ServerUncuff(APawn* Target);
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Bharat|Arrest") void ServerToggleEscort(APawn* Target);
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Bharat|Arrest") void ServerFrisk(APawn* Target);
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Bharat|Arrest") void ServerBook(APawn* Target);
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Bharat|Arrest") void ServerCollectEvidence(ABharatEvidenceActor* Item);
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Bharat|Arrest") void ServerDustVehicle(AActor* Vehicle);
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Bharat|Arrest") void ServerRequestWarrant(const FString& CaseId);
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Bharat|Arrest") void ServerRequestCases();
	/** The jailed player pays bail (srv_bail_pay prices it from the record's FIR level). */
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Bharat|Arrest") void ServerPayBail();

	UFUNCTION(Client, Reliable) void ClientReceiveCases(const TArray<FBharatCaseSummary>& Cases);

	// ---- Server logic (also used by NPC police)

	/** Checks whether this pawn may arrest Target right now. */
	EBharatArrestBlock CanArrest(const APawn* Target) const;
	EBharatArrestBlock AuthorityStartCuff(APawn* Target);
	EBharatArrestBlock AuthorityBook(APawn* Target);
	EBharatArrestBlock AuthorityFrisk(APawn* Target);
	void AuthoritySetCuffed(bool bInCuffed, APawn* ByOfficer);
	void AuthoritySetEscort(APawn* Officer);
	void AuthoritySetJailRelease(int64 ReleaseUnix);

	/** NPC police set this on their own pawn so the duty check passes. Player officers need faction duty. */
	void SetNpcPolice(bool bInNpc) { bNpcPolice = bInNpc; }
	bool IsNpcPolice() const { return bNpcPolice; }

	/** Whether the owner can act as an officer (on-duty player police or NPC police). */
	bool IsActingOfficer() const;

	UPROPERTY(BlueprintAssignable, Category = "Bharat|Arrest") FBharatCuffedChanged OnCuffedChanged;
	UPROPERTY(BlueprintAssignable, Category = "Bharat|Arrest") FBharatCasesReceived OnCasesReceived;

	/** Pure range check used by every action (tests call it). */
	static bool IsWithinReach(const AActor* A, const AActor* B, float RangeCm);

protected:
	UFUNCTION() void OnRep_Cuffed();

	void FinishCuff();
	void Tell(const FText& Message) const;
	static FText BlockText(EBharatArrestBlock Block);

	UPROPERTY(ReplicatedUsing = OnRep_Cuffed, BlueprintReadOnly, Category = "Bharat|Arrest") bool bCuffed = false;
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Bharat|Arrest") bool bHandsUp = false;
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Bharat|Arrest") TObjectPtr<APawn> EscortedBy;
	UPROPERTY(Replicated) int64 JailReleaseUnix = 0;

private:
	TWeakObjectPtr<APawn> CuffTarget;
	TWeakObjectPtr<APawn> CuffedByOfficer;
	FTimerHandle CuffTimer;
	bool bNpcPolice = false;
};
