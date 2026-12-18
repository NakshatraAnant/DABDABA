// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Core/BharatTypes.h"

#include "BharatFactionComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBharatDutyChanged, bool, bOnDuty);

/**
 * Faction membership of a player (docs/01_Game_design.md "Factions"): City Police (20 seats), Bichhoo Company and
 * Laal Topi (15 each), ranks 1-10, duty and the faction radio channel. Membership and seats are decided by Nakama
 * (faction_apply / faction_review); this component mirrors the joining profile and owns duty on the server.
 * Lives on ABharatPlayerState so it survives respawns.
 */
UCLASS(ClassGroup = (Bharat), meta = (BlueprintSpawnableComponent))
class BHARAT_API UBharatFactionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBharatFactionComponent();

	/** Finds the component from a pawn (through its player state) or from the player state itself. */
	static UBharatFactionComponent* Get(const AActor* PawnOrPlayerState);

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UFUNCTION(BlueprintPure, Category = "Bharat|Faction")
	EBharatFaction GetFaction() const { return Faction; }

	UFUNCTION(BlueprintPure, Category = "Bharat|Faction")
	int32 GetRank() const { return Rank; }

	UFUNCTION(BlueprintPure, Category = "Bharat|Faction")
	bool IsOnDuty() const { return bOnDuty; }

	UFUNCTION(BlueprintPure, Category = "Bharat|Faction")
	bool IsPoliceOnDuty() const { return Faction == EBharatFaction::Police && bOnDuty; }

	UFUNCTION(BlueprintPure, Category = "Bharat|Faction")
	bool IsGang() const { return IsGangFaction(Faction); }

	/** Faction radio channel for WS-G's chat ("faction_police"); empty without a faction. */
	UFUNCTION(BlueprintPure, Category = "Bharat|Faction")
	const FString& GetRadioChannelId() const { return RadioChannelId; }

	UFUNCTION(BlueprintPure, Category = "Bharat|Faction")
	APawn* GetPawn() const;

	/** Asks to go on or off duty. Police duty starts or ends the police_constable shift. */
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Bharat|Faction")
	void ServerSetOnDuty(bool bWantOnDuty);

	/** A senior officer (rank 6+, wanted.json) calls the special unit on a FIR 4 suspect. */
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Bharat|Faction")
	void ServerCallSpecialUnit(APawn* Suspect);

	/** Server: sets duty without the request checks (shift end, arrest, disconnect). */
	void SetOnDutyAuthority(bool bNewOnDuty);

	/** Server: copies faction and rank from the player state's profile. */
	void RefreshFromProfile();

	/** Server/test: sets membership directly (debug command, automation tests). */
	void SetMembership(EBharatFaction InFaction, int32 InRank);

	/** Seats per server for the version-1 factions (design table; Nakama enforces them on faction_review). */
	UFUNCTION(BlueprintPure, Category = "Bharat|Faction")
	static int32 GetSeatLimit(EBharatFaction InFaction);

	/** Id used by the data tables and the backend ("police", "bichhoo_company", "laal_topi"...). */
	static FString FactionId(EBharatFaction InFaction);
	static bool IsGangFaction(EBharatFaction InFaction);

	/** Rivals from docs/03_World_and_story.md (police vs. every gang, Bichhoo Company vs. Laal Topi). */
	static bool AreRivals(EBharatFaction A, EBharatFaction B);

	UPROPERTY(BlueprintAssignable, Category = "Bharat|Faction")
	FBharatDutyChanged OnDutyChanged;

protected:
	UFUNCTION()
	void OnRep_OnDuty();

	void UpdateRegistration();

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Bharat|Faction")
	EBharatFaction Faction = EBharatFaction::None;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Bharat|Faction")
	int32 Rank = 0;

	UPROPERTY(ReplicatedUsing = OnRep_OnDuty, BlueprintReadOnly, Category = "Bharat|Faction")
	bool bOnDuty = false;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Bharat|Faction")
	FString RadioChannelId;

private:
	FTimerHandle ProfileTimer;
};
