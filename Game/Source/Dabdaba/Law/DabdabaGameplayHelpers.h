// Copyright DABDABA. All rights reserved.
//
// Small helpers shared by Law, Combat, Jobs and Economy (WS-F): tunables from remote config, server RPC calls,
// character identity and phone notifications. Kept in one place so every system reads tunables the same way.

#pragma once

#include "CoreMinimal.h"
#include "Backend/DabdabaBackendTypes.h"
#include "Dom/JsonObject.h"

class ADabdabaCharacter;
class ADabdabaPlayerState;
class ADabdabaVehiclePawn;
class APawn;
class UDabdabaContentSubsystem;
class UDabdabaProgressionComponent;
struct FDabdabaPlayerProfile;

/**
 * Gameplay tunables that the data tables do not list (timings, ranges, tolerances). Each key has one default here,
 * documented in docs/manual/WS-F.md, and the remote-config key of the same name overrides it at runtime.
 */
struct DABDABA_API FDabdabaTuning
{
	/** Remote-config value or the documented default. Logs once for unknown keys and returns 0. */
	static float Get(const UObject* WorldContext, FName Key);
	static int32 GetInt(const UObject* WorldContext, FName Key);

	/** FIR cap: remote config law.max_fir_level, else UDabdabaSettings::MaxFirLevel (DECISIONS.md D-024). */
	static int32 MaxFirLevel(const UObject* WorldContext);

	/** Every known key and its default, for the manual and the debug command. */
	static const TMap<FName, float>& Defaults();
};

namespace DabdabaGameplay
{
	DABDABA_API UDabdabaContentSubsystem* GetContent(const UObject* WorldContext);

	/** Calls a srv_* RPC through the dedicated server's backend subsystem. Completes with bOk=false when unavailable. */
	DABDABA_API void CallServerRpc(const UObject* WorldContext, const FString& RpcId, const TSharedRef<FJsonObject>& Payload, FDabdabaRpcComplete OnComplete);

	DABDABA_API ADabdabaCharacter* AsDabdabaCharacter(AActor* Actor);
	DABDABA_API ADabdabaPlayerState* GetDabdabaPlayerState(const AActor* PawnOrCharacter);

	/** Backend character id of a player pawn, empty for NPCs. */
	DABDABA_API FString GetCharacterId(const AActor* PawnOrCharacter);

	/** Server copy of the joining profile; nullptr for NPCs. */
	DABDABA_API const FDabdabaPlayerProfile* GetProfile(const AActor* PawnOrCharacter);

	DABDABA_API bool IsPlayerPawn(const AActor* Pawn);

	/** True for a player under new-player protection (first 3 hours). */
	DABDABA_API bool IsNewPlayerProtected(const AActor* Pawn);

	/** Server Unix seconds from the game clock. */
	DABDABA_API int64 NowUnix(const UObject* WorldContext);

	/** Sends a phone notification to the player controlling Pawn (no-op for NPCs). */
	DABDABA_API void Notify(const AActor* Pawn, FName App, const FText& Title, const FText& Body);

	/** Eye location of a pawn, or its location for other actors. */
	DABDABA_API FVector EyeLocation(const AActor* Actor);

	/** Line of sight on the LineOfSight channel, ignoring both ends. */
	DABDABA_API bool HasLineOfSight(const UWorld* World, const FVector& From, const FVector& To, const AActor* IgnoreA, const AActor* IgnoreB);

	/** New payload with character_id set. */
	DABDABA_API TSharedRef<FJsonObject> CharacterPayload(const FString& CharacterId);

	/** Same with a fresh idempotency_key, for calls that move money or items: a transport retry then never repeats them. */
	DABDABA_API TSharedRef<FJsonObject> KeyedPayload(const FString& CharacterId);

	/** Level, XP, skills and reputation of a player (WS-D), wherever that component lives. */
	DABDABA_API UDabdabaProgressionComponent* GetProgression(const AActor* Pawn);

	/** The body behind a controlled pawn: the character itself, or the driver of a vehicle. */
	DABDABA_API ADabdabaCharacter* GetCharacterFrom(AActor* PawnOrVehicle);

	/** The vehicle this character is driving (not riding in), or null. */
	DABDABA_API ADabdabaVehiclePawn* GetDrivenVehicle(const AActor* CharacterActor);
}
