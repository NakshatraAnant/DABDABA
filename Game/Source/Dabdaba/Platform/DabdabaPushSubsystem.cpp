// Copyright DABDABA. All rights reserved.

#include "Platform/DabdabaPushSubsystem.h"

#include "Kismet/GameplayStatics.h"
#include "Platform/DabdabaPlatformBridgeAccess.h"
#include "Platform/DabdabaPlatformTypes.h"

namespace
{
	const TCHAR* PushSlot = TEXT("DabdabaPush");
}

const TArray<FString>& UDabdabaPushSubsystem::KnownTopics()
{
	static const TArray<FString> Known = {TEXT("events"), TEXT("season"), TEXT("store")};
	return Known;
}

void UDabdabaPushSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Topics = {TEXT("events"), TEXT("season")};
	if (const UDabdabaPushSave* Saved = Cast<UDabdabaPushSave>(UGameplayStatics::LoadGameFromSlot(PushSlot, 0)))
	{
		bEnabled = Saved->bEnabled;
		bAsked = Saved->bAsked;
		Topics = Saved->Topics.FilterByPredicate([](const FString& Topic) { return KnownTopics().Contains(Topic); });
	}
	Apply();
}

void UDabdabaPushSubsystem::SetPushEnabled(bool bInEnabled)
{
	bEnabled = bInEnabled;
	bAsked = true;
	Persist();
	Apply();
	UE_LOG(LogDabdabaPlatform, Log, TEXT("Push notifications %s"), bEnabled ? TEXT("on") : TEXT("off"));
}

void UDabdabaPushSubsystem::SetTopic(const FString& Topic, bool bOn)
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
#if DABDABA_HAS_PLATFORM_BRIDGE
		if (IDabdabaPlatformBridge* Bridge = GetDabdabaPlatformBridge())
		{
			Bridge->SetPushEnabled(false, {Topic});
		}
#endif
	}
	Persist();
	Apply();
}

void UDabdabaPushSubsystem::MarkOptInOffered()
{
	bAsked = true;
	Persist();
}

void UDabdabaPushSubsystem::Apply() const
{
#if DABDABA_HAS_PLATFORM_BRIDGE
	if (IDabdabaPlatformBridge* Bridge = GetDabdabaPlatformBridge())
	{
		Bridge->SetPushEnabled(bEnabled, bEnabled ? Topics : KnownTopics());
	}
#endif
}

void UDabdabaPushSubsystem::Persist() const
{
	UDabdabaPushSave* Data = Cast<UDabdabaPushSave>(UGameplayStatics::CreateSaveGameObject(UDabdabaPushSave::StaticClass()));
	Data->bEnabled = bEnabled;
	Data->bAsked = bAsked;
	Data->Topics = Topics;
	UGameplayStatics::SaveGameToSlot(Data, PushSlot, 0);
}
