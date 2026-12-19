// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Core/DabdabaTypes.h"

#include "DabdabaFactionComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FDabdabaDutyChanged, bool, bOnDuty);

/**
 * Faction membership of a player (docs/01_Game_design.md "Factions"): City Police (20 seats), Bichhoo Company and
 * Laal Topi (15 each), ranks 1-10, duty and the faction radio channel. Membership and seats are decided by Nakama
 * (faction_apply / faction_review); this component mirrors the joining profile and owns duty on the server.
 * Lives on ADabdabaPlayerState so it survives respawns.
 */
UCLASS(ClassGroup = (Dabdaba), meta = (BlueprintSpawnableComponent))
class DABDABA_API UDabdabaFactionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDabdabaFactionComponent();

	/** Finds the component from a pawn (through its player state) or from the player state itself. */
	static UDabdabaFactionComponent* Get(const AActor* PawnOrPlayerState);

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Faction")
	EDabdabaFaction GetFaction() const { return Faction; }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Faction")
	int32 GetRank() const { return Rank; }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Faction")
	bool IsOnDuty() const { return bOnDuty; }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Faction")
	bool IsPoliceOnDuty() const { return Faction == EDabdabaFaction::Police && bOnDuty; }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Faction")
	bool IsGang() const { return IsGangFaction(Faction); }

	/** Faction radio channel for WS-G's chat ("faction_police"); empty without a faction. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Faction")
	const FString& GetRadioChannelId() const { return RadioChannelId; }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Faction")
	APawn* GetPawn() const;

	/** Asks to go on or off duty. Police duty starts or ends the police_constable shift. */
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Dabdaba|Faction")
	void ServerSetOnDuty(bool bWantOnDuty);

	/** A senior officer (rank 6+, wanted.json) calls the special unit on a FIR 4 suspect. */
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Dabdaba|Faction")
	void ServerCallSpecialUnit(APawn* Suspect);

	/** Server: sets duty without the request checks (shift end, arrest, disconnect). */
	void SetOnDutyAuthority(bool bNewOnDuty);

	/** Server: copies faction and rank from the player state's profile. */
	void RefreshFromProfile();

	/** Server/test: sets membership directly (debug command, automation tests). */
	void SetMembership(EDabdabaFaction InFaction, int32 InRank);

	/** Seats per server for the version-1 factions (design table; Nakama enforces them on faction_review). */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Faction")
	static int32 GetSeatLimit(EDabdabaFaction InFaction);

	/** Id used by the data tables and the backend ("police", "bichhoo_company", "laal_topi"...). */
	static FString FactionId(EDabdabaFaction InFaction);
	static bool IsGangFaction(EDabdabaFaction InFaction);

	/** Rivals from docs/03_World_and_story.md (police vs. every gang, Bichhoo Company vs. Laal Topi). */
	static bool AreRivals(EDabdabaFaction A, EDabdabaFaction B);

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Faction")
	FDabdabaDutyChanged OnDutyChanged;

protected:
	UFUNCTION()
	void OnRep_OnDuty();

	void UpdateRegistration();

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Dabdaba|Faction")
	EDabdabaFaction Faction = EDabdabaFaction::None;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Dabdaba|Faction")
	int32 Rank = 0;

	UPROPERTY(ReplicatedUsing = OnRep_OnDuty, BlueprintReadOnly, Category = "Dabdaba|Faction")
	bool bOnDuty = false;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Dabdaba|Faction")
	FString RadioChannelId;

private:
	FTimerHandle ProfileTimer;
};
