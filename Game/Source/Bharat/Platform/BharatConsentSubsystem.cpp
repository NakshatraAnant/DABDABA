// Copyright [Working title]. All rights reserved.

#include "Platform/BharatConsentSubsystem.h"

#include "Backend/BharatBackendSubsystem.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Kismet/GameplayStatics.h"
#include "Platform/BharatPlatformBridgeAccess.h"

void UBharatConsentSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (UBharatBackendSubsystem* Backend = Collection.InitializeDependency<UBharatBackendSubsystem>())
	{
		Backend->OnSessionChanged.AddUniqueDynamic(this, &UBharatConsentSubsystem::HandleSession);
		Backend->OnLoginStateChanged.AddUniqueDynamic(this, &UBharatConsentSubsystem::HandleLogin);
		Backend->OnProfileChanged.AddUniqueDynamic(this, &UBharatConsentSubsystem::HandleProfile);
	}
	Refresh();
}

bool UBharatConsentSubsystem::NeedsConsent() const
{
	return !Chosen.bDecided || Chosen.Version != UBharatPlatformSettings::Get()->ConsentVersion;
}

FBharatConsentState UBharatConsentSubsystem::ComputeEffective(const FBharatConsentState& Wanted, bool bSignedIn, bool bIsAdult)
{
	FBharatConsentState Out = Wanted;
	Out.bAnalytics = Wanted.bAnalytics && bSignedIn && bIsAdult;
	Out.bPersonalisedAds = Wanted.bPersonalisedAds && bSignedIn && bIsAdult;
	Out.bCrashReports = Wanted.bCrashReports && bSignedIn;
	return Out;
}

bool UBharatConsentSubsystem::CanOfferTracking() const
{
	const UBharatBackendSubsystem* Backend = GetGameInstance()->GetSubsystem<UBharatBackendSubsystem>();
	if (Backend && Backend->GetLoginState() == EBharatLoginState::Ready)
	{
		return Backend->GetProfile().bIsAdult;
	}
	return IsAdultBirthYear(DeclaredBirthYear, (FDateTime::UtcNow() + FTimespan::FromMinutes(330)).GetYear());
}

void UBharatConsentSubsystem::HandleSession(bool)
{
	Refresh();
}

void UBharatConsentSubsystem::HandleLogin(EBharatLoginState NewState, const FString&)
{
	if (NewState == EBharatLoginState::SignedOut || NewState == EBharatLoginState::Ready)
	{
		DeclaredBirthYear = 0;
	}
	Refresh();
}

void UBharatConsentSubsystem::HandleProfile(const FBharatAccountProfile&)
{
	Refresh();
}

void UBharatConsentSubsystem::Refresh()
{
	const UBharatBackendSubsystem* Backend = GetGameInstance()->GetSubsystem<UBharatBackendSubsystem>();
	const FString UserId = Backend ? Backend->GetSession().UserId : FString();
	const bool bReady = Backend && !UserId.IsEmpty() && Backend->GetLoginState() == EBharatLoginState::Ready;
	const FBharatConsentState Before = Effective;
	const bool bNeededBefore = NeedsConsent();
	Chosen = FBharatConsentState();
	if (!UserId.IsEmpty())
	{
		const UBharatConsentSave* Saved = Cast<UBharatConsentSave>(UGameplayStatics::LoadGameFromSlot(SlotName(), 0));
		if (const FBharatConsentState* Mine = Saved ? Saved->ByAccount.Find(UserId) : nullptr)
		{
			Chosen = *Mine;
		}
		else if (bReady)
		{
			// A known account on a new phone: the server already holds this player's decision.
			const FBharatAccountProfile& Profile = Backend->GetProfile();
			Chosen.bDecided = true;
			Chosen.Version = UBharatPlatformSettings::Get()->ConsentVersion;
			Chosen.bAnalytics = Profile.bConsentAnalytics;
			Chosen.bCrashReports = Profile.bConsentCrashReports;
			Chosen.bPersonalisedAds = Profile.bConsentPersonalisedAds;
		}
	}
	Effective = ComputeEffective(Chosen, bReady, bReady && Backend->GetProfile().bIsAdult);
	ApplyToPlatform();
	if (Before.bAnalytics != Effective.bAnalytics || Before.bCrashReports != Effective.bCrashReports || Before.bPersonalisedAds != Effective.bPersonalisedAds || bNeededBefore != NeedsConsent())
	{
		OnConsentChanged.Broadcast(Effective);
	}
}

