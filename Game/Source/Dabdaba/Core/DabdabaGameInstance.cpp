// Copyright DABDABA. All rights reserved.

#include "Core/DabdabaGameInstance.h"

#include "Core/DabdabaLog.h"
#include "Engine/Engine.h"

void UDabdabaGameInstance::Init()
{
	Super::Init();
	if (GEngine)
	{
		NetworkFailureHandle = GEngine->OnNetworkFailure().AddUObject(this, &UDabdabaGameInstance::HandleNetworkFailure);
		TravelFailureHandle = GEngine->OnTravelFailure().AddUObject(this, &UDabdabaGameInstance::HandleTravelFailure);
	}
}

void UDabdabaGameInstance::Shutdown()
{
	if (GEngine)
	{
		GEngine->OnNetworkFailure().Remove(NetworkFailureHandle);
		GEngine->OnTravelFailure().Remove(TravelFailureHandle);
	}
	Super::Shutdown();
}

void UDabdabaGameInstance::HandleNetworkFailure(UWorld* World, UNetDriver* NetDriver, ENetworkFailure::Type FailureType, const FString& ErrorString)
{
	LastConnectionProblem = FString::Printf(TEXT("%s: %s"), ENetworkFailure::ToString(FailureType), *ErrorString);
	UE_LOG(LogDabdabaCore, Warning, TEXT("Network failure %s"), *LastConnectionProblem);
	OnConnectionProblem.Broadcast(false, LastConnectionProblem);
}

void UDabdabaGameInstance::HandleTravelFailure(UWorld* World, ETravelFailure::Type FailureType, const FString& ErrorString)
{
	LastConnectionProblem = FString::Printf(TEXT("%s: %s"), ETravelFailure::ToString(FailureType), *ErrorString);
	UE_LOG(LogDabdabaCore, Warning, TEXT("Travel failure %s"), *LastConnectionProblem);
	OnConnectionProblem.Broadcast(true, LastConnectionProblem);
}
