// Copyright DABDABA. All rights reserved.

#include "History/DabdabaHistoryTypes.h"

#include "Core/DabdabaContentSubsystem.h"
#include "Dom/JsonObject.h"
#include "Rules/HistoryRules.h"

#include <string>

DEFINE_LOG_CATEGORY(LogDabdabaHistory);

// CONTRACTS section 2: History owns both row structs.
DABDABA_REGISTER_CONTENT_TABLE("HistoryMissions", FDabdabaHistoryMissionRow, "HistoryMissions.json");
DABDABA_REGISTER_CONTENT_TABLE("HistoryPlaces", FDabdabaHistoryPlaceRow, "HistoryPlaces.json");

namespace
{
	std::string ToStd(const FString& Text)
	{
		return std::string(TCHAR_TO_UTF8(*Text));
	}

	// The UENUMs mirror the rules' enums value for value (same order), so a parsed rules value casts directly.
	template <typename TUnreal, typename TRules>
	bool ParseVia(bool (*Parser)(std::string_view, TRules&), const FString& Text, TUnreal& Out)
	{
		TRules Value{};
		const std::string Narrow = ToStd(Text);
		if (!Parser(Narrow, Value))
		{
			return false;
		}
		Out = static_cast<TUnreal>(static_cast<int>(Value));
		return true;
	}
}

namespace DabdabaHistoryParse
{
	namespace R = dabdaba::rules::history;

	bool MissionType(const FString& Text, EDabdabaHistoryMissionType& Out) { return ParseVia<EDabdabaHistoryMissionType, R::EMissionType>(&R::ParseMissionType, Text, Out); }
	bool SideKind(const FString& Text, EDabdabaHistorySideKind& Out) { return ParseVia<EDabdabaHistorySideKind, R::ESideKind>(&R::ParseSideKind, Text, Out); }
	bool CharacterKind(const FString& Text, EDabdabaHistoryCharacterKind& Out) { return ParseVia<EDabdabaHistoryCharacterKind, R::ECharacterKind>(&R::ParseCharacterKind, Text, Out); }
	bool Depiction(const FString& Text, EDabdabaHistoryDepiction& Out) { return ParseVia<EDabdabaHistoryDepiction, R::EDepiction>(&R::ParseDepiction, Text, Out); }
	bool ObjectiveKind(const FString& Text, EDabdabaHistoryObjectiveKind& Out) { return ParseVia<EDabdabaHistoryObjectiveKind, R::EObjectiveKind>(&R::ParseObjectiveKind, Text, Out); }
	bool TargetKind(const FString& Text, EDabdabaHistoryTargetKind& Out) { return ParseVia<EDabdabaHistoryTargetKind, R::ETargetKind>(&R::ParseTargetKind, Text, Out); }

	EDabdabaHistoryRewardKind RewardKind(const FString& Text)
	{
		return static_cast<EDabdabaHistoryRewardKind>(static_cast<int>(R::ParseRewardKind(ToStd(Text))));
	}

	FString RewardKindToString(EDabdabaHistoryRewardKind Kind)
	{
		switch (Kind)
		{
		case EDabdabaHistoryRewardKind::Badge: return TEXT("badge");
		case EDabdabaHistoryRewardKind::GuideKnowledge: return TEXT("guide_knowledge");
		case EDabdabaHistoryRewardKind::PeriodCosmetic: return TEXT("period_cosmetic");
		case EDabdabaHistoryRewardKind::Forbidden: break;
		}
		return TEXT("forbidden");
	}
}

FDabdabaHistoryReturnSpot FDabdabaHistoryReturnSpot::FromTransform(const FString& InServerId, const FTransform& Transform)
{
	FDabdabaHistoryReturnSpot Spot;
	Spot.ServerId = InServerId;
	const FVector Location = Transform.GetLocation();
	Spot.X = Location.X;
	Spot.Y = Location.Y;
	Spot.Z = Location.Z;
	Spot.Yaw = Transform.Rotator().Yaw;
	return Spot;
}

FTransform FDabdabaHistoryReturnSpot::ToTransform() const
{
	return FTransform(FRotator(0.0, Yaw, 0.0), FVector(X, Y, Z));
}

