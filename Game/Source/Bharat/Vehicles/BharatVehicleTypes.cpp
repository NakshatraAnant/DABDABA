// Copyright [Working title]. All rights reserved.

#include "Vehicles/BharatVehicleTypes.h"

#include "Core/BharatContentSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"

DEFINE_LOG_CATEGORY(LogBharatVehicles);

BHARAT_REGISTER_CONTENT_TABLE("Vehicles", FBharatVehicleRow, "Vehicles.json");
BHARAT_REGISTER_CONTENT_TABLE("VehiclePhysics", FBharatVehiclePhysicsRow, "VehiclePhysics.json");
BHARAT_REGISTER_CONTENT_TABLE("VehicleSurfaces", FBharatSurfaceRow, "VehicleSurfaces.json");
BHARAT_REGISTER_CONTENT_TABLE("VehicleBreakdowns", FBharatBreakdownRow, "VehicleBreakdowns.json");
BHARAT_REGISTER_CONTENT_TABLE("RtoQuiz", FBharatRtoQuizRow, "RtoQuiz.json");
BHARAT_REGISTER_CONTENT_TABLE("RtoCourses", FBharatRtoCourseRow, "RtoCourses.json");
BHARAT_REGISTER_CONTENT_TABLE("RtoQuestions", FBharatRtoQuestionRow, "RtoQuestions.json");

namespace
{
	template <typename RowType>
	const RowType* FindContentRow(const UObject* WorldContext, FName TableId, FName RowId)
	{
		const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
		const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
		const UBharatContentSubsystem* Content = GameInstance ? GameInstance->GetSubsystem<UBharatContentSubsystem>() : nullptr;
		const UDataTable* Table = Content ? Content->GetTable(TableId) : nullptr;
		return Table ? Table->FindRow<RowType>(RowId, TEXT("BharatVehicles"), false) : nullptr;
	}
}

const FBharatVehicleRow* FBharatVehicleStatics::FindVehicle(const UObject* WorldContext, FName RowId)
{
	return FindContentRow<FBharatVehicleRow>(WorldContext, BharatVehicleTables::Vehicles, RowId);
}

const FBharatVehiclePhysicsRow& FBharatVehicleStatics::FindPhysics(const UObject* WorldContext, FName RowId)
{
	static const FBharatVehiclePhysicsRow Defaults;
	const FBharatVehiclePhysicsRow* Row = FindContentRow<FBharatVehiclePhysicsRow>(WorldContext, BharatVehicleTables::Physics, RowId);
	return Row ? *Row : Defaults;
}

const FBharatSurfaceRow& FBharatVehicleStatics::FindSurface(const UObject* WorldContext, FName SurfaceId)
{
	static const FBharatSurfaceRow Defaults;
	const FBharatSurfaceRow* Row = FindContentRow<FBharatSurfaceRow>(WorldContext, BharatVehicleTables::Surfaces, SurfaceId);
	return Row ? *Row : Defaults;
}

const FBharatBreakdownRow& FBharatVehicleStatics::FindBreakdown(const UObject* WorldContext, EBharatVehicleClass Class)
{
	static const FBharatBreakdownRow Defaults;
	const FBharatBreakdownRow* Row = FindContentRow<FBharatBreakdownRow>(WorldContext, BharatVehicleTables::Breakdowns, ClassToId(Class));
	return Row ? *Row : Defaults;
}

EBharatVehicleClass FBharatVehicleStatics::ClassFromId(const FString& Id)
{
	if (Id == TEXT("two_wheeler"))
	{
		return EBharatVehicleClass::TwoWheeler;
	}
	if (Id == TEXT("three_wheeler"))
	{
		return EBharatVehicleClass::ThreeWheeler;
	}
	return Id == TEXT("service") ? EBharatVehicleClass::Service : EBharatVehicleClass::Car;
}

FName FBharatVehicleStatics::ClassToId(EBharatVehicleClass Class)
{
	switch (Class)
	{
	case EBharatVehicleClass::TwoWheeler: return TEXT("two_wheeler");
	case EBharatVehicleClass::ThreeWheeler: return TEXT("three_wheeler");
	case EBharatVehicleClass::Service: return TEXT("service");
	default: return TEXT("car");
	}
}

EBharatLicenceClass FBharatVehicleStatics::LicenceFromId(const FString& Id)
{
	if (Id == TEXT("mcwog")) return EBharatLicenceClass::Mcwog;
	if (Id == TEXT("mcwg")) return EBharatLicenceClass::Mcwg;
	if (Id == TEXT("auto")) return EBharatLicenceClass::Auto;
	if (Id == TEXT("lmv")) return EBharatLicenceClass::Lmv;
	return EBharatLicenceClass::None;
}

FName FBharatVehicleStatics::LicenceToId(EBharatLicenceClass Class)
{
	switch (Class)
	{
	case EBharatLicenceClass::Mcwog: return TEXT("mcwog");
	case EBharatLicenceClass::Mcwg: return TEXT("mcwg");
	case EBharatLicenceClass::Auto: return TEXT("auto");
	case EBharatLicenceClass::Lmv: return TEXT("lmv");
	default: return NAME_None;
	}
}

bharat::rules::EVehicleClass FBharatVehicleStatics::ToRules(EBharatVehicleClass Class)
{
	switch (Class)
	{
	case EBharatVehicleClass::TwoWheeler: return bharat::rules::EVehicleClass::TwoWheeler;
	case EBharatVehicleClass::ThreeWheeler: return bharat::rules::EVehicleClass::ThreeWheeler;
	case EBharatVehicleClass::Service: return bharat::rules::EVehicleClass::Service;
	default: return bharat::rules::EVehicleClass::Car;
	}
}

bharat::rules::ELicenceClass FBharatVehicleStatics::ToRules(EBharatLicenceClass Class)
{
	switch (Class)
	{
	case EBharatLicenceClass::Mcwog: return bharat::rules::ELicenceClass::Mcwog;
	case EBharatLicenceClass::Mcwg: return bharat::rules::ELicenceClass::Mcwg;
	case EBharatLicenceClass::Auto: return bharat::rules::ELicenceClass::Auto;
	case EBharatLicenceClass::Lmv: return bharat::rules::ELicenceClass::Lmv;
	default: return bharat::rules::ELicenceClass::None;
	}
}

bharat::rules::EGearboxKind FBharatVehicleStatics::GearboxFromId(const FString& Id)
{
	if (Id == TEXT("cvt"))
	{
		return bharat::rules::EGearboxKind::Cvt;
	}
	return Id == TEXT("automatic") ? bharat::rules::EGearboxKind::Automatic : bharat::rules::EGearboxKind::Manual;
}

FString FBharatVehicleStatics::FuelItem(const FString& Fuel)
{
	if (Fuel == TEXT("cng"))
	{
		return TEXT("fuel_cng_kg");
	}
	return Fuel == TEXT("diesel") ? TEXT("fuel_diesel_l") : TEXT("fuel_petrol_l");
}
