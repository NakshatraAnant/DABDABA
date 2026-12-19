// Copyright Dabdaba project. All rights reserved.

#include "Net/DabdabaServerTravelSubsystem.h"

#include "Backend/DabdabaBackendSubsystem.h"
#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Net/DabdabaNetSettings.h"

#define LOCTEXT_NAMESPACE "DabdabaTravel"

namespace
{
	/** Tokens, tickets and ids: anything else could end the option and start a new one. */
	bool IsSafeOption(const FString& Value)
	{
		if (Value.IsEmpty())
		{
			return false;
		}
		for (const TCHAR Char : Value)
		{
			if (!((Char >= 'a' && Char <= 'z') || (Char >= 'A' && Char <= 'Z') || (Char >= '0' && Char <= '9') || Char == '-' || Char == '_' || Char == '.'))
			{
				return false;
			}
		}
		return true;
	}

	bool IsSafeAddress(const FString& Address)
	{
		FString Host;
		FString Port;
		if (Address.Split(TEXT(":"), &Host, &Port))
		{
			const int32 Number = Port.IsNumeric() ? FCString::Atoi(*Port) : 0;
			return IsSafeOption(Host) && Number > 0 && Number <= 65535;
		}
		return IsSafeOption(Address);
	}
}

bool UDabdabaServerTravelSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return !IsRunningDedicatedServer() && Super::ShouldCreateSubsystem(Outer);
}

void UDabdabaServerTravelSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (GEngine)
	{
		NetworkFailureHandle = GEngine->OnNetworkFailure().AddUObject(this, &UDabdabaServerTravelSubsystem::HandleNetworkFailure);
		TravelFailureHandle = GEngine->OnTravelFailure().AddUObject(this, &UDabdabaServerTravelSubsystem::HandleTravelFailure);
	}
}

void UDabdabaServerTravelSubsystem::Deinitialize()
{
	if (GEngine)
	{
		GEngine->OnNetworkFailure().Remove(NetworkFailureHandle);
		GEngine->OnTravelFailure().Remove(TravelFailureHandle);
	}
	Super::Deinitialize();
}

FString UDabdabaServerTravelSubsystem::MakeCityUrl(const FString& Address, const FString& Token, const FString& CharacterId, bool bReturning)
{
	if (!IsSafeAddress(Address) || !IsSafeOption(Token) || !IsSafeOption(CharacterId))
	{
		return FString();
	}
	return FString::Printf(TEXT("%s?nk=%s?char=%s%s"), *Address, *Token, *CharacterId, bReturning ? TEXT("?returning=1") : TEXT(""));
}

FString UDabdabaServerTravelSubsystem::MakeSessionUrl(const FString& Host, int32 Port, const FString& Ticket)
{
	const FString Address = FString::Printf(TEXT("%s:%d"), *Host, Port);
	return IsSafeAddress(Address) && IsSafeOption(Ticket) ? FString::Printf(TEXT("%s?ticket=%s"), *Address, *Ticket) : FString();
}

void UDabdabaServerTravelSubsystem::JoinCity(const FString& Address, const FString& CharacterId)
{
	CityAddress = Address.IsEmpty() ? GetDefault<UDabdabaNetSettings>()->DefaultCityAddress : Address;
	CityCharacterId = CharacterId;
	JoinCityWithFreshToken(false);
}

void UDabdabaServerTravelSubsystem::JoinCityWithFreshToken(bool bReturning)
{
	bInHistorySession = false;
	UDabdabaBackendSubsystem* Backend = GetGameInstance()->GetSubsystem<UDabdabaBackendSubsystem>();
	if (!Backend)
	{
		Travel(FString());
		return;
	}
	// Any client RPC renews an expired session first, so the city server never sees a stale token after a long flashback.
	TWeakObjectPtr<UDabdabaServerTravelSubsystem> WeakThis(this);
	Backend->CallRpc(TEXT("account_get_profile"), MakeShared<FJsonObject>(), FDabdabaRpcComplete::CreateLambda([WeakThis, bReturning](const FDabdabaRpcResult& Result)
	{
		UDabdabaServerTravelSubsystem* Self = WeakThis.Get();
		const UDabdabaBackendSubsystem* Client = Self ? Self->GetGameInstance()->GetSubsystem<UDabdabaBackendSubsystem>() : nullptr;
		if (Self)
		{
			Self->Travel(Result.bOk && Client ? MakeCityUrl(Self->CityAddress, Client->GetSessionToken(), Self->CityCharacterId, bReturning) : FString());
		}
	}));
}

void UDabdabaServerTravelSubsystem::TravelToSession(const FString& Host, int32 Port, const FString& Ticket, const FTransform& InReturnTransform)
{
	ReturnTransform = InReturnTransform;
	const FString Url = MakeSessionUrl(Host, Port, Ticket);
	bInHistorySession = !Url.IsEmpty();
	Travel(Url);
}

void UDabdabaServerTravelSubsystem::ReturnToCity()
{
	if (CityAddress.IsEmpty())
	{
		CityAddress = GetDefault<UDabdabaNetSettings>()->DefaultCityAddress;
	}
	// The city server saved the position when the character left; "returning" asks for that spot instead of home.
	JoinCityWithFreshToken(true);
}

void UDabdabaServerTravelSubsystem::Travel(const FString& Url)
{
	APlayerController* Controller = GetGameInstance()->GetFirstLocalPlayerController();
	if (Url.IsEmpty() || !Controller)
	{
		OnTravelFailed.Broadcast(LOCTEXT("CannotJoin", "Could not join the server. Sign in again and retry."));
		return;
	}
	Controller->ClientTravel(Url, TRAVEL_Absolute);
}

void UDabdabaServerTravelSubsystem::HandleNetworkFailure(UWorld* World, UNetDriver* Driver, ENetworkFailure::Type Type, const FString& Error)
{
	if (World && World->GetGameInstance() != GetGameInstance())
	{
		return;
	}
	UE_LOG(LogDabdabaNet, Warning, TEXT("Network failure %s: %s"), ENetworkFailure::ToString(Type), *Error);
	OnTravelFailed.Broadcast(Type == ENetworkFailure::PendingConnectionFailure && !Error.IsEmpty() ? FText::FromString(Error) : LOCTEXT("Lost", "The connection to the server was lost."));
}

void UDabdabaServerTravelSubsystem::HandleTravelFailure(UWorld* World, ETravelFailure::Type Type, const FString& Error)
{
	if (World && World->GetGameInstance() != GetGameInstance())
	{
		return;
	}
	UE_LOG(LogDabdabaNet, Warning, TEXT("Travel failure %s: %s"), ETravelFailure::ToString(Type), *Error);
	OnTravelFailed.Broadcast(LOCTEXT("TravelFailed", "Could not reach the server. Check your connection."));
}

#undef LOCTEXT_NAMESPACE
