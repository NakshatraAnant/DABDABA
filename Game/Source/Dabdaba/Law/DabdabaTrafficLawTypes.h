// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Vehicles/DabdabaVehicleDocumentsComponent.h"
#include "Vehicles/DabdabaVehicleTypes.h"

DABDABA_API DECLARE_LOG_CATEGORY_EXTERN(LogDabdabaTrafficLaw, Log, All);

/** Offence ids of the Fines table that driving can commit. */
namespace DabdabaOffences
{
	inline const FName NoHelmet(TEXT("no_helmet"));
	inline const FName PillionNoHelmet(TEXT("pillion_no_helmet"));
	inline const FName NoSeatbelt(TEXT("no_seatbelt"));
	inline const FName Overspeed(TEXT("overspeed"));
	inline const FName RedSignal(TEXT("red_signal"));
	inline const FName NoInsurance(TEXT("no_insurance"));
	inline const FName NoLicence(TEXT("no_licence"));
	inline const FName PhoneDriving(TEXT("phone_driving"));
	inline const FName NoPuc(TEXT("no_puc"));
	inline const FName NoParking(TEXT("no_parking"));
	inline const FName WrongWay(TEXT("wrong_way"));
	inline const FName TripleRiding(TEXT("triple_riding"));
	inline const FName NoRegistration(TEXT("no_registration"));
	inline const FName LicenceClass(TEXT("licence_class"));
}

/** Evidence kinds stored with a challan. */
namespace DabdabaChallanEvidence
{
	inline const FName Camera(TEXT("camera"));
	inline const FName Witness(TEXT("police_witness"));
	inline const FName DocumentCheck(TEXT("document_check"));
}

/** What an observer sees of one vehicle at one moment. Plain data, so the rules below are tested without a world. */
struct DABDABA_API FDabdabaTrafficObservation
{
	EDabdabaVehicleClass Class = EDabdabaVehicleClass::Car;
	float SpeedKmh = 0.f;
	float LimitKmh = 50.f;
	float ToleranceKmh = 5.f;
	/** How long the vehicle has been over the limit. */
	float SecondsOverLimit = 0.f;
	float OverspeedMinSeconds = 2.f;
	int32 Occupants = 1;
	bool bHelmetRequired = false;
	bool bDriverHelmet = true;
	bool bPillionsHelmet = true;
	bool bSeatbeltFitted = false;
	bool bDriverSeatbelt = true;
	bool bPhoneInUse = false;
	bool bJumpedSignal = false;
	bool bWrongWay = false;
};

struct DABDABA_API FDabdabaTrafficLawRules
{
	/** Offences visible from outside while the vehicle is on the road. */
	static TArray<FName> Evaluate(const FDabdabaTrafficObservation& Seen);

	/** Offences found when papers are checked. Nothing when the papers are not known. City vehicles have no owner's papers. */
	static TArray<FName> EvaluateDocuments(const FDabdabaVehicleDocuments& Papers, EDabdabaLicenceClass Required, bool bLPlate, int32 Passengers, bool bOwnedVehicle);

	/** True when the Fines table lists this offence for the class. Read by field name: the row struct belongs to WS-F. */
	static bool AppliesTo(const UDataTable* Fines, FName OffenceId, EDabdabaVehicleClass Class);

	static FText OffenceName(const UDataTable* Fines, FName OffenceId);

	static const UDataTable* FindFines(const UObject* WorldContext);
};
