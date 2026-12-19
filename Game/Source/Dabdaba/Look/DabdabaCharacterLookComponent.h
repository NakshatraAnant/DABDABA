// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Core/DabdabaTypes.h"
#include "Rules/LookRules.h"

#include "DabdabaCharacterLookComponent.generated.h"

class USkeletalMeshComponent;

/**
 * Rain in a player's clothes and sweat on their skin. The server works it out (it knows who is under a roof) and every
 * phone shows it. Phones also pick the MetaHuman detail and the way light behaves on the skin tone for their tier.
 *
 * Skin and cloth materials read the scalars BodyWet, BodySweat, SkinRoughness, SkinTan and SweatGloss, and the vector
 * ScatterTint. Materials without them are left alone.
 */
UCLASS(ClassGroup = (Dabdaba))
class DABDABA_API UDabdabaCharacterLookComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDabdabaCharacterLookComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Look") float GetWet() const { return WetByte / 255.f; }
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Look") float GetSweat() const { return SweatByte / 255.f; }

	/** A skin tone (0 first) for someone in a crowd, as common as it is in the city. Unit is 0..1. */
	static int32 PickCrowdTone(const UObject* WorldContext, float Unit);
	/** Colour and light response of a skin tone on every material of a mesh. */
	static void ApplyTone(USkeletalMeshComponent& Mesh, int32 Tone);

	/** Anything solid above this spot within 30 m. */
	static bool IsUnderRoof(const AActor& Actor);

private:
	void UpdateServer(float Seconds);
	void UpdateMaterials(float Seconds);
	void ApplyTier();
	UFUNCTION() void HandleTierChanged(EDabdabaGraphicsTier Tier);

	UPROPERTY(Replicated) uint8 WetByte = 0;
	UPROPERTY(Replicated) uint8 SweatByte = 0;

	dabdaba::rules::FBodyWetness Body;
	/** What this phone shows, easing towards the replicated values. */
	float ShownWet = -1.f;
	float ShownSweat = -1.f;
	int32 ShownTone = INDEX_NONE;
};
