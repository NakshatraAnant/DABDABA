// Copyright DABDABA. All rights reserved.

#include "Core/DabdabaContentSubsystem.h"
#include "Dom/JsonObject.h"
#include "Engine/DataTable.h"
#include "GameFramework/Actor.h"
#include "History/DabdabaHistoryMissionDefinition.h"
#include "History/DabdabaHistoryRulesBridge.h"
#include "History/DabdabaHistorySessionLauncher.h"
#include "History/DabdabaHistoryTypes.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Rules/HistoryRules.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DabdabaHistoryTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ServerContext | EAutomationTestFlags::EngineFilter;

	UDataTable* LoadTable(FAutomationTestBase& Test, const TCHAR* File, UScriptStruct* RowStruct)
	{
		FString Text;
		const FString Path = FPaths::Combine(UDabdabaContentSubsystem::GetGeneratedContentDir(), File);
		if (!Test.TestTrue(FString::Printf(TEXT("Read %s"), File), FFileHelper::LoadFileToString(Text, *Path)))
		{
			return nullptr;
		}
		TArray<FString> Problems;
		UDataTable* Table = UDabdabaContentSubsystem::BuildTableFromJson(GetTransientPackage(), RowStruct, Text, FName(File), Problems);
		for (const FString& Problem : Problems)
		{
			Test.AddError(FString::Printf(TEXT("%s: %s"), File, *Problem));
		}
		return Table;
	}

	/** Every mission of the shipped data, built the way the subsystem builds it. */
	TArray<UDabdabaHistoryMissionDefinition*> LoadMissions(FAutomationTestBase& Test)
	{
		TArray<UDabdabaHistoryMissionDefinition*> Missions;
		UDataTable* Table = LoadTable(Test, TEXT("HistoryMissions.json"), FDabdabaHistoryMissionRow::StaticStruct());
		if (!Table)
		{
			return Missions;
		}
		Table->ForeachRow<FDabdabaHistoryMissionRow>(TEXT("DabdabaHistoryTests"), [&Test, &Missions](const FName& Key, const FDabdabaHistoryMissionRow& Row)
		{
			UDabdabaHistoryMissionDefinition* Mission = NewObject<UDabdabaHistoryMissionDefinition>();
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaHistoryDefinitionsTest, "Dabdaba.History.DefinitionsFollowTheRules", DabdabaHistoryTests::Flags)
bool FDabdabaHistoryDefinitionsTest::RunTest(const FString&)
{
	const UDataTable* Places = DabdabaHistoryTests::LoadTable(*this, TEXT("HistoryPlaces.json"), FDabdabaHistoryPlaceRow::StaticStruct());
	const TArray<UDabdabaHistoryMissionDefinition*> Missions = DabdabaHistoryTests::LoadMissions(*this);
	if (!Places || !TestEqual(TEXT("Quit India and twelve flagships"), Missions.Num(), 13))
	{
		return false;
	}
	TArray<const FDabdabaHistoryPlaceRow*> Rows;
	Places->ForeachRow<FDabdabaHistoryPlaceRow>(TEXT("DabdabaHistoryTests"), [&Rows](const FName&, const FDabdabaHistoryPlaceRow& Row) { Rows.Add(&Row); });
	TestEqual(TEXT("Dataset rows"), Rows.Num(), 128);
	for (const UDabdabaHistoryMissionDefinition* Mission : Missions)
	{
		for (const FString& Problem : Mission->ValidateAgainstRules(Rows))
		{
			AddError(FString::Printf(TEXT("%s: %s"), *Mission->MissionId.ToString(), *Problem));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaHistoryQuitIndiaTest, "Dabdaba.History.QuitIndiaIsNonViolent", DabdabaHistoryTests::Flags)
bool FDabdabaHistoryQuitIndiaTest::RunTest(const FString&)
{
	const TArray<UDabdabaHistoryMissionDefinition*> Missions = DabdabaHistoryTests::LoadMissions(*this);
	UDabdabaHistoryMissionDefinition* const* Found = Missions.FindByPredicate([](const UDabdabaHistoryMissionDefinition* M) { return M->MissionId == TEXT("quit_india_radio_1942"); });
	if (!TestNotNull(TEXT("Mission"), Found))
	{
		return false;
	}
	const UDabdabaHistoryMissionDefinition* Mission = *Found;
	TestTrue(TEXT("At H122"), Mission->PlaceIds.Contains(FName(TEXT("H122"))));
	TestTrue(TEXT("Playable now"), Mission->bFullyAuthored);
	TestFalse(TEXT("No player violence"), Mission->AllowsPlayerViolence());
	TestFalse(TEXT("No damage-dealing objective"), Mission->HasDamageDealingObjective());
	const FDabdabaHistoryLoadout* Loadout = Mission->FindLoadout(Mission->GetFirstPlayableSide());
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaHistoryKalingaTest, "Dabdaba.History.KalingaAftermathIsUnarmed", DabdabaHistoryTests::Flags)
bool FDabdabaHistoryKalingaTest::RunTest(const FString&)
{
	const TArray<UDabdabaHistoryMissionDefinition*> Missions = DabdabaHistoryTests::LoadMissions(*this);
	UDabdabaHistoryMissionDefinition* const* Found = Missions.FindByPredicate([](const UDabdabaHistoryMissionDefinition* M) { return M->MissionId == TEXT("flagship_01_kalinga"); });
	if (!TestNotNull(TEXT("Mission"), Found))
	{
		return false;
	}
	const UDabdabaHistoryMissionDefinition* Mission = *Found;
	TestEqual(TEXT("Seen through Vasu's eyes"), Mission->Ancestor, FName(TEXT("vasu")));
	TestTrue(TEXT("Begins and ends at the site today"), Mission->PresentObjectives.Contains(Mission->Objectives[0].Id) && Mission->PresentObjectives.Contains(Mission->Objectives.Last().Id));
	for (const FDabdabaHistoryObjective& Objective : Mission->Objectives)
	{
		const bool bFighting = Objective.Kind == EDabdabaHistoryObjectiveKind::Defend || Objective.Kind == EDabdabaHistoryObjectiveKind::Defeat;
		TestTrue(*(Objective.Id.ToString() + TEXT(": weapons only in the battle")), !bFighting || !Mission->UnarmedObjectives.Contains(Objective.Id));
		TestTrue(*(Objective.Id.ToString() + TEXT(": the aftermath is only watched")), Objective.Kind != EDabdabaHistoryObjectiveKind::Witness || Mission->UnarmedObjectives.Contains(Objective.Id));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaHistoryRewardsTest, "Dabdaba.History.RewardsAreNeverCashOrWeapons", DabdabaHistoryTests::Flags)
bool FDabdabaHistoryRewardsTest::RunTest(const FString&)
{
	for (const UDabdabaHistoryMissionDefinition* Mission : DabdabaHistoryTests::LoadMissions(*this))
	{
		TestTrue(FString::Printf(TEXT("%s has a reward"), *Mission->MissionId.ToString()), Mission->Rewards.Num() > 0);
		for (const FDabdabaHistoryReward& Reward : Mission->Rewards)
		{
			const FString What = FString::Printf(TEXT("%s: %s"), *Mission->MissionId.ToString(), *Reward.Id.ToString());
			TestTrue(What, Reward.Kind == EDabdabaHistoryRewardKind::Badge || Reward.Kind == EDabdabaHistoryRewardKind::GuideKnowledge
				|| Reward.Kind == EDabdabaHistoryRewardKind::PeriodCosmetic);
			for (const TCHAR* Word : {TEXT("cash"), TEXT("gold"), TEXT("weapon"), TEXT("ammo")})
			{
				TestFalse(What, Reward.Id.ToString().Contains(Word));
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaHistoryReturnSpotTest, "Dabdaba.History.ReturnKeepsTheSpot", DabdabaHistoryTests::Flags)
bool FDabdabaHistoryReturnSpotTest::RunTest(const FString&)
{
	const FTransform Start(FRotator(0.0, 137.5, 0.0), FVector(1234567.25, -765432.5, 812.0));
	const FDabdabaHistoryReturnSpot Sent = FDabdabaHistoryReturnSpot::FromTransform(TEXT("mumbai-1"), Start);

	TSharedRef<FJsonObject> Ticket = MakeShared<FJsonObject>();
	Ticket->SetStringField(TEXT("user_id"), TEXT("u-1"));
	Ticket->SetStringField(TEXT("mission_id"), TEXT("quit_india_radio_1942"));
	Ticket->SetStringField(TEXT("session_id"), TEXT("s-1"));
	Ticket->SetObjectField(TEXT("return"), Sent.ToJson());

	FDabdabaHistoryTicketInfo Info;
	if (!TestTrue(TEXT("Ticket parses"), FDabdabaHistoryTicketInfo::FromJson(Ticket, Info)))
	{
		return false;
	}
	const FTransform Back = Info.Return.ToTransform();
	TestEqual(TEXT("City server"), Info.Return.ServerId, FString(TEXT("mumbai-1")));
	TestTrue(TEXT("Same place"), Back.GetLocation().Equals(Start.GetLocation(), 0.1));
	TestTrue(TEXT("Same heading"), FMath::IsNearlyEqual(FRotator::NormalizeAxis(Back.Rotator().Yaw - 137.5), 0.0, 0.01));

	TestFalse(TEXT("A player without a hero still gets in"), Info.HeroLook.IsValid());
	Ticket->SetStringField(TEXT("hero_name"), TEXT("Asha Pawar"));
	Ticket->SetObjectField(TEXT("appearance"), MakeShared<FJsonObject>());
	TestTrue(TEXT("The hero comes along"), FDabdabaHistoryTicketInfo::FromJson(Ticket, Info) && Info.HeroLook.IsValid() && Info.HeroName == TEXT("Asha Pawar"));

	Ticket->RemoveField(TEXT("user_id"));
	TestFalse(TEXT("A ticket without a user is refused"), FDabdabaHistoryTicketInfo::FromJson(Ticket, Info));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaHistoryGrantTest, "Dabdaba.History.SessionGrant", DabdabaHistoryTests::Flags)
bool FDabdabaHistoryGrantTest::RunTest(const FString&)
{
	TSharedRef<FJsonObject> Json = MakeShared<FJsonObject>();
	Json->SetStringField(TEXT("session_id"), TEXT("s-1"));
	Json->SetStringField(TEXT("ticket"), TEXT("t-1"));
	Json->SetStringField(TEXT("host"), TEXT(""));
	Json->SetNumberField(TEXT("port"), 0);
	Json->SetStringField(TEXT("status"), TEXT("starting"));
	FDabdabaHistorySessionGrant Grant;
	TestTrue(TEXT("A server still starting is a valid answer"), FDabdabaHistorySessionGrant::FromJson(Json, Grant));
	TestFalse(TEXT("But nobody travels yet"), Grant.IsReady());

	Json->SetStringField(TEXT("status"), TEXT("ready"));
	TestFalse(TEXT("Ready without an address is refused"), FDabdabaHistorySessionGrant::FromJson(Json, Grant));
	Json->SetStringField(TEXT("host"), TEXT("127.0.0.1"));
	Json->SetNumberField(TEXT("port"), 7778);
	TestTrue(TEXT("Ready"), FDabdabaHistorySessionGrant::FromJson(Json, Grant) && Grant.IsReady() && Grant.Port == 7778);

	Json->SetStringField(TEXT("status"), TEXT("failed"));
	TestFalse(TEXT("A failed deployment is refused"), FDabdabaHistorySessionGrant::FromJson(Json, Grant));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaHistoryDamageRolesTest, "Dabdaba.History.ProtectedActorsCannotBeDamaged", DabdabaHistoryTests::Flags)
bool FDabdabaHistoryDamageRolesTest::RunTest(const FString&)
{
	namespace Rules = dabdaba::rules::history;
	for (const FName& Tag : {DabdabaHistoryTags::Civilian, DabdabaHistoryTags::PlaceOfWorship, DabdabaHistoryTags::SacredFigure})
	{
		AActor* Actor = DabdabaHistoryTests::MakeTagged(Tag);
		// A wrong second tag must not remove the protection.
		Actor->Tags.Add(DabdabaHistoryTags::Enemy);
		const Rules::EActorRole TargetRole = DabdabaHistoryBridge::RoleOf(Actor);
		TestTrue(Tag.ToString(), Rules::IsAlwaysProtected(TargetRole));
		TestFalse(Tag.ToString(), Rules::CanDamage(Rules::EMissionType::Battle, Rules::EActorRole::Player, TargetRole));
	}
	const Rules::EActorRole Enemy = DabdabaHistoryBridge::RoleOf(DabdabaHistoryTests::MakeTagged(DabdabaHistoryTags::Enemy));
	const Rules::EActorRole Ally = DabdabaHistoryBridge::RoleOf(DabdabaHistoryTests::MakeTagged(DabdabaHistoryTags::Ally));
	const Rules::EActorRole Untagged = DabdabaHistoryBridge::RoleOf(DabdabaHistoryTests::MakeTagged(NAME_None));
	TestTrue(TEXT("Armies fight in a battle"), Rules::CanDamage(Rules::EMissionType::Battle, Rules::EActorRole::Player, Enemy));
	TestFalse(TEXT("No friendly fire"), Rules::CanDamage(Rules::EMissionType::Battle, Rules::EActorRole::Player, Ally));
	TestFalse(TEXT("Nothing untagged"), Rules::CanDamage(Rules::EMissionType::Battle, Rules::EActorRole::Player, Untagged));
	TestFalse(TEXT("No damage in a non-violent mission"), Rules::CanDamage(Rules::EMissionType::NonViolent, Rules::EActorRole::Player, Enemy));
	TestFalse(TEXT("No damage in a witness mission"), Rules::CanDamage(Rules::EMissionType::Witness, Rules::EActorRole::Player, Enemy));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaHistoryLevelUrlTest, "Dabdaba.History.SessionLevelUrl", DabdabaHistoryTests::Flags)
bool FDabdabaHistoryLevelUrlTest::RunTest(const FString&)
{
	TestEqual(TEXT("URL"), UDabdabaHistorySessionLauncher::MakeLevelUrl(TEXT("/Game/Maps/History/QuitIndia1942/QuitIndia1942"), TEXT("quit_india_radio_1942")),
		FString(TEXT("/Game/Maps/History/QuitIndia1942/QuitIndia1942?game=/Script/Dabdaba.DabdabaHistoryGameMode?mission=quit_india_radio_1942")));
	TestTrue(TEXT("No level, no URL"), UDabdabaHistorySessionLauncher::MakeLevelUrl(FString(), TEXT("quit_india_radio_1942")).IsEmpty());
	TestTrue(TEXT("No mission, no URL"), UDabdabaHistorySessionLauncher::MakeLevelUrl(TEXT("/Game/Maps/X"), NAME_None).IsEmpty());
	return true;
}

#endif
