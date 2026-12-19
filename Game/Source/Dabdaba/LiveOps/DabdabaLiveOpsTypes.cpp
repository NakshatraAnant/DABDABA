// Copyright DABDABA. All rights reserved.

#include "LiveOps/DabdabaLiveOpsTypes.h"

#include "Core/DabdabaContentSubsystem.h"

DEFINE_LOG_CATEGORY(LogDabdabaLiveOps);

DABDABA_REGISTER_CONTENT_TABLE("Cosmetics", FDabdabaCosmeticRow, "Cosmetics.json");
DABDABA_REGISTER_CONTENT_TABLE("GoldPacks", FDabdabaStoreProductRow, "GoldPacks.json");
DABDABA_REGISTER_CONTENT_TABLE("VipTiers", FDabdabaVipTierRow, "VipTiers.json");
DABDABA_REGISTER_CONTENT_TABLE("Events", FDabdabaLiveEventRow, "Events.json");
