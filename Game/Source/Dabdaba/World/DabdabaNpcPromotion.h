// Copyright DABDABA. All rights reserved.

#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "World/DabdabaTrafficTypes.h"

#include "DabdabaNpcPromotion.generated.h"

class APawn;

/**
 * Sends a phone's "this NPC just mattered" claim to the server (docs/02_Technical_design.md, "What is networked").
 * Added to ADabdabaPlayerController by component injection. The claim is only a hint: the server checks distance, tile
 * and rate, and works out what the NPC is from the shared seed, never from the client.
 */
UCLASS(ClassGroup = (Dabdaba))
class DABDABA_API UDabdabaNpcPromotionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDabdabaNpcPromotionComponent();

	/** Owning client: asks for the promotion of a locally simulated NPC. */
	void RequestPromotion(const FDabdabaTrafficAgentRef& Ref, EDabdabaPromotionReason Reason, const FTransform& Transform, const FVector& Velocity);

private:
	UFUNCTION(Server, Reliable, WithValidation)
	void ServerRequestPromotion(FDabdabaTrafficAgentRef Ref, EDabdabaPromotionReason Reason, FVector_NetQuantize10 Location, float YawDegrees, FVector_NetQuantize10 Velocity);

	/** Server: times of this player's recent promotions, for the per-minute limit. */
	TArray<double> RecentPromotions;
	/** Client: the last request, so one long contact does not send one RPC per physics step. */
	FDabdabaTrafficAgentRef LastRequested;
	double LastRequestSeconds = -10.0;
};

/** Server: owns the networked twins of ambient NPCs and removes them when they stop mattering. */
UCLASS()
class DABDABA_API UDabdabaNpcPromotionSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;

	/** Spawns (or returns) the networked twin of an agent. The caller has already validated the claim. */
	AActor* Promote(const FDabdabaTrafficAgentRef& Ref, const FTransform& Transform, const FVector& Velocity);

	/** The networked twin of an agent, if it exists. */
	AActor* FindPromoted(const FDabdabaTrafficAgentRef& Ref) const;

	/**
	 * Server: gives a crime scene ambient witnesses: up to Max pedestrians, from the same deterministic population
	 * the phones show, whose spawn footpath passes within Radius of the place.
	 */
	TArray<APawn*> PromoteWitnesses(const FVector& Location, float RadiusCm, int32 Max);

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Traffic")
	int32 GetPromotedCount() const { return Promoted.Num(); }

	/** True when the epoch of a claim is the current one or the one before it (a tile in view keeps its old epoch). */
	bool IsPlausibleEpoch(int64 Epoch) const;

private:
	void CleanUp();

	struct FPromotedNpc
	{
		TWeakObjectPtr<AActor> Actor;
		double ExpiresAt = 0.0;
	};
	TMap<FDabdabaTrafficAgentRef, FPromotedNpc> Promoted;
	FTimerHandle CleanUpTimer;
	/** A whole server never carries more promoted NPCs than this. */
	static constexpr int32 MaxPromoted = 60;
};
