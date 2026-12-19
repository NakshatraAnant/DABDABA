// Copyright DABDABA. All rights reserved.
//
// Types shared by every caller of the Nakama backend (docs/dev/CONTRACTS.md section 9). FDabdabaRpcResult and
// FDabdabaRpcComplete are fixed by the contract; the rest is the login flow and session state of the client.

#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"

#include "DabdabaBackendTypes.generated.h"

DABDABA_API DECLARE_LOG_CATEGORY_EXTERN(LogDabdabaBackend, Log, All);

/** Result of one Nakama RPC. Payload is the decoded JSON response object (null on transport errors). */
struct FDabdabaRpcResult
{
	bool bOk = false;
	int32 HttpStatus = 0;
	/** Stable reason from Server/nakama/src/errors.ts, or a transport reason ("timeout", "no_connection", ...). */
	FString Reason;
	TSharedPtr<FJsonObject> Payload;
};

DECLARE_DELEGATE_OneParam(FDabdabaRpcComplete, const FDabdabaRpcResult&);

/** New random UUID for money-moving RPCs (CONTRACTS section 4). Lower-case, hyphenated, RFC 4122 version 4. */
DABDABA_API FString DabdabaNewIdempotencyKey();

/** Blueprint view of an RPC result (TSharedPtr cannot be a UPROPERTY, so the payload travels as JSON text). */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaRpcResultBP
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Backend")
	bool bOk = false;

	UPROPERTY(BlueprintReadOnly, Category = "Backend")
	int32 HttpStatus = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Backend")
	FString Reason;

	UPROPERTY(BlueprintReadOnly, Category = "Backend")
	FString PayloadJson;

	static FDabdabaRpcResultBP FromResult(const FDabdabaRpcResult& Result);
};

DECLARE_DYNAMIC_DELEGATE_OneParam(FDabdabaRpcCompleteDynamic, const FDabdabaRpcResultBP&, Result);

/** A Nakama session: short-lived token plus refresh token, decoded from the JWT claims. */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaNakamaSession
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Backend")
	FString UserId;

	UPROPERTY(BlueprintReadOnly, Category = "Backend")
	FString Username;

	/** Never shown in UI or logs. */
	FString Token;
	FString RefreshToken;

	UPROPERTY(BlueprintReadOnly, Category = "Backend")
	int64 ExpiresAtUnix = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Backend")
	int64 RefreshExpiresAtUnix = 0;

	/** True when the authenticate call created the account. */
	UPROPERTY(BlueprintReadOnly, Category = "Backend")
	bool bCreated = false;

	bool IsValid(int64 NowUnix) const { return !Token.IsEmpty() && NowUnix < ExpiresAtUnix; }
	bool NeedsRefresh(int64 NowUnix, int64 MarginSeconds) const { return Token.IsEmpty() || NowUnix + MarginSeconds >= ExpiresAtUnix; }
	bool CanRefresh(int64 NowUnix) const { return !RefreshToken.IsEmpty() && NowUnix < RefreshExpiresAtUnix; }

	/** Decodes "uid", "usn" and "exp" from a Nakama JWT. Returns false if the token is malformed. */
	static bool DecodeJwtClaims(const FString& Jwt, FString& OutUserId, FString& OutUsername, int64& OutExpiresAtUnix);

	/** Builds a session from an authenticate / refresh response {"token","refresh_token","created"}. */
	static bool FromAuthResponse(const FJsonObject& Response, FDabdabaNakamaSession& Out);
};

/** Steps of the login flow. Age gate and consent screens (WS-G) react to these states and call the matching step. */
UENUM(BlueprintType)
enum class EDabdabaLoginState : uint8
{
	SignedOut,
	/** Talking to Nakama (device or Google Play Games). */
	Authenticating,
	/** Account exists but has no age declaration: show the age gate, then call SubmitAgeGate. */
	NeedsAgeGate,
	/** Show the DPDP consent screen, then call SubmitConsent. */
	NeedsConsent,
	/** account_bootstrap in flight. */
	Bootstrapping,
	/** Signed in with a profile; character list and server join are available. */
	Ready,
	/** Something failed; GetLastLoginError says what. Any Start* call retries. */
	Failed
};

/** Account profile from account_get_profile / account_bootstrap (CONTRACTS section 4). */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaAccountProfile
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Backend") FString UserId;
	UPROPERTY(BlueprintReadOnly, Category = "Backend") int32 BirthYear = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Backend") bool bIsAdult = false;
	UPROPERTY(BlueprintReadOnly, Category = "Backend") bool bVoiceEligible = false;
	UPROPERTY(BlueprintReadOnly, Category = "Backend") int64 NewPlayerUntilUnix = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Backend") bool bConsentAnalytics = false;
	UPROPERTY(BlueprintReadOnly, Category = "Backend") bool bConsentCrashReports = false;
	UPROPERTY(BlueprintReadOnly, Category = "Backend") bool bConsentPersonalisedAds = false;
	UPROPERTY(BlueprintReadOnly, Category = "Backend") int32 PlaytimeTodaySeconds = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Backend") int32 DailyLimitSeconds = 0;

	bool HasAgeDeclaration() const { return BirthYear > 0; }
};

/** One character row from character_list. */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaCharacterSummary
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Backend") FString CharacterId;
	UPROPERTY(BlueprintReadOnly, Category = "Backend") FString Name;
	UPROPERTY(BlueprintReadOnly, Category = "Backend") FString ServerId;
	UPROPERTY(BlueprintReadOnly, Category = "Backend") int32 Slot = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Backend") int32 Level = 1;
};

/** A text chat message from the realtime socket. */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaChatMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Backend") FString ChannelId;
	UPROPERTY(BlueprintReadOnly, Category = "Backend") FString MessageId;
	UPROPERTY(BlueprintReadOnly, Category = "Backend") FString SenderId;
	UPROPERTY(BlueprintReadOnly, Category = "Backend") FString SenderName;
	/** The message content object as JSON text, for example {"text":"..."}. */
	UPROPERTY(BlueprintReadOnly, Category = "Backend") FString ContentJson;
	UPROPERTY(BlueprintReadOnly, Category = "Backend") FString Text;
	UPROPERTY(BlueprintReadOnly, Category = "Backend") int64 CreatedAtUnix = 0;
};

/** Nakama channel types for channel_join. */
UENUM(BlueprintType)
enum class EDabdabaChatChannelType : uint8
{
	Room = 1,
	DirectMessage = 2,
	Group = 3
};

UENUM(BlueprintType)
enum class EDabdabaSocketState : uint8
{
	Disconnected,
	Connecting,
	Connected,
	/** Lost the connection; reconnecting with backoff. */
	Reconnecting
};
