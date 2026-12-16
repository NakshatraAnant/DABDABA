// Copyright [Working title]. All rights reserved.

#include "History/BharatHistoryTypes.h"

#include "Core/BharatContentSubsystem.h"
#include "Dom/JsonObject.h"
#include "Rules/HistoryRules.h"

#include <string>

DEFINE_LOG_CATEGORY(LogBharatHistory);

// CONTRACTS section 2: History owns both row structs.
BHARAT_REGISTER_CONTENT_TABLE("HistoryMissions", FBharatHistoryMissionRow, "HistoryMissions.json");
BHARAT_REGISTER_CONTENT_TABLE("HistoryPlaces", FBharatHistoryPlaceRow, "HistoryPlaces.json");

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

namespace BharatHistoryParse
{
	namespace R = bharat::rules::history;

	bool MissionType(const FString& Text, EBharatHistoryMissionType& Out) { return ParseVia<EBharatHistoryMissionType, R::EMissionType>(&R::ParseMissionType, Text, Out); }
	bool SideKind(const FString& Text, EBharatHistorySideKind& Out) { return ParseVia<EBharatHistorySideKind, R::ESideKind>(&R::ParseSideKind, Text, Out); }
	bool CharacterKind(const FString& Text, EBharatHistoryCharacterKind& Out) { return ParseVia<EBharatHistoryCharacterKind, R::ECharacterKind>(&R::ParseCharacterKind, Text, Out); }
	bool Depiction(const FString& Text, EBharatHistoryDepiction& Out) { return ParseVia<EBharatHistoryDepiction, R::EDepiction>(&R::ParseDepiction, Text, Out); }
	bool ObjectiveKind(const FString& Text, EBharatHistoryObjectiveKind& Out) { return ParseVia<EBharatHistoryObjectiveKind, R::EObjectiveKind>(&R::ParseObjectiveKind, Text, Out); }
	bool TargetKind(const FString& Text, EBharatHistoryTargetKind& Out) { return ParseVia<EBharatHistoryTargetKind, R::ETargetKind>(&R::ParseTargetKind, Text, Out); }

	EBharatHistoryRewardKind RewardKind(const FString& Text)
	{
		return static_cast<EBharatHistoryRewardKind>(static_cast<int>(R::ParseRewardKind(ToStd(Text))));
	}

	FString RewardKindToString(EBharatHistoryRewardKind Kind)
	{
		switch (Kind)
		{
		case EBharatHistoryRewardKind::Badge: return TEXT("badge");
		case EBharatHistoryRewardKind::GuideKnowledge: return TEXT("guide_knowledge");
		case EBharatHistoryRewardKind::PeriodCosmetic: return TEXT("period_cosmetic");
		case EBharatHistoryRewardKind::Forbidden: break;
		}
		return TEXT("forbidden");
	}
}

FBharatHistoryReturnSpot FBharatHistoryReturnSpot::FromTransform(const FString& InServerId, const FTransform& Transform)
{
	FBharatHistoryReturnSpot Spot;
	Spot.ServerId = InServerId;
	const FVector Location = Transform.GetLocation();
	Spot.X = Location.X;
	Spot.Y = Location.Y;
	Spot.Z = Location.Z;
	Spot.Yaw = Transform.Rotator().Yaw;
	return Spot;
}

FTransform FBharatHistoryReturnSpot::ToTransform() const
{
	return FTransform(FRotator(0.0, Yaw, 0.0), FVector(X, Y, Z));
}

TSharedRef<FJsonObject> FBharatHistoryReturnSpot::ToJson() const
{
	TSharedRef<FJsonObject> Json = MakeShared<FJsonObject>();
	Json->SetStringField(TEXT("server_id"), ServerId);
	Json->SetNumberField(TEXT("x"), X);
	Json->SetNumberField(TEXT("y"), Y);
	Json->SetNumberField(TEXT("z"), Z);
	Json->SetNumberField(TEXT("yaw"), Yaw);
	return Json;
}

bool FBharatHistoryReturnSpot::FromJson(const TSharedPtr<FJsonObject>& Json, FBharatHistoryReturnSpot& Out)
{
	if (!Json.IsValid())
	{
		return false;
	}
	FBharatHistoryReturnSpot Spot;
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

bool FBharatHistoryTicketInfo::FromJson(const TSharedPtr<FJsonObject>& Json, FBharatHistoryTicketInfo& Out)
{
	if (!Json.IsValid())
	{
		return false;
	}
	FBharatHistoryTicketInfo Info;
	FString Mission;
	const TSharedPtr<FJsonObject>* ReturnJson = nullptr;
	if (!Json->TryGetStringField(TEXT("user_id"), Info.UserId) || !Json->TryGetStringField(TEXT("mission_id"), Mission)
		|| !Json->TryGetStringField(TEXT("session_id"), Info.SessionId) || !Json->TryGetObjectField(TEXT("return"), ReturnJson)
		|| !FBharatHistoryReturnSpot::FromJson(*ReturnJson, Info.Return))
	{
		return false;
	}
	if (Info.UserId.IsEmpty() || Mission.IsEmpty() || Info.SessionId.IsEmpty())
	{
		return false;
	}
	Info.MissionId = FName(*Mission);
	Out = Info;
	return true;
}

bool FBharatHistorySessionGrant::FromJson(const TSharedPtr<FJsonObject>& Json, FBharatHistorySessionGrant& Out)
{
	if (!Json.IsValid())
	{
		return false;
	}
	FBharatHistorySessionGrant Grant;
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
