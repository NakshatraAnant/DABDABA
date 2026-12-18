// Copyright [Working title]. All rights reserved.

#include "Law/BharatTrafficLawTypes.h"

#include "Core/BharatContentSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Rules/TrafficRules.h"
#include "UObject/UnrealType.h"

DEFINE_LOG_CATEGORY(LogBharatTrafficLaw);

TArray<FName> FBharatTrafficLawRules::Evaluate(const FBharatTrafficObservation& Seen)
{
	TArray<FName> Out;
	// Sitting at the kerb without a helmet is not an offence; riding is.
	const bool bMoving = Seen.SpeedKmh > 3.f;
	if (bMoving)
	{
		if (Seen.bHelmetRequired && !Seen.bDriverHelmet)
		{
			Out.Add(BharatOffences::NoHelmet);
		}
		if (Seen.bHelmetRequired && Seen.Occupants > 1 && !Seen.bPillionsHelmet)
		{
			Out.Add(BharatOffences::PillionNoHelmet);
		}
		if (Seen.bSeatbeltFitted && !Seen.bDriverSeatbelt)
		{
			Out.Add(BharatOffences::NoSeatbelt);
		}
		if (Seen.Class == EBharatVehicleClass::TwoWheeler && bharat::rules::IsTripleRiding(Seen.Occupants))
		{
			Out.Add(BharatOffences::TripleRiding);
		}
		if (Seen.bPhoneInUse)
		{
			Out.Add(BharatOffences::PhoneDriving);
		}
		if (bharat::rules::IsOverSpeed(Seen.SpeedKmh, Seen.LimitKmh, Seen.ToleranceKmh) && Seen.SecondsOverLimit >= Seen.OverspeedMinSeconds)
		{
			Out.Add(BharatOffences::Overspeed);
		}
		if (Seen.bWrongWay)
		{
			Out.Add(BharatOffences::WrongWay);
		}
	}
	if (Seen.bJumpedSignal)
	{
		Out.Add(BharatOffences::RedSignal);
	}
	return Out;
}

TArray<FName> FBharatTrafficLawRules::EvaluateDocuments(const FBharatVehicleDocuments& Papers, EBharatLicenceClass Required, bool bLPlate, int32 Passengers, bool bOwnedVehicle)
{
	TArray<FName> Out;
	if (!Papers.bKnown)
	{
		return Out;
	}
	switch (UBharatVehicleDocumentsComponent::CheckDriver(Papers, Required, bLPlate, Passengers))
	{
	case bharat::rules::ELicenceCheck::Ok:
		break;
	case bharat::rules::ELicenceCheck::WrongClass:
		Out.Add(BharatOffences::LicenceClass);
		break;
	default:
		// No licence, a suspended one, or a learner breaking the learner's conditions: all drive without a valid licence.
		Out.Add(BharatOffences::NoLicence);
		break;
	}
	if (bOwnedVehicle)
	{
		if (!Papers.bRegistered)
		{
			Out.Add(BharatOffences::NoRegistration);
		}
		if (Papers.bInsuranceRequired && !Papers.bInsuranceValid)
		{
			Out.Add(BharatOffences::NoInsurance);
		}
		if (Papers.bPucRequired && !Papers.bPucValid)
		{
			Out.Add(BharatOffences::NoPuc);
		}
	}
	return Out;
}

const UDataTable* FBharatTrafficLawRules::FindFines(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	const UBharatContentSubsystem* Content = GameInstance ? GameInstance->GetSubsystem<UBharatContentSubsystem>() : nullptr;
	return Content ? Content->GetTable(TEXT("Fines")) : nullptr;
}

bool FBharatTrafficLawRules::AppliesTo(const UDataTable* Fines, FName OffenceId, EBharatVehicleClass Class)
{
	uint8* const* Row = Fines ? Fines->GetRowMap().Find(OffenceId) : nullptr;
	const UScriptStruct* RowStruct = Fines ? Fines->GetRowStruct() : nullptr;
	const FArrayProperty* Property = Row && RowStruct ? FindFProperty<FArrayProperty>(RowStruct, TEXT("AppliesTo")) : nullptr;
	if (!Property)
	{
		// Unknown to this server: let the backend, which owns the fine, decide.
		return Row != nullptr;
	}
	const FString Wanted = FBharatVehicleStatics::ClassToId(Class).ToString();
	FScriptArrayHelper Array(Property, Property->ContainerPtrToValuePtr<void>(*Row));
	for (int32 Index = 0; Index < Array.Num(); ++Index)
	{
		FString Text;
		Property->Inner->ExportTextItem_Direct(Text, Array.GetRawPtr(Index), nullptr, nullptr, PPF_None);
		if (Text == Wanted)
		{
			return true;
		}
	}
	return false;
}

FText FBharatTrafficLawRules::OffenceName(const UDataTable* Fines, FName OffenceId)
{
	uint8* const* Row = Fines ? Fines->GetRowMap().Find(OffenceId) : nullptr;
	const UScriptStruct* RowStruct = Fines ? Fines->GetRowStruct() : nullptr;
	if (const FTextProperty* Property = Row && RowStruct ? FindFProperty<FTextProperty>(RowStruct, TEXT("DisplayName")) : nullptr)
	{
		return Property->GetPropertyValue_InContainer(*Row);
	}
	return FText::FromString(OffenceId.ToString().Replace(TEXT("_"), TEXT(" ")));
}