TSharedRef<FJsonObject> FDabdabaHistoryReturnSpot::ToJson() const
{
	TSharedRef<FJsonObject> Json = MakeShared<FJsonObject>();
	Json->SetStringField(TEXT("server_id"), ServerId);
	Json->SetNumberField(TEXT("x"), X);
	Json->SetNumberField(TEXT("y"), Y);
	Json->SetNumberField(TEXT("z"), Z);
	Json->SetNumberField(TEXT("yaw"), Yaw);
	return Json;
}

bool FDabdabaHistoryReturnSpot::FromJson(const TSharedPtr<FJsonObject>& Json, FDabdabaHistoryReturnSpot& Out)
{
	if (!Json.IsValid())
	{
		return false;
	}
	FDabdabaHistoryReturnSpot Spot;
	const bool bOk = Json->TryGetStringField(TEXT("server_id"), Spot.ServerId) && Json->TryGetNumberField(TEXT("x"), Spot.X)
		&& Json->TryGetNumberField(TEXT("y"), Spot.Y) && Json->TryGetNumberField(TEXT("z"), Spot.Z);
	if (!bOk || Spot.ServerId.IsEmpty() || !FMath::IsFinite(Spot.X) || !FMath::IsFinite(Spot.Y) || !FMath::IsFinite(Spot.Z))
	{
		return false;
	}
	double YawValue = 0.0;
	Spot.Yaw = Json->TryGetNumberField(TEXT("yaw"), YawValue) && FMath::IsFinite(YawValue) ? YawValue : 0.0;
	Out = Spot;
	return true;
}

bool FDabdabaHistoryTicketInfo::FromJson(const TSharedPtr<FJsonObject>& Json, FDabdabaHistoryTicketInfo& Out)
{
	if (!Json.IsValid())
	{
		return false;
	}
	FDabdabaHistoryTicketInfo Info;
	FString Mission;
	const TSharedPtr<FJsonObject>* ReturnJson = nullptr;
	if (!Json->TryGetStringField(TEXT("user_id"), Info.UserId) || !Json->TryGetStringField(TEXT("mission_id"), Mission)
		|| !Json->TryGetStringField(TEXT("session_id"), Info.SessionId) || !Json->TryGetObjectField(TEXT("return"), ReturnJson)
		|| !FDabdabaHistoryReturnSpot::FromJson(*ReturnJson, Info.Return))
	{
		return false;
	}
	if (Info.UserId.IsEmpty() || Mission.IsEmpty() || Info.SessionId.IsEmpty())
	{
		return false;
	}
	Info.MissionId = FName(*Mission);
	Json->TryGetStringField(TEXT("hero_name"), Info.HeroName);
	const TSharedPtr<FJsonObject>* Look = nullptr;
	if (Json->TryGetObjectField(TEXT("appearance"), Look))
	{
		Info.HeroLook = *Look;
	}
	Out = Info;
	return true;
}

bool FDabdabaHistorySessionGrant::FromJson(const TSharedPtr<FJsonObject>& Json, FDabdabaHistorySessionGrant& Out)
{
	if (!Json.IsValid())
	{
		return false;
	}
	FDabdabaHistorySessionGrant Grant;
	double PortValue = 0.0;
	if (!Json->TryGetStringField(TEXT("session_id"), Grant.SessionId) || !Json->TryGetStringField(TEXT("host"), Grant.Host)
		|| !Json->TryGetNumberField(TEXT("port"), PortValue) || !Json->TryGetStringField(TEXT("ticket"), Grant.Ticket))
	{
		return false;
	}
	// Older backends answer only when the server is up and send no status.
	if (!Json->TryGetStringField(TEXT("status"), Grant.Status))
	{
		Grant.Status = TEXT("ready");
	}
	if (Grant.SessionId.IsEmpty() || Grant.Ticket.IsEmpty() || PortValue < 0.0 || PortValue > 65535.0)
	{
		return false;
	}
	Grant.Port = static_cast<int32>(PortValue);
	if (!Grant.IsReady() && !Grant.IsStarting())
	{
		return false;
	}
	Out = Grant;
	return true;
}
