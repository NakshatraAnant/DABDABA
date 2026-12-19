// Copyright DABDABA. All rights reserved.

#include "Vehicles/DabdabaVehicleDocumentsComponent.h"

#include "Backend/DabdabaBackendJson.h"
#include "Character/DabdabaCharacter.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "Law/DabdabaGameplayHelpers.h"
#include "Vehicles/DabdabaVehiclePawn.h"
#include "World/DabdabaWorldTypes.h"

dabdaba::rules::FLicenceHolding FDabdabaVehicleDocuments::ToHolding() const
{
	dabdaba::rules::FLicenceHolding Holding;
	for (EDabdabaLicenceClass Class : FullLicences)
	{
		Holding.Full.push_back(FDabdabaVehicleStatics::ToRules(Class));
	}
	for (EDabdabaLicenceClass Class : LearnerLicences)
	{
		Holding.Learner.push_back(FDabdabaVehicleStatics::ToRules(Class));
	}
	Holding.bSuspended = bLicenceSuspended;
	return Holding;
}

FDabdabaVehicleDocuments FDabdabaVehicleDocuments::FromJson(const FJsonObject& Json)
{
	FDabdabaVehicleDocuments Out;
	Out.bKnown = true;
	Out.bRegistered = DabdabaBackendJson::GetBool(Json, TEXT("registered"));
	Out.bDriverIsOwner = DabdabaBackendJson::GetBool(Json, TEXT("driver_is_owner"));
	Out.UnpaidChallans = static_cast<int32>(DabdabaBackendJson::GetInt64(Json, TEXT("unpaid_challans")));
	if (const TSharedPtr<FJsonObject> Vehicle = DabdabaBackendJson::GetObject(Json, TEXT("vehicle")))
	{
		Out.Plate = DabdabaBackendJson::GetString(*Vehicle, TEXT("plate"));
	}
	if (const TSharedPtr<FJsonObject> Insurance = DabdabaBackendJson::GetObject(Json, TEXT("insurance")))
	{
		Out.bInsuranceRequired = DabdabaBackendJson::GetBool(*Insurance, TEXT("required"));
		Out.bInsuranceValid = DabdabaBackendJson::GetBool(*Insurance, TEXT("valid"));
	}
	if (const TSharedPtr<FJsonObject> Puc = DabdabaBackendJson::GetObject(Json, TEXT("puc")))
	{
		Out.bPucRequired = DabdabaBackendJson::GetBool(*Puc, TEXT("required"));
		Out.bPucValid = DabdabaBackendJson::GetBool(*Puc, TEXT("valid"));
	}
	if (const TSharedPtr<FJsonObject> Licence = DabdabaBackendJson::GetObject(Json, TEXT("licence")))
	{
		Out.bLicenceSuspended = DabdabaBackendJson::GetString(*Licence, TEXT("status"), TEXT("valid")) != TEXT("valid");
		const TArray<TSharedPtr<FJsonValue>>* Classes = nullptr;
		if (Licence->TryGetArrayField(TEXT("classes"), Classes))
		{
			for (const TSharedPtr<FJsonValue>& Value : *Classes)
			{
				const TSharedPtr<FJsonObject>* Entry = nullptr;
				if (!Value.IsValid() || !Value->TryGetObject(Entry))
				{
					continue;
				}
				const EDabdabaLicenceClass Class = FDabdabaVehicleStatics::LicenceFromId(DabdabaBackendJson::GetString(**Entry, TEXT("licence_class")));
				if (Class != EDabdabaLicenceClass::None)
				{
					(DabdabaBackendJson::GetString(**Entry, TEXT("kind")) == TEXT("full") ? Out.FullLicences : Out.LearnerLicences).AddUnique(Class);
				}
			}
		}
	}
	return Out;
}

UDabdabaVehicleDocumentsComponent::UDabdabaVehicleDocumentsComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

FDabdabaVehicleDocuments UDabdabaVehicleDocumentsComponent::GetCached(const ADabdabaCharacter* Driver) const
{
	const bool bFresh = CachedAtSeconds >= 0.0 && GetWorld()->GetTimeSeconds() - CachedAtSeconds < FDabdabaWorldStatics::GetSettings(this).DocumentCacheS;
	return bFresh && DabdabaGameplay::GetCharacterId(Driver) == CachedCharacterId ? Cached : FDabdabaVehicleDocuments();
}

void UDabdabaVehicleDocumentsComponent::Invalidate()
{
	CachedAtSeconds = -1.0;
}

void UDabdabaVehicleDocumentsComponent::RequestDocuments(ADabdabaCharacter* Driver, FDabdabaDocumentsReady OnReady)
{
	const ADabdabaVehiclePawn* Vehicle = Cast<ADabdabaVehiclePawn>(GetOwner());
	const FString CharacterId = DabdabaGameplay::GetCharacterId(Driver);
	if (!Vehicle || !Vehicle->HasAuthority() || CharacterId.IsEmpty())
	{
		OnReady.ExecuteIfBound(FDabdabaVehicleDocuments());
		return;
	}
	const FDabdabaVehicleDocuments Known = GetCached(Driver);
	if (Known.bKnown)
	{
		OnReady.ExecuteIfBound(Known);
		return;
	}
	if (!PendingCharacterId.IsEmpty() && PendingCharacterId != CharacterId)
	{
		// Another driver's answer is still on its way; this question is asked again by the caller later.
		OnReady.ExecuteIfBound(FDabdabaVehicleDocuments());
		return;
	}
	Waiting.Add(OnReady);
	if (!PendingCharacterId.IsEmpty())
	{
		return;
	}
	PendingCharacterId = CharacterId;
	const TSharedRef<FJsonObject> Payload = DabdabaGameplay::CharacterPayload(CharacterId);
	// A city vehicle (NPC car, police jeep) has no owner record: the answer then carries only the licence.
	Payload->SetStringField(TEXT("vehicle_id"), Vehicle->GetOwnedVehicleId().IsEmpty() ? FString(TEXT("city_vehicle")) : Vehicle->GetOwnedVehicleId());
	DabdabaGameplay::CallServerRpc(this, TEXT("srv_vehicle_documents"), Payload, FDabdabaRpcComplete::CreateWeakLambda(this, [this, CharacterId](const FDabdabaRpcResult& Result)
	{
		FDabdabaVehicleDocuments Documents;
		if (Result.bOk && Result.Payload.IsValid())
		{
			Documents = FDabdabaVehicleDocuments::FromJson(*Result.Payload);
			Cached = Documents;
			CachedCharacterId = CharacterId;
			CachedAtSeconds = GetWorld()->GetTimeSeconds();
		}
		PendingCharacterId.Reset();
		const TArray<FDabdabaDocumentsReady> Callers = MoveTemp(Waiting);
		Waiting.Reset();
		for (const FDabdabaDocumentsReady& Caller : Callers)
		{
			Caller.ExecuteIfBound(Documents);
		}
	}));
}

dabdaba::rules::ELicenceCheck UDabdabaVehicleDocumentsComponent::CheckDriver(const FDabdabaVehicleDocuments& Documents, EDabdabaLicenceClass Required, bool bLPlate, int32 Passengers)
{
	return dabdaba::rules::CheckLicence(Documents.ToHolding(), FDabdabaVehicleStatics::ToRules(Required), bLPlate, Passengers);
}
