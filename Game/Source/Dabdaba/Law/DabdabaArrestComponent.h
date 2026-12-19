// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Law/DabdabaLawTypes.h"

#include "DabdabaArrestComponent.generated.h"

class ADabdabaEvidenceActor;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FDabdabaCuffedChanged, bool, bCuffed);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FDabdabaCasesReceived, const TArray<FDabdabaCaseSummary>&, Cases);

/** Why an arrest action was refused; shown on the officer's HUD. */
UENUM(BlueprintType)
enum class EDabdabaArrestBlock : uint8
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
UCLASS(ClassGroup = (Dabdaba), meta = (BlueprintSpawnableComponent))
class DABDABA_API UDabdabaArrestComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDabdabaArrestComponent();

	static UDabdabaArrestComponent* Get(const AActor* Actor);

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Arrest") bool IsCuffed() const { return bCuffed; }
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Arrest") bool IsHandsUp() const { return bHandsUp; }
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Arrest") APawn* GetEscortedBy() const { return EscortedBy; }
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Arrest") bool IsJailed() const { return JailReleaseUnix > 0; }
	/** Unix second of release while jailed (owner only), 0 when free. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Arrest") int64 GetJailReleaseUnix() const { return JailReleaseUnix; }

	// ---- Requests from the owning client

	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Dabdaba|Arrest") void ServerSetHandsUp(bool bUp);
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Dabdaba|Arrest") void ServerCuff(APawn* Target);
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Dabdaba|Arrest") void ServerUncuff(APawn* Target);
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Dabdaba|Arrest") void ServerToggleEscort(APawn* Target);
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Dabdaba|Arrest") void ServerFrisk(APawn* Target);
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Dabdaba|Arrest") void ServerBook(APawn* Target);
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Dabdaba|Arrest") void ServerCollectEvidence(ADabdabaEvidenceActor* Item);
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Dabdaba|Arrest") void ServerDustVehicle(AActor* Vehicle);
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Dabdaba|Arrest") void ServerRequestWarrant(const FString& CaseId);
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Dabdaba|Arrest") void ServerRequestCases();
	/** The jailed player pays bail (srv_bail_pay prices it from the record's FIR level). */
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Dabdaba|Arrest") void ServerPayBail();

	UFUNCTION(Client, Reliable) void ClientReceiveCases(const TArray<FDabdabaCaseSummary>& Cases);

	// ---- Server logic (also used by NPC police)

	/** Checks whether this pawn may arrest Target right now. */
	EDabdabaArrestBlock CanArrest(const APawn* Target) const;
	EDabdabaArrestBlock AuthorityStartCuff(APawn* Target);
	EDabdabaArrestBlock AuthorityBook(APawn* Target);
	EDabdabaArrestBlock AuthorityFrisk(APawn* Target);
	void AuthoritySetCuffed(bool bInCuffed, APawn* ByOfficer);
	void AuthoritySetEscort(APawn* Officer);
	void AuthoritySetJailRelease(int64 ReleaseUnix);

	/** NPC police set this on their own pawn so the duty check passes. Player officers need faction duty. */
	void SetNpcPolice(bool bInNpc) { bNpcPolice = bInNpc; }
	bool IsNpcPolice() const { return bNpcPolice; }

	/** Whether the owner can act as an officer (on-duty player police or NPC police). */
	bool IsActingOfficer() const;

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Arrest") FDabdabaCuffedChanged OnCuffedChanged;
	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Arrest") FDabdabaCasesReceived OnCasesReceived;

	/** Pure range check used by every action (tests call it). */
	static bool IsWithinReach(const AActor* A, const AActor* B, float RangeCm);

protected:
	UFUNCTION() void OnRep_Cuffed();

	void FinishCuff();
	void Tell(const FText& Message) const;
	static FText BlockText(EDabdabaArrestBlock Block);

	UPROPERTY(ReplicatedUsing = OnRep_Cuffed, BlueprintReadOnly, Category = "Dabdaba|Arrest") bool bCuffed = false;
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Dabdaba|Arrest") bool bHandsUp = false;
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Dabdaba|Arrest") TObjectPtr<APawn> EscortedBy;
	UPROPERTY(Replicated) int64 JailReleaseUnix = 0;

private:
	TWeakObjectPtr<APawn> CuffTarget;
	TWeakObjectPtr<APawn> CuffedByOfficer;
	FTimerHandle CuffTimer;
	bool bNpcPolice = false;
};