void UBharatConsentSubsystem::SetConsent(bool bAnalytics, bool bCrashReports, bool bPersonalisedAds)
{
	// A minor's choice is stored and sent as "no", so nothing switches on by itself later.
	const bool bMayTrack = CanOfferTracking();
	Chosen.bDecided = true;
	Chosen.Version = UBharatPlatformSettings::Get()->ConsentVersion;
	Chosen.bAnalytics = bAnalytics && bMayTrack;
	Chosen.bCrashReports = bCrashReports;
	Chosen.bPersonalisedAds = bPersonalisedAds && bMayTrack;
	Save();
	UBharatBackendSubsystem* Backend = GetGameInstance()->GetSubsystem<UBharatBackendSubsystem>();
	const bool bReady = Backend && Backend->GetLoginState() == EBharatLoginState::Ready;
	Effective = ComputeEffective(Chosen, bReady, bReady && Backend->GetProfile().bIsAdult);
	ApplyToPlatform();
	UE_LOG(LogBharatPlatform, Log, TEXT("Consent %s: analytics=%d crash=%d ads=%d"), *Chosen.Version, Chosen.bAnalytics, Chosen.bCrashReports, Chosen.bPersonalisedAds);
	OnConsentChanged.Broadcast(Effective);
	if (Backend && Backend->GetLoginState() == EBharatLoginState::NeedsConsent)
	{
		Backend->SubmitConsent(Chosen.Version, Chosen.bAnalytics, Chosen.bCrashReports, Chosen.bPersonalisedAds);
	}
	else if (bReady && Backend->GetProfile().HasAgeDeclaration())
	{
		// A change made later in Settings goes to the account too, so the server's consent log stays true.
		const TSharedRef<FJsonObject> Consents = MakeShared<FJsonObject>();
		Consents->SetBoolField(TEXT("analytics"), Chosen.bAnalytics);
		Consents->SetBoolField(TEXT("crash_reports"), Chosen.bCrashReports);
		Consents->SetBoolField(TEXT("personalised_ads"), Chosen.bPersonalisedAds);
		const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
		Payload->SetNumberField(TEXT("birth_year"), Backend->GetProfile().BirthYear);
		Payload->SetStringField(TEXT("consent_version"), Chosen.Version);
		Payload->SetObjectField(TEXT("consents"), Consents);
		Backend->CallRpc(TEXT("account_bootstrap"), Payload, FBharatRpcComplete::CreateWeakLambda(this, [](const FBharatRpcResult& Result)
		{
			UE_CLOG(!Result.bOk, LogBharatPlatform, Warning, TEXT("The account's consent record was not updated: %s"), *Result.Reason);
		}));
	}
}

void UBharatConsentSubsystem::Save() const
{
	const UBharatBackendSubsystem* Backend = GetGameInstance()->GetSubsystem<UBharatBackendSubsystem>();
	const FString UserId = Backend ? Backend->GetSession().UserId : FString();
	if (UserId.IsEmpty())
	{
		return;
	}
	UBharatConsentSave* Data = Cast<UBharatConsentSave>(UGameplayStatics::LoadGameFromSlot(SlotName(), 0));
	if (!Data)
	{
		Data = Cast<UBharatConsentSave>(UGameplayStatics::CreateSaveGameObject(UBharatConsentSave::StaticClass()));
	}
	Data->ByAccount.Add(UserId, Chosen);
	UGameplayStatics::SaveGameToSlot(Data, SlotName(), 0);
}

void UBharatConsentSubsystem::ApplyToPlatform() const
{
#if BHARAT_HAS_PLATFORM_BRIDGE
	if (IBharatPlatformBridge* Bridge = GetBharatPlatformBridge())
	{
		const bool bValid = !NeedsConsent();
		Bridge->SetConsentMode(bValid && Effective.bAnalytics, bValid && Effective.bPersonalisedAds);
		Bridge->SetAnalyticsCollectionEnabled(bValid && Effective.bAnalytics);
		Bridge->SetCrashCollectionEnabled(bValid && Effective.bCrashReports);
	}
#endif
}
