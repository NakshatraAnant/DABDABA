// Copyright [Working title]. All rights reserved.

#include "Platform/BharatPushSubsystem.h"

#include "Kismet/GameplayStatics.h"
#include "Platform/BharatPlatformBridgeAccess.h"
#include "Platform/BharatPlatformTypes.h"

namespace
{
	const TCHAR* PushSlot = TEXT("BharatPush");
}

const TArray<FString>& UBharatPushSubsystem::KnownTopics()
{
	static const TArray<FString> Known = {TEXT("events"), TEXT("season"), TEXT("store")};
	return Known;
}

void UBharatPushSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Topics = {TEXT("events"), TEXT("season")};
	if (const UBharatPushSave* Saved = Cast<UBharatPushSave>(UGameplayStatics::LoadGameFromSlot(PushSlot, 0)))
	{
		bEnabled = Saved->bEnabled;
		bAsked = Saved->bAsked;
		Topics = Saved->Topics.FilterByPredicate([](const FString& Topic) { return KnownTopics().Contains(Topic); });
	}
	Apply();
}

void UBharatPushSubsystem::SetPushEnabled(bool bInEnabled)
{
	bEnabled = bInEnabled;
	bAsked = true;
	Persist();
	Apply();
	UE_LOG(LogBharatPlatform, Log, TEXT("Push notifications %s"), bEnabled ? TEXT("on") : TEXT("off"));
}

void UBharatPushSubsystem::SetTopic(const FString& Topic, bool bOn)
{
	if (!KnownTopics().Contains(Topic))
	{
		return;
	}
	if (bOn)
	{
		Topics.AddUnique(Topic);
	}
	else
	{
		Topics.Remove(Topic);
#if BHARAT_HAS_PLATFORM_BRIDGE
		if (IBharatPlatformBridge* Bridge = GetBharatPlatformBridge())
		{
			Bridge->SetPushEnabled(false, {Topic});
		}
#endif
	}
	Persist();
	Apply();
}

void UBharatPushSubsystem::MarkOptInOffered()
{
	bAsked = true;
	Persist();
}

void UBharatPushSubsystem::Apply() const
{
#if BHARAT_HAS_PLATFORM_BRIDGE
	if (IBharatPlatformBridge* Bridge = GetBharatPlatformBridge())
	{
		Bridge->SetPushEnabled(bEnabled, bEnabled ? Topics : KnownTopics());
	}
#endif
}

void UBharatPushSubsystem::Persist() const
{
	UBharatPushSave* Data = Cast<UBharatPushSave>(UGameplayStatics::CreateSaveGameObject(UBharatPushSave::StaticClass()));
	Data->bEnabled = bEnabled;
	Data->bAsked = bAsked;
	Data->Topics = Topics;
	UGameplayStatics::SaveGameToSlot(Data, PushSlot, 0);
}
