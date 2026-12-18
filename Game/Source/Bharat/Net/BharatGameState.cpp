// Copyright Bharat project. All rights reserved.

#include "Net/BharatGameState.h"

#include "Core/BharatTimeSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

namespace
{
	double LocalUtcUnix()
	{
		return static_cast<double>((FDateTime::UtcNow() - FDateTime(1970, 1, 1)).GetTotalSeconds());
	}
}

ABharatGameState::ABharatGameState()
{
	SetNetUpdateFrequency(2.f);
}

void ABharatGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABharatGameState, ServerUnixSeconds);
}

void ABharatGameState::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority())
	{
		UpdateServerClock();
		GetWorldTimerManager().SetTimer(ClockTimer, this, &ABharatGameState::UpdateServerClock, 1.f, true);
	}
}

void ABharatGameState::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(ClockTimer);
	Super::EndPlay(EndPlayReason);
}

void ABharatGameState::UpdateServerClock()
{
	const UBharatTimeSubsystem* Time = GetWorld()->GetSubsystem<UBharatTimeSubsystem>();
	ServerUnixSeconds = Time ? Time->GetServerUnixSeconds() : FDateTime::UtcNow().ToUnixTimestamp();
	ForceNetUpdate();
}

double ABharatGameState::ComputeClockOffset(int64 ServerUnix, double LocalUnix, double RoundTripSeconds, double CurrentOffset, bool bHasCurrent)
{
	// The server sends whole seconds, so on average the true time is half a second later than the number received.
	const double Measured = static_cast<double>(ServerUnix) + 0.5 + FMath::Clamp(RoundTripSeconds, 0.0, 2.0) * 0.5 - LocalUnix;
	return bHasCurrent && FMath::Abs(Measured - CurrentOffset) < 1.5 ? CurrentOffset : Measured;
}

void ABharatGameState::OnRep_ServerUnixSeconds()
{
	UWorld* World = GetWorld();
	UBharatTimeSubsystem* Time = World ? World->GetSubsystem<UBharatTimeSubsystem>() : nullptr;
	if (!Time)
	{
		return;
	}
	const APlayerController* Local = World->GetFirstPlayerController();
	const APlayerState* LocalState = Local ? Local->PlayerState.Get() : nullptr;
	const double RoundTrip = LocalState ? LocalState->GetPingInMilliseconds() / 1000.0 : 0.0;
	Time->SetServerClockOffsetSeconds(ComputeClockOffset(ServerUnixSeconds, LocalUtcUnix(), RoundTrip, Time->GetServerClockOffsetSeconds(), bHasOffset));
	bHasOffset = true;
}
