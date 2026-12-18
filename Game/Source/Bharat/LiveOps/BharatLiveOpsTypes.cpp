// Copyright [Working title]. All rights reserved.

#include "LiveOps/BharatLiveOpsTypes.h"

#include "Core/BharatContentSubsystem.h"

DEFINE_LOG_CATEGORY(LogBharatLiveOps);

BHARAT_REGISTER_CONTENT_TABLE("Cosmetics", FBharatCosmeticRow, "Cosmetics.json");
BHARAT_REGISTER_CONTENT_TABLE("GoldPacks", FBharatStoreProductRow, "GoldPacks.json");
BHARAT_REGISTER_CONTENT_TABLE("VipTiers", FBharatVipTierRow, "VipTiers.json");
BHARAT_REGISTER_CONTENT_TABLE("Events", FBharatLiveEventRow, "Events.json");
