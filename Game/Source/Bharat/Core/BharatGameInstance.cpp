// Copyright [Working title]. All rights reserved.

#include "Core/BharatGameInstance.h"

#include "Core/BharatLog.h"
#include "Engine/Engine.h"

void UBharatGameInstance::Init()
{
	Super::Init();
	if (GEngine)
	{
		NetworkFailureHandle = GEngine->OnNetworkFailure().AddUObject(this, &UBharatGameInstance::HandleNetworkFailure);
		TravelFailureHandle = GEngine->OnTravelFailure().AddUObject(this, &UBharatGameInstance::HandleTravelFailure);
	}
}

void UBharatGameInstance::Shutdown()
{
	if (GEngine)
	{
		GEngine->OnNetworkFailure().Remove(NetworkFailureHandle);
		GEngine->OnTravelFailure().Remove(TravelFailureHandle);
	}
	Super::Shutdown();
}

void UBharatGameInstance::HandleNetworkFailure(UWorld* World, UNetDriver* NetDriver, ENetworkFailure::Type FailureType, const FString& ErrorString)
{
	LastConnectionProblem = FString::Printf(TEXT("%s: %s"), ENetworkFailure::ToString(FailureType), *ErrorString);
	UE_LOG(LogBharatCore, Warning, TEXT("Network failure %s"), *LastConnectionProblem);
	OnConnectionProblem.Broadcast(false, LastConnectionProblem);
}

void UBharatGameInstance::HandleTravelFailure(UWorld* World, ETravelFailure::Type FailureType, const FString& ErrorString)
{
	LastConnectionProblem = FString::Printf(TEXT("%s: %s"), ETravelFailure::ToString(FailureType), *ErrorString);
	UE_LOG(LogBharatCore, Warning, TEXT("Travel failure %s"), *LastConnectionProblem);
	OnConnectionProblem.Broadcast(true, LastConnectionProblem);
}
