// Copyright DABDABA. All rights reserved.
//
// How the light, air and wear of the game look at a moment (docs/07_Look_bible.md): which light presets are blended,
// how windy it is, how wet people get and how dirty vehicles are. The values themselves are in data/tables/look.json.

#pragma once

#include "Rules/WeatherRules.h"

#include <array>
#include <cstdint>

namespace dabdaba::rules
{
	/** Order of the presets in look.json. */
	enum class ELookPreset : std::uint8_t
	{
		Dawn,
		Noon,
		Golden,
		BlueHour,
		Night,
		Monsoon,
		Haze,
		Count
	};

	inline constexpr std::size_t LookPresetCount = static_cast<std::size_t>(ELookPreset::Count);
	using FLookWeights = std::array<double, LookPresetCount>;

	struct FLookMoment
	{
		double SunElevationDeg = 0.0;
		/** The sun is still climbing. */
		bool bMorning = true;
		int Month = 1;
		double Rain = 0.0;
		double Haze = 0.0;
	};

	/** Share of each light preset, adding up to 1. Changes smoothly, so the light never jumps. */
	FLookWeights LookWeights(const FLookMoment& Moment);

	/** Share of four baked light keys (dawn, noon, dusk, night), adding up to 1, for the baked lighting option. */
	std::array<double, 4> BakedLightWeights(double SunElevationDeg, bool bMorning);

	struct FWind
	{
		/** Metres a second. */
		double Speed = 0.0;
		/** Where the wind blows to, degrees clockwise from north. */
		double TowardsDeg = 0.0;
	};

	/** Mumbai's wind: the south-west monsoon, sea breeze on dry afternoons, calm nights. The same on every phone. */
	FWind WindAt(std::int64_t ServerUnixSeconds, double Rain, std::uint64_t WorldSeed);

	struct FBodyWetness
	{
		/** Water in clothes and hair, 0..1. */
		double Wet = 0.0;
		/** Sweat on skin, 0..1. */
		double Sweat = 0.0;
	};

	struct FBodyAir
	{
		double Rain = 0.0;
		double TemperatureC = 30.0;
		double Humidity = 0.6;
		/** Standing water around the feet, metres. */
		double WaterDepthM = 0.0;
		/** Under a roof or in a vehicle with one. */
		bool bSheltered = false;
		/** 0 resting .. 1 sprinting. */
		double Effort = 0.0;
	};

	/** Moves a body's wetness on by some seconds. Any step length gives the same result. */
	FBodyWetness StepBodyWetness(const FBodyWetness& Now, const FBodyAir& Air, double Seconds);

	struct FVehicleWear
	{
		/** Dust all over, 0..1. */
		double Dirt = 0.0;
		/** Mud low on the body, 0..1. */
		double Mud = 0.0;
		/** Dents and scratches, 0..1. */
		double Dents = 0.0;
		/** Sun-bleached paint, 0..1. */
		double Fade = 0.0;
		/** Which sticker: -1 is none. */
		int Sticker = -1;
		/** A bit per accessory. */
		std::uint32_t Accessories = 0;
	};

	/** A vehicle's wear from its own seed, its damage (0 new .. 1 wrecked) and the weather. */
	FVehicleWear VehicleWear(std::uint64_t Seed, double Damage, double Rain, double Haze, int StickerCount, int AccessoryCount);

	enum class ECrowdRing : std::uint8_t
	{
		/** Full people with sound and behaviour. */
		Near,
		/** Simple walkers (Mass Entity). */
		Far,
		/** Flat cards. */
		Card,
		Hidden
	};

	/** How a person at a distance is drawn. The draw distance is the graphics tier's. */
	ECrowdRing CrowdRing(double DistanceM, double DrawDistanceM);
}
