// Copyright DABDABA. All rights reserved.

#include "Economy/DabdabaEconomyTypes.h"

#include "Core/DabdabaContentSubsystem.h"
#include "Law/DabdabaGameplayHelpers.h"
#include "Rules/RulesCommon.h"
#include "UObject/UnrealType.h"

DEFINE_LOG_CATEGORY(LogDabdabaEconomy);

DABDABA_REGISTER_CONTENT_TABLE("Prices", FDabdabaPriceRow, "Prices.json");
DABDABA_REGISTER_CONTENT_TABLE("Shops", FDabdabaShopRow, "Shops.json");
DABDABA_REGISTER_CONTENT_TABLE("EconomyRules", FDabdabaEconomyRulesRow, "EconomyRules.json");

namespace DabdabaEconomy
{
	const FDabdabaEconomyRulesRow& GetEconomyRules(const UObject* WorldContext)
	{
		static const FDabdabaEconomyRulesRow Fallback;
		if (const UDabdabaContentSubsystem* Content = DabdabaGameplay::GetContent(WorldContext))
		{
			if (const UDataTable* Table = Content->GetTable(DabdabaEconomyTables::EconomyRules))
			{
				if (const FDabdabaEconomyRulesRow* Row = Table->FindRow<FDabdabaEconomyRulesRow>(TEXT("default"), TEXT("GetEconomyRules"), false))
				{
					return *Row;
				}
			}
		}
		return Fallback;
	}

	int64 ExpectedTotal(double UnitPrice, int32 Quantity, int32 PriceModifierPercent)
	{
		if (Quantity <= 0 || UnitPrice < 0.0)
		{
			return 0;
		}
		const double Raw = UnitPrice * static_cast<double>(Quantity) * (100.0 + static_cast<double>(PriceModifierPercent)) / 100.0;
		return dabdaba::rules::RoundRupees(Raw);
	}

	bool ReadNumericField(const UDataTable* Table, FName RowName, FName FieldName, double& OutValue)
	{
		if (!Table || !Table->GetRowStruct())
		{
			return false;
		}
		const uint8* Row = Table->FindRowUnchecked(RowName);
		const FNumericProperty* Property = CastField<FNumericProperty>(Table->GetRowStruct()->FindPropertyByName(FieldName));
		if (!Row || !Property)
		{
			return false;
		}
		const void* ValuePtr = Property->ContainerPtrToValuePtr<void>(Row);
		OutValue = Property->IsFloatingPoint() ? Property->GetFloatingPointPropertyValue(ValuePtr) : static_cast<double>(Property->GetSignedIntPropertyValue(ValuePtr));
		return true;
	}

	FName SnakeToPascal(const FString& Snake)
	{
		TArray<FString> Parts;
		Snake.ParseIntoArray(Parts, TEXT("_"));
		FString Out;
		for (FString& Part : Parts)
		{
			if (Part.Len() > 0)
			{
				Out += Part.Left(1).ToUpper() + Part.Mid(1);
			}
		}
		return FName(*Out);
	}

	bool GetUnitPrice(const UDabdabaContentSubsystem* Content, const FDabdabaShopRow& Shop, FName ItemId, double& OutUnitPrice)
	{
		if (!Content || !Shop.Items.Contains(ItemId.ToString()))
		{
			return false;
		}
		if (!Shop.VehiclePrice.IsEmpty())
		{
			// Vehicle rows belong to WS-E; read the price column by its generated name so no type is shared.
			return ReadNumericField(Content->GetTable(DabdabaEconomyTables::Vehicles), ItemId, SnakeToPascal(Shop.VehiclePrice), OutUnitPrice);
		}
		if (const UDataTable* Prices = Content->GetTable(DabdabaEconomyTables::Prices))
		{
			if (const FDabdabaPriceRow* Price = Prices->FindRow<FDabdabaPriceRow>(ItemId, TEXT("GetUnitPrice"), false))
			{
				OutUnitPrice = Price->IsMetered() ? static_cast<double>(Price->PricePerUnit) : static_cast<double>(Price->Price);
				return true;
			}
		}
		// Weapons are sold from the Firearms table (price column), so the gun shop works from one source too.
		if (const UDataTable* Firearms = Content->GetTable(TEXT("Firearms")))
		{
			return ReadNumericField(Firearms, ItemId, TEXT("Price"), OutUnitPrice);
		}
		return false;
	}
}
