// Copyright DABDABA. All rights reserved.

#include "Core/DabdabaContentSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Rules/WeatherRules.h"
#include "World/DabdabaCrowdSubsystem.h"
#include "World/DabdabaRoadGraph.h"
#include "World/DabdabaRoadGraphSubsystem.h"
#include "World/DabdabaWorldTypes.h"
#include "World/DabdabaZoneSubsystem.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags WorldTestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ServerContext | EAutomationTestFlags::EngineFilter;

	/** One straight 100 m lane along +X with a signal at its end, metres as the map pipeline writes them. */
	const TCHAR* TileJson = TEXT(R"({
		"schema": "dabdaba.roadgraph/1",
		"tile": { "x": 0, "y": 0 },
		"signals": [ { "id": "sig_1", "junction_id": "j1", "plan": "two_phase", "offset_s": 0, "position": [100, 0, 0] } ],
		"lanes": [ { "id": "l1", "points": [[0, 0, 0], [100, 0, 0]], "speed_limit_kmh": 50, "one_way": true, "signal_id": "sig_1", "signal_group": 0, "stop_line_back_m": 4 } ],
		"footpaths": [],
		"no_parking": [ { "id": "np1", "polygon": [[10, 10], [20, 10], [20, 20], [10, 20]] } ]
	})");

	UWorld* MakeWorld()
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("DabdabaWorldTest"));
		GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
		World->InitializeActorsForPlay(FURL());
		return World;
	}

	void DropWorld(UWorld* World)
	{
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaRoadGraphParseTest, "Dabdaba.World.RoadGraph.Parse", WorldTestFlags)
bool FDabdabaRoadGraphParseTest::RunTest(const FString&)
{
	FDabdabaRoadTile Tile;
	FString Error;
	TestTrue(TEXT("valid tile parses"), FDabdabaRoadGraphJson::ParseTile(TileJson, Tile, Error));
	if (!TestEqual(TEXT("one lane"), Tile.Lanes.Num(), 1))
	{
		return false;
	}
	TestEqual(TEXT("lane length in cm"), Tile.Lanes[0].Line.Length(), 10000.f, 1.f);
	TestEqual(TEXT("stop line 4 m before the end"), Tile.Lanes[0].StopLineDistance, 9600.f, 1.f);
	TestEqual(TEXT("signal found"), Tile.Lanes[0].SignalIndex, 0);
	TestTrue(TEXT("no-parking inside"), Tile.NoParking.Num() == 1 && Tile.NoParking[0].Contains(FVector(1500.0, 1500.0, 0.0)));
	TestFalse(TEXT("no-parking outside"), Tile.NoParking.Num() == 1 && Tile.NoParking[0].Contains(FVector(2500.0, 1500.0, 0.0)));

	TestFalse(TEXT("wrong schema refused"), FDabdabaRoadGraphJson::ParseTile(TEXT("{\"schema\":\"other/1\"}"), Tile, Error));
	TestFalse(TEXT("the refusal says why"), Error.IsEmpty());
	TestFalse(TEXT("broken JSON refused"), FDabdabaRoadGraphJson::ParseTile(TEXT("{"), Tile, Error));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaSignalSyncTest, "Dabdaba.World.Signals.SameOnEveryMachine", WorldTestFlags)
bool FDabdabaSignalSyncTest::RunTest(const FString&)
{
	// Two worlds stand for a server and a phone: same tile, same clock, so the lights must agree without replication.
	UWorld* Worlds[2] = {MakeWorld(), MakeWorld()};
	UDabdabaRoadGraphSubsystem* Roads[2] = {};
	for (int32 Index = 0; Index < 2; ++Index)
	{
		Roads[Index] = Worlds[Index]->GetSubsystem<UDabdabaRoadGraphSubsystem>();
		if (TestNotNull(TEXT("road graph subsystem"), Roads[Index]))
		{
			TSharedRef<FDabdabaRoadGraphMemoryLoader> Loader = MakeShared<FDabdabaRoadGraphMemoryLoader>();
			Loader->TilesJson.Add(FIntPoint::ZeroValue, TileJson);
			Roads[Index]->SetLoader(Loader);
		}
	}
	if (Roads[0] && Roads[1] && TestEqual(TEXT("signal loaded"), Roads[0]->GetTile(FIntPoint::ZeroValue).Signals.Num(), 1) && Roads[1]->GetTile(FIntPoint::ZeroValue).Signals.Num() == 1)
	{
		const FDabdabaRoadSignal Signal = Roads[0]->GetTile(FIntPoint::ZeroValue).Signals[0];
		const FDabdabaRoadSignal Other = Roads[1]->GetTile(FIntPoint::ZeroValue).Signals[0];
		bool bGreenSeen = false;
		bool bRedSeen = false;
		bool bSame = true;
		bool bNeverBothGo = true;
		for (int32 Second = 0; Second < 300; ++Second)
		{
			const double Now = 1790000000.0 + Second;
			const dabdaba::rules::FSignalState A = Roads[0]->GetSignalState(Signal, 0, Now);
			const dabdaba::rules::FSignalState B = Roads[1]->GetSignalState(Other, 0, Now);
			const dabdaba::rules::FSignalState Cross = Roads[0]->GetSignalState(Signal, 1, Now);
			bSame &= A.Light == B.Light && A.SecondsRemaining == B.SecondsRemaining && A.bPedestrianWalk == B.bPedestrianWalk;
			bNeverBothGo &= A.Light == dabdaba::rules::ESignalLight::Red || Cross.Light == dabdaba::rules::ESignalLight::Red;
			bGreenSeen |= A.Light == dabdaba::rules::ESignalLight::Green;
			bRedSeen |= A.Light == dabdaba::rules::ESignalLight::Red;
		}
		TestTrue(TEXT("both machines show the same light"), bSame);
		TestTrue(TEXT("crossing approaches never go together"), bNeverBothGo);
		TestTrue(TEXT("the light changes"), bGreenSeen && bRedSeen);

		const FDabdabaLaneHit Lane = Roads[0]->FindNearestLane(FVector(5000.0, 100.0, 0.0), 500.f);
		TestTrue(TEXT("lane found"), Lane.IsValid());
		TestFalse(TEXT("no lane far away"), Roads[0]->FindNearestLane(FVector(5000.0, 5000.0, 0.0), 500.f).IsValid());
		TestTrue(TEXT("no-parking area found"), Roads[0]->IsNoParking(FVector(1500.0, 1500.0, 0.0)));
	}
	DropWorld(Worlds[0]);
	DropWorld(Worlds[1]);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaWeatherSeasonTest, "Dabdaba.World.Weather.SeasonsFromData", WorldTestFlags)
