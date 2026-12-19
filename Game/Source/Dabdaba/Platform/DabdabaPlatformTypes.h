// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "Engine/DeveloperSettings.h"

#include "DabdabaPlatformTypes.generated.h"

DABDABA_API DECLARE_LOG_CATEGORY_EXTERN(LogDabdabaPlatform, Log, All);

/** One graphics tier (data/tables/device_tiers.json -> DeviceTiers). */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaDeviceTierRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tier") FString Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tier") FString DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tier") int32 TierIndex = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tier") FString DeviceProfile;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tier") float MinRamGb = 4.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tier") float BenchmarkMinP10Fps = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tier") int32 RenderHeight = 720;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tier") int32 MaxNpcs = 30;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tier") int32 MaxCars = 25;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tier") float DrawDistanceM = 400.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tier") int32 DrawCallBudget = 200;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tier") int32 TriangleBudget = 400000;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tier") int32 MemoryBudgetMb = 1800;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tier") TArray<FString> ChipsetHints;
};

/** What the player agreed to under the DPDP Act consent screen. Nothing optional is collected before bDecided. */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaConsentState
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Consent") bool bDecided = false;
	UPROPERTY(BlueprintReadOnly, Category = "Consent") FString Version;
	UPROPERTY(BlueprintReadOnly, Category = "Consent") bool bAnalytics = false;
	UPROPERTY(BlueprintReadOnly, Category = "Consent") bool bCrashReports = false;
	UPROPERTY(BlueprintReadOnly, Category = "Consent") bool bPersonalisedAds = false;
};

UENUM(BlueprintType)
enum class EDabdabaAgeVerification : uint8
{
	/** Google Play gave no usable answer, which is normal in many places. */
	Unknown,
	VerifiedAdult,
	/** The account belongs to someone under 18: the backend closes it (D-803). */
	Under18
};

/**
 * Platform service settings (Project Settings > Game > Dabdaba Platform). Ids here are public identifiers, not
 * secrets. The AdMob app id is also read by DabdabaPlatform_UPL.xml from this section of DefaultEngine.ini.
 */
UCLASS(Config = Engine, DefaultConfig, meta = (DisplayName = "Dabdaba Platform"))
class DABDABA_API UDabdabaPlatformSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	static const UDabdabaPlatformSettings* Get() { return GetDefault<UDabdabaPlatformSettings>(); }

	/**
	 * Puts Google Mobile Ads into the Android build. Off for launch (D-805), so the library is not even there. Turning
	 * ads on needs this, the remote-config switch ads.rewarded_enabled and DABDABA_REWARDED_ADS=on on the backend.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Ads")
	bool bIncludeRewardedAds = false;

	/** Google's public sample ids until the real AdMob account exists (docs/manual/WS-G.md). */
	UPROPERTY(Config, EditAnywhere, Category = "Ads")
	FString AdMobAppId = TEXT("ca-app-pub-3940256099942544~3347511713");

	UPROPERTY(Config, EditAnywhere, Category = "Ads")
	FString RewardedAdUnitId = TEXT("ca-app-pub-3940256099942544/5224354917");

	/** Ads must not be much more mature than the game (16+): Teen. */
	UPROPERTY(Config, EditAnywhere, Category = "Ads")
	FString MaxAdContentRating = TEXT("T");

	/** Google Cloud project number linked to Play Integrity. 0 uses the Play Console link. */
	UPROPERTY(Config, EditAnywhere, Category = "Integrity")
	int64 CloudProjectNumber = 0;

	/** Version string of the consent text; a new version asks again. */
	UPROPERTY(Config, EditAnywhere, Category = "Privacy")
	FString ConsentVersion = TEXT("2026-12-v1");

	UPROPERTY(Config, EditAnywhere, Category = "Privacy")
	FString PrivacyPolicyUrl = TEXT("https://example.invalid/privacy");

	/** False until the founder has set a real address (docs/manual/WS-G.md). Buttons that open the policy hide until then. */
	bool HasPrivacyPolicy() const { return PrivacyPolicyUrl.StartsWith(TEXT("https://")) && !PrivacyPolicyUrl.Contains(TEXT("example.invalid")); }

	/** Seconds between remote-config fetches while the game runs. */
	UPROPERTY(Config, EditAnywhere, Category = "Remote config", meta = (ClampMin = "60"))
	int32 RemoteConfigRefreshSeconds = 43200;
};
