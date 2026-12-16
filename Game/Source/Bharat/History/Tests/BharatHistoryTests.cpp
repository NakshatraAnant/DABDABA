// Copyright [Working title]. All rights reserved.

#include "Core/BharatContentSubsystem.h"
#include "Dom/JsonObject.h"
#include "Engine/DataTable.h"
#include "GameFramework/Actor.h"
#include "History/BharatHistoryMissionDefinition.h"
#include "History/BharatHistoryRulesBridge.h"
#include "History/BharatHistorySessionLauncher.h"
#include "History/BharatHistoryTypes.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Rules/HistoryRules.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace BharatHistoryTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ServerContext | EAutomationTestFlags::EngineFilter;

	UDataTable* LoadTable(FAutomationTestBase& Test, const TCHAR* File, UScriptStruct* RowStruct)
	{
		FString Text;
		const FString Path = FPaths::Combine(UBharatContentSubsystem::GetGeneratedContentDir(), File);
		if (!Test.TestTrue(FString::Printf(TEXT("Read %s"), File), FFileHelper::LoadFileToString(Text, *Path)))
		{
			return nullptr;
		}
		TArray<FString> Problems;
		UDataTable* Table = UBharatContentSubsystem::BuildTableFromJson(GetTransientPackage(), RowStruct, Text, FName(File), Problems);
		for (const FString& Problem : Problems)
		{
			Test.AddError(FString::Printf(TEXT("%s: %s"), File, *Problem));
		}
		return Table;
	}

	/** Every mission of the shipped data, built the way the subsystem builds it. */
	TArray<UBharatHistoryMissionDefinition*> LoadMissions(FAutomationTestBase& Test)
	{
		TArray<UBharatHistoryMissionDefinition*> Missions;
		UDataTable* Table = LoadTable(Test, TEXT("HistoryMissions.json"), FBharatHistoryMissionRow::StaticStruct());
		if (!Table)
		{
			return Missions;
		}
		Table->ForeachRow<FBharatHistoryMissionRow>(TEXT("BharatHistoryTests"), [&Test, &Missions](const FName& Key, const FBharatHistoryMissionRow& Row)
		{
			UBharatHistoryMissionDefinition* Mission = NewObject<UBharatHistoryMissionDefinition>();
			TArray<FString> Problems;
			Mission->InitFromRow(Row, Problems);
			for (const FString& Problem : Problems)
			{
				Test.AddError(FString::Printf(TEXT("%s: %s"), *Key.ToString(), *Problem));
			}
			Missions.Add(Mission);
		});
		return Missions;
	}

	AActor* MakeTagged(FName Tag)
	{
		AActor* Actor = NewObject<AActor>();
		if (!Tag.IsNone())
		{
			Actor->Tags.Add(Tag);
		}
		return Actor;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatHistoryDefinitionsTest, "Bharat.History.DefinitionsFollowTheRules", BharatHistoryTests::Flags)
