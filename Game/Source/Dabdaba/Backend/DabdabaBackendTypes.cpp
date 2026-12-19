// Copyright DABDABA. All rights reserved.

#include "Backend/DabdabaBackendTypes.h"

#include "Backend/DabdabaBackendJson.h"
#include "Misc/Base64.h"
#include "Misc/Guid.h"

DEFINE_LOG_CATEGORY(LogDabdabaBackend);

FString DabdabaNewIdempotencyKey()
{
	// Two GUIDs give 256 random bits on every platform; take 128 and set the RFC 4122 version 4 / variant bits so the
	// backend's UUID validation accepts the key.
	const FGuid A = FGuid::NewGuid();
	const FGuid B = FGuid::NewGuid();
	uint32 Words[4] = {A.A ^ B.D, A.B ^ B.C, A.C ^ B.B, A.D ^ B.A};
	Words[1] = (Words[1] & 0xFFFF0FFFu) | 0x00004000u; // version 4 in the time_hi_and_version field
	Words[2] = (Words[2] & 0x3FFFFFFFu) | 0x80000000u; // variant 10xx
	return FString::Printf(TEXT("%08x-%04x-%04x-%04x-%04x%08x"),
		Words[0], Words[1] >> 16, Words[1] & 0xFFFFu, Words[2] >> 16, Words[2] & 0xFFFFu, Words[3]);
}

FDabdabaRpcResultBP FDabdabaRpcResultBP::FromResult(const FDabdabaRpcResult& Result)
{
	FDabdabaRpcResultBP Out;
	Out.bOk = Result.bOk;
	Out.HttpStatus = Result.HttpStatus;
	Out.Reason = Result.Reason;
	if (Result.Payload.IsValid())
	{
		Out.PayloadJson = DabdabaBackendJson::Write(Result.Payload.ToSharedRef());
	}
	return Out;
}

bool FDabdabaNakamaSession::DecodeJwtClaims(const FString& Jwt, FString& OutUserId, FString& OutUsername, int64& OutExpiresAtUnix)
{
	TArray<FString> Parts;
	Jwt.ParseIntoArray(Parts, TEXT("."), /*InCullEmpty*/ false);
	if (Parts.Num() != 3 || Parts[1].IsEmpty())
	{
		return false;
	}
	// JWT uses unpadded base64url; convert to the standard alphabet with padding for FBase64.
	FString Payload = Parts[1].Replace(TEXT("-"), TEXT("+")).Replace(TEXT("_"), TEXT("/"));
	while (Payload.Len() % 4 != 0)
	{
		Payload.AppendChar(TEXT('='));
	}
	FString Decoded;
	if (!FBase64::Decode(Payload, Decoded))
	{
		return false;
	}
	const TSharedPtr<FJsonObject> Claims = DabdabaBackendJson::ParseObject(Decoded);
	if (!Claims.IsValid())
	{
		return false;
	}
	OutUserId = DabdabaBackendJson::GetString(*Claims, TEXT("uid"));
	OutUsername = DabdabaBackendJson::GetString(*Claims, TEXT("usn"));
	OutExpiresAtUnix = DabdabaBackendJson::GetInt64(*Claims, TEXT("exp"));
	return !OutUserId.IsEmpty() && OutExpiresAtUnix > 0;
}

bool FDabdabaNakamaSession::FromAuthResponse(const FJsonObject& Response, FDabdabaNakamaSession& Out)
{
	FDabdabaNakamaSession Session;
	Session.Token = DabdabaBackendJson::GetString(Response, TEXT("token"));
	Session.RefreshToken = DabdabaBackendJson::GetString(Response, TEXT("refresh_token"));
	Session.bCreated = DabdabaBackendJson::GetBool(Response, TEXT("created"));
	if (!DecodeJwtClaims(Session.Token, Session.UserId, Session.Username, Session.ExpiresAtUnix))
	{
		return false;
	}
	FString RefreshUser;
	FString RefreshName;
	if (!Session.RefreshToken.IsEmpty() && !DecodeJwtClaims(Session.RefreshToken, RefreshUser, RefreshName, Session.RefreshExpiresAtUnix))
	{
		return false;
	}
	Out = MoveTemp(Session);
	return true;
}
