// Copyright [Working title]. All rights reserved.

#include "Vehicles/BharatVehicleDocumentsComponent.h"

#include "Backend/BharatBackendJson.h"
#include "Character/BharatCharacter.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "Law/BharatGameplayHelpers.h"
#include "Vehicles/BharatVehiclePawn.h"
#include "World/BharatWorldTypes.h"

bharat::rules::FLicenceHolding FBharatVehicleDocuments::ToHolding() const
{
	bharat::rules::FLicenceHolding Holding;
	for (EBharatLicenceClass Class : FullLicences)
	{
		Holding.Full.push_back(FBharatVehicleStatics::ToRules(Class));
	}
	for (EBharatLicenceClass Class : LearnerLicences)
	{
		Holding.Learner.push_back(FBharatVehicleStatics::ToRules(Class));
	}
	Holding.bSuspended = bLicenceSuspended;
	return Holding;
}

FBharatVehicleDocuments FBharatVehicleDocuments::FromJson(const FJsonObject& Json)
{
	FBharatVehicleDocuments Out;
	Out.bKnown = true;
	Out.bRegistered = BharatBackendJson::GetBool(Json, TEXT("registered"));
	Out.bDriverIsOwner = BharatBackendJson::GetBool(Json, TEXT("driver_is_owner"));
	Out.UnpaidChallans = static_cast<int32>(BharatBackendJson::GetInt64(Json, TEXT("unpaid_challans")));
	if (const TSharedPtr<FJsonObject> Vehicle = BharatBackendJson::GetObject(Json, TEXT("vehicle")))
	{
		Out.Plate = BharatBackendJson::GetString(*Vehicle, TEXT("plate"));
	}
	if (const TSharedPtr<FJsonObject> Insurance = BharatBackendJson::GetObject(Json, TEXT("insurance")))
	{
		Out.bInsuranceRequired = BharatBackendJson::GetBool(*Insurance, TEXT("required"));
		Out.bInsuranceValid = BharatBackendJson::GetBool(*Insurance, TEXT("valid"));
	}
	if (const TSharedPtr<FJsonObject> Puc = BharatBackendJson::GetObject(Json, TEXT("puc")))
	{
		Out.bPucRequired = BharatBackendJson::GetBool(*Puc, TEXT("required"));
		Out.bPucValid = BharatBackendJson::GetBool(*Puc, TEXT("valid"));
	}
	if (const TSharedPtr<FJsonObject> Licence = BharatBackendJson::GetObject(Json, TEXT("licence")))
	{
		Out.bLicenceSuspended = BharatBackendJson::GetString(*Licence, TEXT("status"), TEXT("valid")) != TEXT("valid");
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
				const EBharatLicenceClass Class = FBharatVehicleStatics::LicenceFromId(BharatBackendJson::GetString(**Entry, TEXT("licence_class")));
				if (Class != EBharatLicenceClass::None)
				{
					(BharatBackendJson::GetString(**Entry, TEXT("kind")) == TEXT("full") ? Out.FullLicences : Out.LearnerLicences).AddUnique(Class);
				}
			}
		}
	}
	return Out;
}

UBharatVehicleDocumentsComponent::UBharatVehicleDocumentsComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

FBharatVehicleDocuments UBharatVehicleDocumentsComponent::GetCached(const ABharatCharacter* Driver) const
{
	const bool bFresh = CachedAtSeconds >= 0.0 && GetWorld()->GetTimeSeconds() - CachedAtSeconds < FBharatWorldStatics::GetSettings(this).DocumentCacheS;
	return bFresh && BharatGameplay::GetCharacterId(Driver) == CachedCharacterId ? Cached : FBharatVehicleDocuments();
}

void UBharatVehicleDocumentsComponent::Invalidate()
{
	CachedAtSeconds = -1.0;
}

void UBharatVehicleDocumentsComponent::RequestDocuments(ABharatCharacter* Driver, FBharatDocumentsReady OnReady)
{
	const ABharatVehiclePawn* Vehicle = Cast<ABharatVehiclePawn>(GetOwner());
	const FString CharacterId = BharatGameplay::GetCharacterId(Driver);
	if (!Vehicle || !Vehicle->HasAuthority() || CharacterId.IsEmpty())
	{
		OnReady.ExecuteIfBound(FBharatVehicleDocuments());
		return;
	}
	const FBharatVehicleDocuments Known = GetCached(Driver);
	if (Known.bKnown)
	{
		OnReady.ExecuteIfBound(Known);
		return;
	}
	if (!PendingCharacterId.IsEmpty() && PendingCharacterId != CharacterId)
	{
		// Another driver's answer is still on its way; this question is asked again by the caller later.
		OnReady.ExecuteIfBound(FBharatVehicleDocuments());
		return;
	}
	Waiting.Add(OnReady);
	if (!PendingCharacterId.IsEmpty())
	{
		return;
	}
	PendingCharacterId = CharacterId;
	const TSharedRef<FJsonObject> Payload = BharatGameplay::CharacterPayload(CharacterId);
	// A city vehicle (NPC car, police jeep) has no owner record: the answer then carries only the licence.
	Payload->SetStringField(TEXT("vehicle_id"), Vehicle->GetOwnedVehicleId().IsEmpty() ? FString(TEXT("city_vehicle")) : Vehicle->GetOwnedVehicleId());
	BharatGameplay::CallServerRpc(this, TEXT("srv_vehicle_documents"), Payload, FBharatRpcComplete::CreateWeakLambda(this, [this, CharacterId](const FBharatRpcResult& Result)
	{
		FBharatVehicleDocuments Documents;
		if (Result.bOk && Result.Payload.IsValid())
		{
			Documents = FBharatVehicleDocuments::FromJson(*Result.Payload);
			Cached = Documents;
			CachedCharacterId = CharacterId;
			CachedAtSeconds = GetWorld()->GetTimeSeconds();
		}
		PendingCharacterId.Reset();
		const TArray<FBharatDocumentsReady> Callers = MoveTemp(Waiting);
		Waiting.Reset();
		for (const FBharatDocumentsReady& Caller : Callers)
		{
			Caller.ExecuteIfBound(Documents);
		}
	}));
}

bharat::rules::ELicenceCheck UBharatVehicleDocumentsComponent::CheckDriver(const FBharatVehicleDocuments& Documents, EBharatLicenceClass Required, bool bLPlate, int32 Passengers)
{
	return bharat::rules::CheckLicence(Documents.ToHolding(), FBharatVehicleStatics::ToRules(Required), bLPlate, Passengers);
}
