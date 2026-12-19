// Copyright DABDABA. All rights reserved.

#include "World/DabdabaTrafficTypes.h"

#include "Rules/TrafficRules.h"

UDabdabaTrafficVisualSet* UDabdabaTrafficVisualSet::Load()
{
	static TWeakObjectPtr<UDabdabaTrafficVisualSet> Cached;
	if (!Cached.IsValid())
	{
		Cached = LoadObject<UDabdabaTrafficVisualSet>(nullptr, AssetPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Cached.IsValid())
		{
			static bool bWarned = false;
			if (!bWarned)
			{
				bWarned = true;
				UE_LOG(LogDabdabaTraffic, Warning, TEXT("%s is missing: ambient traffic uses placeholder boxes (docs/manual/WS-E.md)."), AssetPath);
			}
		}
	}
	return Cached.Get();
}

uint64 FDabdabaTrafficPopulation::AgentSeed(const FDabdabaTrafficSettingsRow& Settings, const FDabdabaTrafficAgentRef& Ref)
{
	const uint32 Stream = (Ref.bPedestrian ? PedestrianStreamBase : CarStreamBase) + static_cast<uint32>(FMath::Max(Ref.Index, 0));
	return dabdaba::rules::TileSeed(static_cast<uint64>(Settings.WorldSeed), {Ref.Tile.X, Ref.Tile.Y}, Ref.Epoch, Stream);
}

FName FDabdabaTrafficPopulation::PickVehicleRow(uint64 Seed, const TArray<TPair<FName, float>>& Mix)
{
	std::vector<double> Weights;
	Weights.reserve(Mix.Num());
	for (const TPair<FName, float>& Entry : Mix)
	{
		Weights.push_back(Entry.Value);
	}
	dabdaba::rules::FTrafficRng Rng(Seed);
	const int Picked = Rng.NextWeighted(Weights);
	return Picked >= 0 ? Mix[Picked].Key : FName(TEXT("car_hatch"));
}

EDabdabaCrowdRoutine FDabdabaTrafficPopulation::PickRoutine(uint64 Seed)
{
	// Weights roughly follow who is on a south Mumbai street: commuters and shoppers dominate.
	dabdaba::rules::FTrafficRng Rng(Seed);
	const int Picked = Rng.NextWeighted({35.0, 25.0, 10.0, 8.0, 12.0, 10.0});
	return static_cast<EDabdabaCrowdRoutine>(FMath::Clamp(Picked, 0, 5));
}

namespace
{
	template <typename TItem, typename TLengthFn>
	bool PickWeighted(uint64 Seed, int32 Respawn, const TArray<TItem>& Items, TLengthFn Length, int32& OutIndex, float& OutDistance)
	{
		if (Items.Num() == 0)
		{
			return false;
		}
		dabdaba::rules::FTrafficRng Rng(Seed ^ (0xA5A5A5A5ull * static_cast<uint64>(Respawn + 1)));
		Rng.NextU64(); // the first draw is the agent's kind
		std::vector<double> Weights;
		Weights.reserve(Items.Num());
		for (const TItem& Item : Items)
		{
			Weights.push_back(Length(Item));
		}
		const int Picked = Rng.NextWeighted(Weights);
		if (Picked < 0)
		{
			return false;
		}
		OutIndex = Picked;
		OutDistance = static_cast<float>(Rng.NextUnit() * Weights[static_cast<size_t>(Picked)]);
		return true;
	}
}

bool FDabdabaTrafficPopulation::PickLaneSpawn(uint64 Seed, int32 Respawn, const FDabdabaRoadTile& Tile, int32& OutLane, float& OutDistance)
{
	return PickWeighted(Seed, Respawn, Tile.Lanes, [](const FDabdabaRoadLane& Lane) { return static_cast<double>(Lane.Line.Length()); }, OutLane, OutDistance);
}

bool FDabdabaTrafficPopulation::PickFootpathSpawn(uint64 Seed, int32 Respawn, const FDabdabaRoadTile& Tile, int32& OutPath, float& OutDistance)
{
	return PickWeighted(Seed, Respawn, Tile.Footpaths, [](const FDabdabaFootpath& Path) { return Path.bCrossing ? 0.0 : static_cast<double>(Path.Line.Length()); }, OutPath, OutDistance);
}

float FDabdabaTrafficPopulation::HourFactor(const UDataTable* HourlyTable, float GameHour, bool bPedestrians)
{
	float Factors[24];
	for (float& Factor : Factors)
	{
		Factor = 1.f;
	}
	if (HourlyTable)
	{
		HourlyTable->ForeachRow<FDabdabaHourlyDensityRow>(TEXT("HourFactor"), [&Factors, bPedestrians](const FName&, const FDabdabaHourlyDensityRow& Row)
		{
			if (Row.Hour >= 0 && Row.Hour < 24)
			{
				Factors[Row.Hour] = bPedestrians ? Row.Pedestrians : Row.Cars;
			}
		});
	}
	const float Hour = FMath::Fmod(FMath::Fmod(GameHour, 24.f) + 24.f, 24.f);
	const int32 Lower = FMath::FloorToInt32(Hour) % 24;
	const int32 Upper = (Lower + 1) % 24;
	return FMath::Lerp(Factors[Lower], Factors[Upper], Hour - FMath::FloorToFloat(Hour));
}
