// Copyright DABDABA. All rights reserved.

#include "Vehicles/DabdabaVehicleTypes.h"

#include "Core/DabdabaContentSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"

DEFINE_LOG_CATEGORY(LogDabdabaVehicles);

DABDABA_REGISTER_CONTENT_TABLE("Vehicles", FDabdabaVehicleRow, "Vehicles.json");
DABDABA_REGISTER_CONTENT_TABLE("VehiclePhysics", FDabdabaVehiclePhysicsRow, "VehiclePhysics.json");
DABDABA_REGISTER_CONTENT_TABLE("VehicleSurfaces", FDabdabaSurfaceRow, "VehicleSurfaces.json");
DABDABA_REGISTER_CONTENT_TABLE("VehicleBreakdowns", FDabdabaBreakdownRow, "VehicleBreakdowns.json");
DABDABA_REGISTER_CONTENT_TABLE("RtoQuiz", FDabdabaRtoQuizRow, "RtoQuiz.json");
DABDABA_REGISTER_CONTENT_TABLE("RtoCourses", FDabdabaRtoCourseRow, "RtoCourses.json");
DABDABA_REGISTER_CONTENT_TABLE("RtoQuestions", FDabdabaRtoQuestionRow, "RtoQuestions.json");

namespace
{
	template <typename RowType>
	const RowType* FindContentRow(const UObject* WorldContext, FName TableId, FName RowId)
	{
		const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
		const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
		const UDabdabaContentSubsystem* Content = GameInstance ? GameInstance->GetSubsystem<UDabdabaContentSubsystem>() : nullptr;
		const UDataTable* Table = Content ? Content->GetTable(TableId) : nullptr;
		return Table ? Table->FindRow<RowType>(RowId, TEXT("DabdabaVehicles"), false) : nullptr;
	}
}

const FDabdabaVehicleRow* FDabdabaVehicleStatics::FindVehicle(const UObject* WorldContext, FName RowId)
{
	return FindContentRow<FDabdabaVehicleRow>(WorldContext, DabdabaVehicleTables::Vehicles, RowId);
}

const FDabdabaVehiclePhysicsRow& FDabdabaVehicleStatics::FindPhysics(const UObject* WorldContext, FName RowId)
{
	static const FDabdabaVehiclePhysicsRow Defaults;
	const FDabdabaVehiclePhysicsRow* Row = FindContentRow<FDabdabaVehiclePhysicsRow>(WorldContext, DabdabaVehicleTables::Physics, RowId);
	return Row ? *Row : Defaults;
}

const FDabdabaSurfaceRow& FDabdabaVehicleStatics::FindSurface(const UObject* WorldContext, FName SurfaceId)
{
	static const FDabdabaSurfaceRow Defaults;
	const FDabdabaSurfaceRow* Row = FindContentRow<FDabdabaSurfaceRow>(WorldContext, DabdabaVehicleTables::Surfaces, SurfaceId);
	return Row ? *Row : Defaults;
}

const FDabdabaBreakdownRow& FDabdabaVehicleStatics::FindBreakdown(const UObject* WorldContext, EDabdabaVehicleClass Class)
{
	static const FDabdabaBreakdownRow Defaults;
	const FDabdabaBreakdownRow* Row = FindContentRow<FDabdabaBreakdownRow>(WorldContext, DabdabaVehicleTables::Breakdowns, ClassToId(Class));
	return Row ? *Row : Defaults;
}

EDabdabaVehicleClass FDabdabaVehicleStatics::ClassFromId(const FString& Id)
{
	if (Id == TEXT("two_wheeler"))
	{
		return EDabdabaVehicleClass::TwoWheeler;
	}
	if (Id == TEXT("three_wheeler"))
	{
		return EDabdabaVehicleClass::ThreeWheeler;
	}
	return Id == TEXT("service") ? EDabdabaVehicleClass::Service : EDabdabaVehicleClass::Car;
}

FName FDabdabaVehicleStatics::ClassToId(EDabdabaVehicleClass Class)
{
	switch (Class)
	{
	case EDabdabaVehicleClass::TwoWheeler: return TEXT("two_wheeler");
	case EDabdabaVehicleClass::ThreeWheeler: return TEXT("three_wheeler");
	case EDabdabaVehicleClass::Service: return TEXT("service");
	default: return TEXT("car");
	}
}

EDabdabaLicenceClass FDabdabaVehicleStatics::LicenceFromId(const FString& Id)
{
	if (Id == TEXT("mcwog")) return EDabdabaLicenceClass::Mcwog;
	if (Id == TEXT("mcwg")) return EDabdabaLicenceClass::Mcwg;
	if (Id == TEXT("auto")) return EDabdabaLicenceClass::Auto;
	if (Id == TEXT("lmv")) return EDabdabaLicenceClass::Lmv;
	return EDabdabaLicenceClass::None;
}

FName FDabdabaVehicleStatics::LicenceToId(EDabdabaLicenceClass Class)
{
	switch (Class)
	{
	case EDabdabaLicenceClass::Mcwog: return TEXT("mcwog");
	case EDabdabaLicenceClass::Mcwg: return TEXT("mcwg");
	case EDabdabaLicenceClass::Auto: return TEXT("auto");
	case EDabdabaLicenceClass::Lmv: return TEXT("lmv");
	default: return NAME_None;
	}
}

dabdaba::rules::EVehicleClass FDabdabaVehicleStatics::ToRules(EDabdabaVehicleClass Class)
{
	switch (Class)
	{
	case EDabdabaVehicleClass::TwoWheeler: return dabdaba::rules::EVehicleClass::TwoWheeler;
	case EDabdabaVehicleClass::ThreeWheeler: return dabdaba::rules::EVehicleClass::ThreeWheeler;
	case EDabdabaVehicleClass::Service: return dabdaba::rules::EVehicleClass::Service;
	default: return dabdaba::rules::EVehicleClass::Car;
	}
}

dabdaba::rules::ELicenceClass FDabdabaVehicleStatics::ToRules(EDabdabaLicenceClass Class)
{
	switch (Class)
	{
	case EDabdabaLicenceClass::Mcwog: return dabdaba::rules::ELicenceClass::Mcwog;
	case EDabdabaLicenceClass::Mcwg: return dabdaba::rules::ELicenceClass::Mcwg;
	case EDabdabaLicenceClass::Auto: return dabdaba::rules::ELicenceClass::Auto;
	case EDabdabaLicenceClass::Lmv: return dabdaba::rules::ELicenceClass::Lmv;
	default: return dabdaba::rules::ELicenceClass::None;
	}
}

dabdaba::rules::EGearboxKind FDabdabaVehicleStatics::GearboxFromId(const FString& Id)
{
	if (Id == TEXT("cvt"))
	{
		return dabdaba::rules::EGearboxKind::Cvt;
	}
	return Id == TEXT("automatic") ? dabdaba::rules::EGearboxKind::Automatic : dabdaba::rules::EGearboxKind::Manual;
}

FString FDabdabaVehicleStatics::FuelItem(const FString& Fuel)
{
	if (Fuel == TEXT("cng"))
	{
		return TEXT("fuel_cng_kg");
	}
	return Fuel == TEXT("diesel") ? TEXT("fuel_diesel_l") : TEXT("fuel_petrol_l");
}