bool FBharatHistoryDefinitionsTest::RunTest(const FString&)
{
	const UDataTable* Places = BharatHistoryTests::LoadTable(*this, TEXT("HistoryPlaces.json"), FBharatHistoryPlaceRow::StaticStruct());
	const TArray<UBharatHistoryMissionDefinition*> Missions = BharatHistoryTests::LoadMissions(*this);
	if (!Places || !TestEqual(TEXT("Quit India and twelve flagships"), Missions.Num(), 13))
	{
		return false;
	}
	TArray<const FBharatHistoryPlaceRow*> Rows;
	Places->ForeachRow<FBharatHistoryPlaceRow>(TEXT("BharatHistoryTests"), [&Rows](const FName&, const FBharatHistoryPlaceRow& Row) { Rows.Add(&Row); });
	TestEqual(TEXT("Dataset rows"), Rows.Num(), 128);
	for (const UBharatHistoryMissionDefinition* Mission : Missions)
	{
		for (const FString& Problem : Mission->ValidateAgainstRules(Rows))
		{
			AddError(FString::Printf(TEXT("%s: %s"), *Mission->MissionId.ToString(), *Problem));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatHistoryQuitIndiaTest, "Bharat.History.QuitIndiaIsNonViolent", BharatHistoryTests::Flags)
bool FBharatHistoryQuitIndiaTest::RunTest(const FString&)
{
	const TArray<UBharatHistoryMissionDefinition*> Missions = BharatHistoryTests::LoadMissions(*this);
	UBharatHistoryMissionDefinition* const* Found = Missions.FindByPredicate([](const UBharatHistoryMissionDefinition* M) { return M->MissionId == TEXT("quit_india_radio_1942"); });
	if (!TestNotNull(TEXT("Mission"), Found))
	{
		return false;
	}
	const UBharatHistoryMissionDefinition* Mission = *Found;
	TestTrue(TEXT("At H122"), Mission->PlaceIds.Contains(FName(TEXT("H122"))));
	TestTrue(TEXT("Playable now"), Mission->bFullyAuthored);
	TestFalse(TEXT("No player violence"), Mission->AllowsPlayerViolence());
	TestFalse(TEXT("No damage-dealing objective"), Mission->HasDamageDealingObjective());
	const FBharatHistoryLoadout* Loadout = Mission->FindLoadout(Mission->GetFirstPlayableSide());
	TestTrue(TEXT("Players carry no weapons"), Loadout && Loadout->Weapons.Num() == 0);
	TestEqual(TEXT("Announced wavelength"), Mission->Mechanics.TargetWavelengthM, 42.34f, 0.001f);
	TestTrue(TEXT("The outcome is fixed"), Mission->bOutcomeLocked && !Mission->HistoricalOutcome.IsEmpty());
	TestTrue(TEXT("The parts are contraband"), Mission->Mechanics.ContrabandItems.Contains(FName(TEXT("item_radio_part"))));
	TestTrue(TEXT("The packed set can be hidden"), Mission->Mechanics.ConcealmentItems.Contains(FName(TEXT("transmitter_trunk"))));
	for (const FName& Id : Mission->Mechanics.VansActiveDuring)
	{
		TestNotNull(TEXT("Vans hunt during a real objective"), Mission->FindObjective(Id));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatHistoryRewardsTest, "Bharat.History.RewardsAreNeverCashOrWeapons", BharatHistoryTests::Flags)
bool FBharatHistoryRewardsTest::RunTest(const FString&)
{
	for (const UBharatHistoryMissionDefinition* Mission : BharatHistoryTests::LoadMissions(*this))
	{
		TestTrue(FString::Printf(TEXT("%s has a reward"), *Mission->MissionId.ToString()), Mission->Rewards.Num() > 0);
		for (const FBharatHistoryReward& Reward : Mission->Rewards)
		{
			const FString What = FString::Printf(TEXT("%s: %s"), *Mission->MissionId.ToString(), *Reward.Id.ToString());
			TestTrue(What, Reward.Kind == EBharatHistoryRewardKind::Badge || Reward.Kind == EBharatHistoryRewardKind::GuideKnowledge
				|| Reward.Kind == EBharatHistoryRewardKind::PeriodCosmetic);
			for (const TCHAR* Word : {TEXT("cash"), TEXT("gold"), TEXT("weapon"), TEXT("ammo")})
			{
				TestFalse(What, Reward.Id.ToString().Contains(Word));
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatHistoryReturnSpotTest, "Bharat.History.ReturnKeepsTheSpot", BharatHistoryTests::Flags)
bool FBharatHistoryReturnSpotTest::RunTest(const FString&)
{
	const FTransform Start(FRotator(0.0, 137.5, 0.0), FVector(1234567.25, -765432.5, 812.0));
	const FBharatHistoryReturnSpot Sent = FBharatHistoryReturnSpot::FromTransform(TEXT("mumbai-1"), Start);

	TSharedRef<FJsonObject> Ticket = MakeShared<FJsonObject>();
	Ticket->SetStringField(TEXT("user_id"), TEXT("u-1"));
	Ticket->SetStringField(TEXT("mission_id"), TEXT("quit_india_radio_1942"));
	Ticket->SetStringField(TEXT("session_id"), TEXT("s-1"));
	Ticket->SetObjectField(TEXT("return"), Sent.ToJson());

	FBharatHistoryTicketInfo Info;
	if (!TestTrue(TEXT("Ticket parses"), FBharatHistoryTicketInfo::FromJson(Ticket, Info)))
	{
		return false;
	}
	const FTransform Back = Info.Return.ToTransform();
	TestEqual(TEXT("City server"), Info.Return.ServerId, FString(TEXT("mumbai-1")));
	TestTrue(TEXT("Same place"), Back.GetLocation().Equals(Start.GetLocation(), 0.1));
	TestTrue(TEXT("Same heading"), FMath::IsNearlyEqual(FRotator::NormalizeAxis(Back.Rotator().Yaw - 137.5), 0.0, 0.01));

	Ticket->RemoveField(TEXT("user_id"));
	TestFalse(TEXT("A ticket without a user is refused"), FBharatHistoryTicketInfo::FromJson(Ticket, Info));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatHistoryGrantTest, "Bharat.History.SessionGrant", BharatHistoryTests::Flags)
bool FBharatHistoryGrantTest::RunTest(const FString&)
{
	TSharedRef<FJsonObject> Json = MakeShared<FJsonObject>();
	Json->SetStringField(TEXT("session_id"), TEXT("s-1"));
	Json->SetStringField(TEXT("ticket"), TEXT("t-1"));
	Json->SetStringField(TEXT("host"), TEXT(""));
	Json->SetNumberField(TEXT("port"), 0);
	Json->SetStringField(TEXT("status"), TEXT("starting"));
	FBharatHistorySessionGrant Grant;
	TestTrue(TEXT("A server still starting is a valid answer"), FBharatHistorySessionGrant::FromJson(Json, Grant));
	TestFalse(TEXT("But nobody travels yet"), Grant.IsReady());

	Json->SetStringField(TEXT("status"), TEXT("ready"));
	TestFalse(TEXT("Ready without an address is refused"), FBharatHistorySessionGrant::FromJson(Json, Grant));
	Json->SetStringField(TEXT("host"), TEXT("127.0.0.1"));
	Json->SetNumberField(TEXT("port"), 7778);
	TestTrue(TEXT("Ready"), FBharatHistorySessionGrant::FromJson(Json, Grant) && Grant.IsReady() && Grant.Port == 7778);

	Json->SetStringField(TEXT("status"), TEXT("failed"));
	TestFalse(TEXT("A failed deployment is refused"), FBharatHistorySessionGrant::FromJson(Json, Grant));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatHistoryDamageRolesTest, "Bharat.History.ProtectedActorsCannotBeDamaged", BharatHistoryTests::Flags)
bool FBharatHistoryDamageRolesTest::RunTest(const FString&)
{
	namespace Rules = bharat::rules::history;
	for (const FName& Tag : {BharatHistoryTags::Civilian, BharatHistoryTags::PlaceOfWorship, BharatHistoryTags::SacredFigure})
	{
		AActor* Actor = BharatHistoryTests::MakeTagged(Tag);
		// A wrong second tag must not remove the protection.
		Actor->Tags.Add(BharatHistoryTags::Enemy);
		const Rules::EActorRole TargetRole = BharatHistoryBridge::RoleOf(Actor);
		TestTrue(Tag.ToString(), Rules::IsAlwaysProtected(TargetRole));
		TestFalse(Tag.ToString(), Rules::CanDamage(Rules::EMissionType::Battle, Rules::EActorRole::Player, TargetRole));
	}
	const Rules::EActorRole Enemy = BharatHistoryBridge::RoleOf(BharatHistoryTests::MakeTagged(BharatHistoryTags::Enemy));
	const Rules::EActorRole Ally = BharatHistoryBridge::RoleOf(BharatHistoryTests::MakeTagged(BharatHistoryTags::Ally));
	const Rules::EActorRole Untagged = BharatHistoryBridge::RoleOf(BharatHistoryTests::MakeTagged(NAME_None));
	TestTrue(TEXT("Armies fight in a battle"), Rules::CanDamage(Rules::EMissionType::Battle, Rules::EActorRole::Player, Enemy));
	TestFalse(TEXT("No friendly fire"), Rules::CanDamage(Rules::EMissionType::Battle, Rules::EActorRole::Player, Ally));
	TestFalse(TEXT("Nothing untagged"), Rules::CanDamage(Rules::EMissionType::Battle, Rules::EActorRole::Player, Untagged));
	TestFalse(TEXT("No damage in a non-violent mission"), Rules::CanDamage(Rules::EMissionType::NonViolent, Rules::EActorRole::Player, Enemy));
	TestFalse(TEXT("No damage in a witness mission"), Rules::CanDamage(Rules::EMissionType::Witness, Rules::EActorRole::Player, Enemy));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatHistoryLevelUrlTest, "Bharat.History.SessionLevelUrl", BharatHistoryTests::Flags)
bool FBharatHistoryLevelUrlTest::RunTest(const FString&)
{
	TestEqual(TEXT("URL"), UBharatHistorySessionLauncher::MakeLevelUrl(TEXT("/Game/Maps/History/QuitIndia1942/QuitIndia1942"), TEXT("quit_india_radio_1942")),
		FString(TEXT("/Game/Maps/History/QuitIndia1942/QuitIndia1942?game=/Script/Bharat.BharatHistoryGameMode?mission=quit_india_radio_1942")));
	TestTrue(TEXT("No level, no URL"), UBharatHistorySessionLauncher::MakeLevelUrl(FString(), TEXT("quit_india_radio_1942")).IsEmpty());
	TestTrue(TEXT("No mission, no URL"), UBharatHistorySessionLauncher::MakeLevelUrl(TEXT("/Game/Maps/X"), NAME_None).IsEmpty());
	return true;
}

#endif
