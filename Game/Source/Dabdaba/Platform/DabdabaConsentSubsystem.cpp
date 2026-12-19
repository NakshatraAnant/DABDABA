// Copyright DABDABA. All rights reserved.

#include "Platform/DabdabaConsentSubsystem.h"

#include "Backend/DabdabaBackendSubsystem.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Kismet/GameplayStatics.h"
#include "Platform/DabdabaPlatformBridgeAccess.h"

void UDabdabaConsentSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (UDabdabaBackendSubsystem* Backend = Collection.InitializeDependency<UDabdabaBackendSubsystem>())
	{
		Backend->OnSessionChanged.AddUniqueDynamic(this, &UDabdabaConsentSubsystem::HandleSession);
		Backend->OnLoginStateChanged.AddUniqueDynamic(this, &UDabdabaConsentSubsystem::HandleLogin);
		Backend->OnProfileChanged.AddUniqueDynamic(this, &UDabdabaConsentSubsystem::HandleProfile);
	}
	Refresh();
}

bool UDabdabaConsentSubsystem::NeedsConsent() const
{
	return !Chosen.bDecided || Chosen.Version != UDabdabaPlatformSettings::Get()->ConsentVersion;
}

FDabdabaConsentState UDabdabaConsentSubsystem::ComputeEffective(const FDabdabaConsentState& Wanted, bool bSignedIn)
{
	FDabdabaConsentState Out = Wanted;
	Out.bAnalytics = Wanted.bAnalytics && bSignedIn;
	Out.bPersonalisedAds = Wanted.bPersonalisedAds && bSignedIn;
	Out.bCrashReports = Wanted.bCrashReports && bSignedIn;
	return Out;
}

void UDabdabaConsentSubsystem::HandleSession(bool)
{
	Refresh();
}

void UDabdabaConsentSubsystem::HandleLogin(EDabdabaLoginState, const FString&)
{
	Refresh();
}

void UDabdabaConsentSubsystem::HandleProfile(const FDabdabaAccountProfile&)
{
	Refresh();
}

void UDabdabaConsentSubsystem::Refresh()
{
	const UDabdabaBackendSubsystem* Backend = GetGameInstance()->GetSubsystem<UDabdabaBackendSubsystem>();
	const FString UserId = Backend ? Backend->GetSession().UserId : FString();
	const bool bReady = Backend && !UserId.IsEmpty() && Backend->GetLoginState() == EDabdabaLoginState::Ready;
	const FDabdabaConsentState Before = Effective;
	const bool bNeededBefore = NeedsConsent();
	Chosen = FDabdabaConsentState();
	if (!UserId.IsEmpty())
	{
		const UDabdabaConsentSave* Saved = Cast<UDabdabaConsentSave>(UGameplayStatics::LoadGameFromSlot(SlotName(), 0));
		if (const FDabdabaConsentState* Mine = Saved ? Saved->ByAccount.Find(UserId) : nullptr)
		{
			Chosen = *Mine;
		}
		else if (bReady)
		{
			// A known account on a new phone: the server already holds this player's decision.
			const FDabdabaAccountProfile& Profile = Backend->GetProfile();
			Chosen.bDecided = true;
			Chosen.Version = UDabdabaPlatformSettings::Get()->ConsentVersion;
			Chosen.bAnalytics = Profile.bConsentAnalytics;
			Chosen.bCrashReports = Profile.bConsentCrashReports;
			Chosen.bPersonalisedAds = Profile.bConsentPersonalisedAds;
		}
	}
	Effective = ComputeEffective(Chosen, bReady);
	ApplyToPlatform();
	if (Before.bAnalytics != Effective.bAnalytics || Before.bCrashReports != Effective.bCrashReports || Before.bPersonalisedAds != Effective.bPersonalisedAds || bNeededBefore != NeedsConsent())
	{
		OnConsentChanged.Broadcast(Effective);
	}
}

void UDabdabaConsentSubsystem::SetConsent(bool bAnalytics, bool bCrashReports, bool bPersonalisedAds)
{
	Chosen.bDecided = true;
	Chosen.Version = UDabdabaPlatformSettings::Get()->ConsentVersion;
	Chosen.bAnalytics = bAnalytics;
	Chosen.bCrashReports = bCrashReports;
	Chosen.bPersonalisedAds = bPersonalisedAds;
	Save();
	UDabdabaBackendSubsystem* Backend = GetGameInstance()->GetSubsystem<UDabdabaBackendSubsystem>();
	const bool bReady = Backend && Backend->GetLoginState() == EDabdabaLoginState::Ready;
	Effective = ComputeEffective(Chosen, bReady);
	ApplyToPlatform();
	UE_LOG(LogDabdabaPlatform, Log, TEXT("Consent %s: analytics=%d crash=%d ads=%d"), *Chosen.Version, Chosen.bAnalytics, Chosen.bCrashReports, Chosen.bPersonalisedAds);
	OnConsentChanged.Broadcast(Effective);
	if (Backend && Backend->GetLoginState() == EDabdabaLoginState::NeedsConsent)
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
		Backend->CallRpc(TEXT("account_bootstrap"), Payload, FDabdabaRpcComplete::CreateWeakLambda(this, [](const FDabdabaRpcResult& Result)
		{
			UE_CLOG(!Result.bOk, LogDabdabaPlatform, Warning, TEXT("The account's consent record was not updated: %s"), *Result.Reason);
		}));
	}
}

void UDabdabaConsentSubsystem::Save() const
{
	const UDabdabaBackendSubsystem* Backend = GetGameInstance()->GetSubsystem<UDabdabaBackendSubsystem>();
	const FString UserId = Backend ? Backend->GetSession().UserId : FString();
	if (UserId.IsEmpty())
	{
		return;
	}
	UDabdabaConsentSave* Data = Cast<UDabdabaConsentSave>(UGameplayStatics::LoadGameFromSlot(SlotName(), 0));
	if (!Data)
	{
		Data = Cast<UDabdabaConsentSave>(UGameplayStatics::CreateSaveGameObject(UDabdabaConsentSave::StaticClass()));
	}
	Data->ByAccount.Add(UserId, Chosen);
	UGameplayStatics::SaveGameToSlot(Data, SlotName(), 0);
}

void UDabdabaConsentSubsystem::ApplyToPlatform() const
{
#if DABDABA_HAS_PLATFORM_BRIDGE
	if (IDabdabaPlatformBridge* Bridge = GetDabdabaPlatformBridge())
	{
		const bool bValid = !NeedsConsent();
		Bridge->SetConsentMode(bValid && Effective.bAnalytics, bValid && Effective.bPersonalisedAds);
		Bridge->SetAnalyticsCollectionEnabled(bValid && Effective.bAnalytics);
		Bridge->SetCrashCollectionEnabled(bValid && Effective.bCrashReports);
	}
#endif
}
