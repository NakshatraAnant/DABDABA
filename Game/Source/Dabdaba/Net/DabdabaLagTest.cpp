// Copyright Dabdaba project. All rights reserved.

#include "Net/DabdabaLagTest.h"

#include "Character/DabdabaCharacterMovementComponent.h"
#include "Character/DabdabaCharacterSettings.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "Math/RandomStream.h"

namespace
{
	constexpr double MoveInterval = 1.0 / 30.0;
	/** The engine's default tolerance: MAXPOSITIONERRORSQUARED = 3. */
	constexpr double AllowedErrorSquared = 3.0;
	/** The client stands still at the end so every lost move is made good. */
	constexpr double SettleSeconds = 3.0;

	struct FSimMove
	{
		double TimeStamp = 0.0;
		double DeltaTime = 0.0;
		FVector Direction = FVector::ZeroVector;
		bool bSprint = false;
		FVector ClaimedLocation = FVector::ZeroVector;
	};

	struct FSimBody
	{
		FVector Location = FVector::ZeroVector;
		float Stamina = 0.f;
		bool bExhausted = false;

		float Step(const FVector& Direction, bool bWantsSprint, double DeltaTime, double SpeedFactor)
		{
			const UDabdabaCharacterSettings* Settings = GetDefault<UDabdabaCharacterSettings>();
			const bool bSprinting = bWantsSprint && !bExhausted && Stamina > 0.f && !Direction.IsNearlyZero();
			Stamina = UDabdabaCharacterMovementComponent::StepStamina(Stamina, Settings->MaxStamina, bSprinting, 1.f, 0.f, static_cast<float>(DeltaTime), bExhausted);
			const bool bStillSprinting = bSprinting && !bExhausted;
			const float Speed = bStillSprinting ? Settings->SprintSpeed : Settings->JogSpeed;
			Location += Direction * (Speed * SpeedFactor * DeltaTime);
			return Speed;
		}
	};

	struct FToServer
	{
		double ArrivesAt = 0.0;
		FSimMove Move;
	};

	struct FToClient
	{
		double ArrivesAt = 0.0;
		double TimeStamp = 0.0;
		bool bCorrection = false;
		FSimBody ServerBody;
	};
}

namespace DabdabaLagTest
{
	bool ApplyToWorld(UWorld* World, const FDabdabaLagProfile& Profile)
	{
#if DO_ENABLE_NET_TEST
		UNetDriver* Driver = World ? World->GetNetDriver() : nullptr;
		if (!Driver)
		{
			return false;
		}
		FPacketSimulationSettings Settings;
		Settings.PktLag = FMath::Clamp(Profile.OneWayLagMs, 0, 2000);
		Settings.PktLagVariance = FMath::Clamp(Profile.VarianceMs, 0, 500);
		Settings.PktLoss = FMath::Clamp(Profile.LossPercent, 0, 50);
		Driver->SetPacketSimulationSettings(Settings);
		return true;
#else
		return false;
#endif
	}

