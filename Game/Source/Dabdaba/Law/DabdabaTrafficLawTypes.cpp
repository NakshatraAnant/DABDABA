// Copyright DABDABA. All rights reserved.

#include "Law/DabdabaTrafficLawTypes.h"

#include "Core/DabdabaContentSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Rules/TrafficRules.h"
#include "UObject/UnrealType.h"

DEFINE_LOG_CATEGORY(LogDabdabaTrafficLaw);

TArray<FName> FDabdabaTrafficLawRules::Evaluate(const FDabdabaTrafficObservation& Seen)
{
	TArray<FName> Out;
	// Sitting at the kerb without a helmet is not an offence; riding is.
	const bool bMoving = Seen.SpeedKmh > 3.f;
	if (bMoving)
	{
		if (Seen.bHelmetRequired && !Seen.bDriverHelmet)
		{
			Out.Add(DabdabaOffences::NoHelmet);
		}
		if (Seen.bHelmetRequired && Seen.Occupants > 1 && !Seen.bPillionsHelmet)
		{
			Out.Add(DabdabaOffences::PillionNoHelmet);
		}
		if (Seen.bSeatbeltFitted && !Seen.bDriverSeatbelt)
		{
			Out.Add(DabdabaOffences::NoSeatbelt);
		}
		if (Seen.Class == EDabdabaVehicleClass::TwoWheeler && dabdaba::rules::IsTripleRiding(Seen.Occupants))
		{
			Out.Add(DabdabaOffences::TripleRiding);
		}
		if (Seen.bPhoneInUse)
		{
			Out.Add(DabdabaOffences::PhoneDriving);
		}
		if (dabdaba::rules::IsOverSpeed(Seen.SpeedKmh, Seen.LimitKmh, Seen.ToleranceKmh) && Seen.SecondsOverLimit >= Seen.OverspeedMinSeconds)
		{
			Out.Add(DabdabaOffences::Overspeed);
		}
		if (Seen.bWrongWay)
		{
			Out.Add(DabdabaOffences::WrongWay);
		}
	}
	if (Seen.bJumpedSignal)
	{
		Out.Add(DabdabaOffences::RedSignal);
	}
	return Out;
}

TArray<FName> FDabdabaTrafficLawRules::EvaluateDocuments(const FDabdabaVehicleDocuments& Papers, EDabdabaLicenceClass Required, bool bLPlate, int32 Passengers, bool bOwnedVehicle)
{
	TArray<FName> Out;
	if (!Papers.bKnown)
	{
		return Out;
	}
	switch (UDabdabaVehicleDocumentsComponent::CheckDriver(Papers, Required, bLPlate, Passengers))
	{
	case dabdaba::rules::ELicenceCheck::Ok:
		break;
	case dabdaba::rules::ELicenceCheck::WrongClass:
		Out.Add(DabdabaOffences::LicenceClass);
		break;
	default:
		// No licence, a suspended one, or a learner breaking the learner's conditions: all drive without a valid licence.
		Out.Add(DabdabaOffences::NoLicence);
		break;
	}
	if (bOwnedVehicle)
	{
		if (!Papers.bRegistered)
		{
			Out.Add(DabdabaOffences::NoRegistration);
		}
		if (Papers.bInsuranceRequired && !Papers.bInsuranceValid)
		{
			Out.Add(DabdabaOffences::NoInsurance);
		}
		if (Papers.bPucRequired && !Papers.bPucValid)
		{
			Out.Add(DabdabaOffences::NoPuc);
		}
	}
	return Out;
}

const UDataTable* FDabdabaTrafficLawRules::FindFines(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	const UDabdabaContentSubsystem* Content = GameInstance ? GameInstance->GetSubsystem<UDabdabaContentSubsystem>() : nullptr;
	return Content ? Content->GetTable(TEXT("Fines")) : nullptr;
}

bool FDabdabaTrafficLawRules::AppliesTo(const UDataTable* Fines, FName OffenceId, EDabdabaVehicleClass Class)
{
	uint8* const* Row = Fines ? Fines->GetRowMap().Find(OffenceId) : nullptr;
	const UScriptStruct* RowStruct = Fines ? Fines->GetRowStruct() : nullptr;
	const FArrayProperty* Property = Row && RowStruct ? FindFProperty<FArrayProperty>(RowStruct, TEXT("AppliesTo")) : nullptr;
	if (!Property)
	{
		// Unknown to this server: let the backend, which owns the fine, decide.
		return Row != nullptr;
	}
	const FString Wanted = FDabdabaVehicleStatics::ClassToId(Class).ToString();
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

FText FDabdabaTrafficLawRules::OffenceName(const UDataTable* Fines, FName OffenceId)
{
	uint8* const* Row = Fines ? Fines->GetRowMap().Find(OffenceId) : nullptr;
	const UScriptStruct* RowStruct = Fines ? Fines->GetRowStruct() : nullptr;
	if (const FTextProperty* Property = Row && RowStruct ? FindFProperty<FTextProperty>(RowStruct, TEXT("DisplayName")) : nullptr)
	{
		return Property->GetPropertyValue_InContainer(*Row);
	}
	return FText::FromString(OffenceId.ToString().Replace(TEXT("_"), TEXT(" ")));
}
