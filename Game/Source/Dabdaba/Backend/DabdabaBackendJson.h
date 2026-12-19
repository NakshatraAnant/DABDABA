// Copyright DABDABA. All rights reserved.
//
// JSON helpers and parsers for backend payloads. Pure functions over FJsonObject so they are covered by automation
// tests without a running Nakama (Backend/Tests/DabdabaBackendTests.cpp).

#pragma once

#include "Backend/DabdabaBackendTypes.h"
#include "Core/DabdabaTypes.h"
#include "CoreMinimal.h"
#include "Dom/JsonObject.h"

/** What srv_session_validate tells a city server about a joining player (CONTRACTS section 4 and 7). */
struct DABDABA_API FDabdabaSessionValidation
{
	bool bValid = false;
	/** Readable reason when not valid ("banned", "invalid_session", "wrong_server", ...). */
	FString Reason;
	FString BanReason;
	FDabdabaPlayerProfile Profile;
	/** First join of a freshly created character: spawn at the station. */
	bool bFirstJoin = false;
	/** Nakama's playtime-based protection flag; the heartbeat keeps it up to date. */
	bool bNewPlayer = false;
	int64 TotalXp = 0;
	/** character.appearance as saved by character_create. */
	TSharedPtr<FJsonObject> Appearance;
	/** Non-economic state saved by srv_character_save (needs, injuries, progression, position, outfit). */
	TSharedPtr<FJsonObject> SavedState;
	/** Owned flat or rented room id; the level holds a player start tagged "Home.<id>". Empty when homeless. */
	FString HomeId;
	/** Where to put the player after a history session (recorded by history_start_session). */
	bool bHasReturnTo = false;
	FTransform ReturnTo = FTransform::Identity;
	/** Cosmetic and clothing item ids the character owns; equipping anything else is refused by the server. */
	TArray<FName> Wardrobe;
	/** False when the backend did not send a wardrobe: only starter items and the saved outfit can then be worn. */
	bool bWardrobeKnown = false;
	/** Seconds the character has played (for new-player protection when the backend does not send an end time). */
	int64 PlaytimeSeconds = -1;
};

namespace DabdabaBackendJson
{
	/** Parses an object; returns null for anything that is not a JSON object. */
	DABDABA_API TSharedPtr<FJsonObject> ParseObject(const FString& Text);

	/** Writes an object as compact JSON. */
	DABDABA_API FString Write(const TSharedRef<FJsonObject>& Object);

	/** Reads a number field as int64 (JSON numbers are doubles; values above 2^53 are not used by the backend). */
	DABDABA_API int64 GetInt64(const FJsonObject& Object, const FString& Field, int64 Default = 0);
	DABDABA_API FString GetString(const FJsonObject& Object, const FString& Field, const FString& Default = FString());
	DABDABA_API bool GetBool(const FJsonObject& Object, const FString& Field, bool Default = false);
	DABDABA_API double GetNumber(const FJsonObject& Object, const FString& Field, double Default = 0.0);
	DABDABA_API TSharedPtr<FJsonObject> GetObject(const FJsonObject& Object, const FString& Field);

	/** Reads {x, y, z, yaw} (centimetres, degrees) into a transform. */
	DABDABA_API bool ReadTransform(const FJsonObject& Object, FTransform& Out);
	DABDABA_API TSharedRef<FJsonObject> WriteTransform(const FTransform& Transform);

	/** Faction ids as written by the backend ("police", "bichhoo_company", ...). */
	DABDABA_API EDabdabaFaction ParseFaction(const FString& Id);
	DABDABA_API FString FactionToId(EDabdabaFaction Faction);

	/** Licence ids from vehicles.json licence_classes ("mcwog", "mcwg", "auto", "lmv"). */
	DABDABA_API EDabdabaLicenceClass ParseLicence(const FString& Id);

	/** Parses a srv_session_validate response payload. Never fails silently: an unusable payload is invalid with a reason. */
	DABDABA_API FDabdabaSessionValidation ParseSessionValidation(const FJsonObject& Payload);

	/** Parses {profile:{...}} or the profile object itself from account_get_profile / account_bootstrap. */
	DABDABA_API bool ParseAccountProfile(const FJsonObject& Payload, FDabdabaAccountProfile& Out);

	/** Parses {characters:[...]} from character_list. */
	DABDABA_API TArray<FDabdabaCharacterSummary> ParseCharacterList(const FJsonObject& Payload);

	/**
	 * Builds an RPC result from an HTTP response. Nakama answers errors with {"error"|"message": text, "code": n};
	 * the backend puts its stable reason in the message, either as plain text or as JSON {"reason": "..."}.
	 */
	DABDABA_API FDabdabaRpcResult ParseRpcResponse(bool bConnected, int32 HttpStatus, const FString& Body);

	/** Extracts the stable reason from a Nakama error body. */
	DABDABA_API FString ExtractErrorReason(int32 HttpStatus, const FString& Body);

	/** Parses a realtime "channel_message" object. */
	DABDABA_API bool ParseChatMessage(const FJsonObject& Message, FDabdabaChatMessage& Out);
}