	FDabdabaLagSimulationResult SimulateMovement(const FDabdabaLagProfile& Profile, double Seconds, int32 Seed, double SpeedCheat)
	{
		const UDabdabaCharacterSettings* Settings = GetDefault<UDabdabaCharacterSettings>();
		FDabdabaMoveValidator::FLimits Limits;
		Limits.SpeedTolerance = Settings->SpeedTolerance;
		Limits.TeleportDistance = Settings->TeleportDistance;
		Limits.DecayPerSecond = Settings->ViolationDecayPerSecond;
		Limits.ScoreLimit = Settings->ViolationLimit;

		FRandomStream Random(Seed);
		const auto Delay = [&Random, &Profile]()
		{
			return FMath::Max(0.0, Profile.OneWayLagMs + Random.FRandRange(-1.f, 1.f) * Profile.VarianceMs) / 1000.0;
		};
		const auto IsLost = [&Random, &Profile]() { return Random.FRandRange(0.f, 100.f) < Profile.LossPercent; };

		FDabdabaLagSimulationResult Result;
		FDabdabaMoveValidator Validator;
		FSimBody Client;
		FSimBody Server;
		Client.Stamina = Server.Stamina = Settings->MaxStamina;
		double ServerTimeStamp = 0.0;
		TArray<FSimMove> Unacknowledged;
		TArray<FToServer> Uplink;
		TArray<FToClient> Downlink;

		const int32 MovingSteps = FMath::CeilToInt32(Seconds / MoveInterval);
		const int32 TotalSteps = MovingSteps + FMath::CeilToInt32(SettleSeconds / MoveInterval);
		FVector Direction = FVector::ForwardVector;
		bool bSprint = false;
		for (int32 Step = 1; Step <= TotalSteps; ++Step)
		{
			const double Now = Step * MoveInterval;

			// Client: server answers that have arrived, oldest first.
			Downlink.StableSort([](const FToClient& A, const FToClient& B) { return A.ArrivesAt < B.ArrivesAt; });
			while (!Downlink.IsEmpty() && Downlink[0].ArrivesAt <= Now)
			{
				const FToClient Answer = Downlink[0];
				Downlink.RemoveAt(0);
				const bool bKnown = Unacknowledged.ContainsByPredicate([&Answer](const FSimMove& Move) { return Move.TimeStamp == Answer.TimeStamp; });
				Unacknowledged.RemoveAll([&Answer](const FSimMove& Move) { return Move.TimeStamp <= Answer.TimeStamp; });
				if (Answer.bCorrection && bKnown)
				{
					const FVector Before = Client.Location;
					Client = Answer.ServerBody;
					for (FSimMove& Move : Unacknowledged)
					{
						Client.Step(Move.Direction, Move.bSprint, Move.DeltaTime, SpeedCheat);
						Move.ClaimedLocation = Client.Location;
					}
					++Result.Corrections;
					Result.LargestCorrectionCm = FMath::Max(Result.LargestCorrectionCm, FVector::Dist(Before, Client.Location));
				}
			}

			// Client: one new move. Direction and gait change about once a second.
			if (Step > MovingSteps)
			{
				Direction = FVector::ZeroVector;
				bSprint = false;
			}
			else if (Random.FRandRange(0.f, 1.f) < MoveInterval)
			{
				Direction = FVector::ForwardVector.RotateAngleAxis(Random.FRandRange(0.f, 360.f), FVector::UpVector);
				bSprint = Random.FRandRange(0.f, 1.f) < 0.7f;
			}
			FSimMove Move;
			Move.TimeStamp = Now;
			Move.DeltaTime = MoveInterval;
			Move.Direction = Direction;
			Move.bSprint = bSprint;
			Client.Step(Direction, bSprint, MoveInterval, SpeedCheat);
			Move.ClaimedLocation = Client.Location;
			Unacknowledged.Add(Move);
			++Result.MovesSent;
			if (!IsLost())
			{
				Uplink.Add({Now + Delay(), Move});
			}

			// Server: moves that have arrived. A late one that was overtaken is dropped, as in the engine.
			Uplink.StableSort([](const FToServer& A, const FToServer& B) { return A.ArrivesAt < B.ArrivesAt; });
			while (!Uplink.IsEmpty() && Uplink[0].ArrivesAt <= Now)
			{
				const FSimMove Received = Uplink[0].Move;
				Uplink.RemoveAt(0);
				if (Received.TimeStamp <= ServerTimeStamp)
				{
					continue;
				}
				++Result.MovesDelivered;
				const float Allowed = Server.Step(Received.Direction, Received.bSprint, Received.TimeStamp - ServerTimeStamp, 1.0);
				ServerTimeStamp = Received.TimeStamp;
				if (Validator.CheckMove(Received.ClaimedLocation, Server.Location, Received.TimeStamp, Allowed, Limits) != FDabdabaMoveValidator::EVerdict::Ok)
				{
					++Result.Violations;
					Result.bKicked = Result.bKicked || Validator.IsOverLimit(Limits);
				}
				if (!IsLost())
				{
					FToClient Answer;
					Answer.ArrivesAt = Now + Delay();
					Answer.TimeStamp = Received.TimeStamp;
					Answer.bCorrection = FVector::DistSquared(Received.ClaimedLocation, Server.Location) > AllowedErrorSquared;
					Answer.ServerBody = Server;
					Downlink.Add(Answer);
				}
			}
		}
		Result.FinalErrorCm = FVector::Dist(Client.Location, Server.Location);
		return Result;
	}
}
