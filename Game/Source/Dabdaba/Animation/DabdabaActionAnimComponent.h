// Copyright DABDABA. All rights reserved.
//
// Plays the action clips of data/tables/animations.json on ADabdabaCharacter: sitting, phone calls, chai, job
// moves, arrests, first aid, history actions. Server systems start any clip with PlayFromServer. Players may only
// ask for clips marked player_can_request (the action wheel), and the server checks that request again. The
// playing clip is replicated state, so people who arrive later see a seated or handcuffed character correctly.
// Clips are cosmetic: they never decide damage, money, arrests or evidence.

#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "Rules/AnimRules.h"

#include "DabdabaActionAnimComponent.generated.h"

class UAnimMontage;
class UAnimSequenceBase;

USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaActionAnimState
{
	GENERATED_BODY()

	/** None when nothing is playing. */
	UPROPERTY(BlueprintReadOnly, Category = "Animation") FName Id;
	/** Changes on every start, so the same clip twice plays twice. */
	UPROPERTY() uint8 Serial = 0;
};

UCLASS(ClassGroup = (Dabdaba), meta = (BlueprintSpawnableComponent))
class DABDABA_API UDabdabaActionAnimComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDabdabaActionAnimComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Player request (action wheel). Returns false with a string-table key when the rules refuse it. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Animation")
	bool RequestAction(FName Id, FName& OutReasonKey);

	/** Server systems (jobs, arrest, hospital, story, history) start any clip the rules allow in this state. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Dabdaba|Animation")
	bool PlayFromServer(FName Id);

	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Animation")
	void StopAction();

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Animation")
	FName GetPlaying() const { return State.Id; }

	/** The clips a player can start themselves, for the action wheel. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Animation")
	TArray<FName> GetRequestableActions() const;

	/** Montage slot for a catalogue slot: FullBody and UpperBody; Layer and Face clips do not play here. */
	static FName SlotNameFor(const FString& CatalogueSlot);
	/** Only montages and sequences are actions; databases, blend spaces and procedural layers are not. */
	static bool IsPlayableKind(const FString& Kind);
	/** Maps a rules refusal to its string-table key (Action.Error.*). */
	static FName ReasonKey(dabdaba::rules::anim::EActionAnimError Error);

protected:
	UFUNCTION(Server, Reliable, WithValidation) void ServerRequestAction(FName Id);
	UFUNCTION(Server, Reliable, WithValidation) void ServerStopAction();
	UFUNCTION() void OnRep_State();

private:
	dabdaba::rules::anim::FActionContext MakeContext(bool bFromServer) const;
	bool StartOnServer(FName Id, bool bFromServer);
	void PlayLocally();
	void StopLocally();
	void ClearIfStill(uint8 SerialAtStart);

	UPROPERTY(ReplicatedUsing = OnRep_State) FDabdabaActionAnimState State;
	TWeakObjectPtr<UAnimMontage> PlayingMontage;
	FName LocallyPlaying;
	FTimerHandle EndTimer;
};