bool FDabdabaWeatherSeasonTest::RunTest(const FString&)
{
	FString Json;
	if (!TestTrue(TEXT("WeatherClimate.json is generated"), FFileHelper::LoadFileToString(Json, *(FPaths::ProjectContentDir() / TEXT("Data/Generated/WeatherClimate.json")))))
	{
		return false;
	}
	TArray<FString> Problems;
	const UDataTable* Table = UDabdabaContentSubsystem::BuildTableFromJson(GetTransientPackage(), FDabdabaClimateRow::StaticStruct(), Json, TEXT("DT_ClimateTest"), Problems);
	if (!TestNotNull(TEXT("climate table"), Table))
	{
		return false;
	}
	TestEqual(TEXT("climate has no import problems"), Problems.Num(), 0);
	const dabdaba::rules::FClimateTable Climate = FDabdabaWorldStatics::ClimateFromTable(Table);
	auto RainyShare = [&Climate](const FDateTime& Start)
	{
		int32 Wet = 0;
		for (int32 Cell = 0; Cell < 1000; ++Cell)
		{
			Wet += dabdaba::rules::WeatherAt(Start.ToUnixTimestamp() + Cell * 600, Climate, 20261215).RainIntensity > 0.0 ? 1 : 0;
		}
		return Wet / 1000.0;
	};
	const double July = RainyShare(FDateTime(2026, 7, 10));
	const double January = RainyShare(FDateTime(2026, 1, 10));
	TestTrue(TEXT("July is far wetter than January"), July > 0.25 && July > January * 5.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaZoneIdTest, "Dabdaba.World.Zones.IdsAndPolygons", WorldTestFlags)
bool FDabdabaZoneIdTest::RunTest(const FString&)
{
	for (const TCHAR* Id : {TEXT("terminus_square"), TEXT("bazaar_lanes"), TEXT("chawl_blocks"), TEXT("sea_face"), TEXT("harbour_docks"), TEXT("business_strip")})
	{
		TestEqual(FString::Printf(TEXT("%s round trip"), Id), FDabdabaWorldStatics::ZoneToId(FDabdabaWorldStatics::ZoneFromId(Id)), FName(Id));
	}
	const TArray<FVector2D> Square = {FVector2D(0, 0), FVector2D(100, 0), FVector2D(100, 100), FVector2D(0, 100)};
	TestTrue(TEXT("inside"), UDabdabaZoneSubsystem::PolygonContains(Square, FVector2D(50, 50)));
	TestFalse(TEXT("outside"), UDabdabaZoneSubsystem::PolygonContains(Square, FVector2D(150, 50)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaCrowdScheduleTest, "Dabdaba.World.Crowd.Schedule", WorldTestFlags)
bool FDabdabaCrowdScheduleTest::RunTest(const FString&)
{
	using S = UDabdabaCrowdSubsystem;
	TestTrue(TEXT("commuters travel at 8"), S::ActivityFor(EDabdabaCrowdRoutine::Commuter, 8, false, false) == EDabdabaCrowdActivity::Commute);
	TestTrue(TEXT("commuters work at noon"), S::ActivityFor(EDabdabaCrowdRoutine::Commuter, 12, false, false) == EDabdabaCrowdActivity::Work);
	TestTrue(TEXT("rain sends people to shelter"), S::ActivityFor(EDabdabaCrowdRoutine::Shopper, 12, true, false) == EDabdabaCrowdActivity::Shelter);
	TestTrue(TEXT("an umbrella keeps them shopping"), S::ActivityFor(EDabdabaCrowdRoutine::Shopper, 12, true, true) == EDabdabaCrowdActivity::Shop);
	TestTrue(TEXT("vendors stay at the stall"), S::ActivityFor(EDabdabaCrowdRoutine::Vendor, 12, true, false) == EDabdabaCrowdActivity::Work);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
