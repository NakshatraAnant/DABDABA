// Copyright Dabdaba project. All rights reserved.

#include "Backend/DabdabaBackendJson.h"
#include "Backend/DabdabaBackendSubsystem.h"
#include "Backend/DabdabaNakamaClient.h"
#include "Backend/DabdabaServerBackendSubsystem.h"
#include "Dom/JsonObject.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags BackendTestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ServerContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaSessionValidationTest, "Dabdaba.Backend.SessionValidation", BackendTestFlags)
bool FDabdabaSessionValidationTest::RunTest(const FString&)
{
	// The shape Server/nakama/src/rpc/characters.ts returns, plus the "state" field requested in the WS-D report.
	const TSharedPtr<FJsonObject> Payload = DabdabaBackendJson::ParseObject(TEXT(R"({
		"user_id":"u-1","username":"x",
		"character":{"id":"c-1","slot":1,"server_id":"mumbai-1","name":"Asha Pawar","level":7,"xp":3000,"street_rep":-20,"civic_rep":45,
			"appearance":{"face_preset":3},"state":{"needs":{"hunger":40}}},
		"flags":{"new_player":true,"adult":true,"voice_eligible":false,"banned":false,"muted":true,"shadow_muted":false},
		"faction":{"faction_id":"police","rank":3,"on_duty":false},
		"licences":{"status":"suspended","serious_count":3,"suspended_until":1,"classes":[{"licence_class":"mcwg","kind":"full"},{"licence_class":"lmv","kind":"learner"}]},
		"weapon_licence":true,"home":{"flat_id":"flat_12"},"jail":null,"playtime":{"today_s":10,"daily_limit_s":0}})"));
	if (!TestTrue(TEXT("Parses"), Payload.IsValid()))
	{
		return false;
	}
	const FDabdabaSessionValidation Result = DabdabaBackendJson::ParseSessionValidation(*Payload);
	TestTrue(TEXT("Valid"), Result.bValid);
	TestEqual(TEXT("Character"), Result.Profile.CharacterId, FString(TEXT("c-1")));
	TestEqual(TEXT("Level"), Result.Profile.Level, 7);
	TestEqual(TEXT("XP"), Result.TotalXp, static_cast<int64>(3000));
	TestEqual(TEXT("Street reputation"), Result.Profile.StreetReputation, -20);
	TestTrue(TEXT("New player"), Result.bNewPlayer);
	TestTrue(TEXT("Muted"), Result.Profile.bTextMuted);
	TestTrue(TEXT("Police"), Result.Profile.Faction == EDabdabaFaction::Police && Result.Profile.FactionRank == 3);
	TestEqual(TEXT("Two licence classes"), Result.Profile.Licences.Num(), 2);
	TestTrue(TEXT("Suspended"), Result.Profile.bLicenceSuspended);
	TestTrue(TEXT("Weapon licence"), Result.Profile.bHasWeaponLicence);
	TestEqual(TEXT("Home"), Result.HomeId, FString(TEXT("flat_12")));
	TestFalse(TEXT("Saved before, so not the first join"), Result.bFirstJoin);
	TestFalse(TEXT("No wardrobe was sent"), Result.bWardrobeKnown);

	FDabdabaAccountProfile Account;
	TestTrue(TEXT("Account profile parses"), DabdabaBackendJson::ParseAccountProfile(*DabdabaBackendJson::ParseObject(TEXT(R"({"profile":{"user_id":"u-1","birth_year":1999,"new_player_until":1800000000000}})")), Account));
	TestEqual(TEXT("Nakama's milliseconds become seconds"), Account.NewPlayerUntilUnix, static_cast<int64>(1800000000));

	const FDabdabaSessionValidation Missing = DabdabaBackendJson::ParseSessionValidation(*MakeShared<FJsonObject>());
	TestFalse(TEXT("An empty answer is not a valid session"), Missing.bValid);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaRpcResponseTest, "Dabdaba.Backend.RpcResponses", BackendTestFlags)
bool FDabdabaRpcResponseTest::RunTest(const FString&)
{
	const FDabdabaRpcResult Ok = DabdabaBackendJson::ParseRpcResponse(true, 200, TEXT(R"({"cash":500,"bank":0})"));
	TestTrue(TEXT("200 is ok"), Ok.bOk && Ok.Payload.IsValid() && DabdabaBackendJson::GetInt64(*Ok.Payload, TEXT("cash")) == 500);
	const FDabdabaRpcResult Wrapped = DabdabaBackendJson::ParseRpcResponse(true, 200, TEXT(R"({"id":"wallet_get","payload":"{\"cash\":7}"})"));
	TestTrue(TEXT("The wrapped form is opened"), Wrapped.Payload.IsValid() && DabdabaBackendJson::GetInt64(*Wrapped.Payload, TEXT("cash")) == 7);
	const FDabdabaRpcResult Offline = DabdabaBackendJson::ParseRpcResponse(false, 0, FString());
	TestFalse(TEXT("No connection is not ok"), Offline.bOk);
	TestTrue(TEXT("But worth retrying"), UDabdabaServerBackendSubsystem::IsRetryable(Offline));
	const FDabdabaRpcResult Refused = DabdabaBackendJson::ParseRpcResponse(true, 400, TEXT(R"({"code":9,"message":"insufficient_funds"})"));
	TestFalse(TEXT("A refusal is not ok"), Refused.bOk);
	TestFalse(TEXT("And is never retried"), UDabdabaServerBackendSubsystem::IsRetryable(Refused));
	TestFalse(TEXT("Broken JSON with 200 is not ok"), DabdabaBackendJson::ParseRpcResponse(true, 200, TEXT("<html>")).bOk);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaBackendRetryTest, "Dabdaba.Backend.KeysAndBackoff", BackendTestFlags)
bool FDabdabaBackendRetryTest::RunTest(const FString&)
{
	TestTrue(TEXT("Charges carry a key"), UDabdabaServerBackendSubsystem::RequiresIdempotencyKey(TEXT("srv_charge")));
	TestTrue(TEXT("Consumed items carry a key"), UDabdabaServerBackendSubsystem::RequiresIdempotencyKey(TEXT("srv_item_consume")));
	TestFalse(TEXT("Saves do not"), UDabdabaServerBackendSubsystem::RequiresIdempotencyKey(TEXT("srv_character_save")));
	TestNotEqual(TEXT("Keys are unique"), DabdabaNewIdempotencyKey(), DabdabaNewIdempotencyKey());
	TestEqual(TEXT("Keys are UUIDs"), DabdabaNewIdempotencyKey().Len(), 36);
	TestTrue(TEXT("Reconnect waits grow"), FDabdabaNakamaSocket::BackoffSeconds(3) > FDabdabaNakamaSocket::BackoffSeconds(1));
	TestTrue(TEXT("Up to a cap"), FDabdabaNakamaSocket::BackoffSeconds(50) <= 30.f);
	TestTrue(TEXT("A missing profile leads to the age gate"), UDabdabaBackendSubsystem::IsMissingProfileReason(TEXT("profile_missing")));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
