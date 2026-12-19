// Copyright DABDABA. All rights reserved.

#include "Phone/DabdabaInboxSubsystem.h"

#include "Backend/DabdabaBackendJson.h"
#include "Backend/DabdabaBackendSubsystem.h"
#include "Core/DabdabaSettings.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GenericPlatform/GenericPlatformHttp.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "LiveOps/DabdabaLiveOpsSubsystem.h"
#include "Phone/DabdabaPhoneComponent.h"
#include "UI/DabdabaText.h"

bool UDabdabaInboxSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return !IsRunningDedicatedServer() && Super::ShouldCreateSubsystem(Outer);
}

void UDabdabaInboxSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Collection.InitializeDependency<UDabdabaBackendSubsystem>();
	if (UDabdabaLiveOpsSubsystem* LiveOps = Collection.InitializeDependency<UDabdabaLiveOpsSubsystem>())
	{
		LiveOps->OnEventSoon.AddUniqueDynamic(this, &UDabdabaInboxSubsystem::HandleEventSoon);
	}
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UDabdabaInboxSubsystem::Tick), PollSeconds);
}

void UDabdabaInboxSubsystem::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
	Super::Deinitialize();
}

bool UDabdabaInboxSubsystem::Tick(float)
{
	CheckNow();
	return true;
}

void UDabdabaInboxSubsystem::CheckNow()
{
	const UDabdabaBackendSubsystem* Backend = GetGameInstance()->GetSubsystem<UDabdabaBackendSubsystem>();
	const UWorld* World = GetGameInstance()->GetWorld();
	// Wait for a phone to deliver to; persistent notifications keep until then.
	if (bRequestInFlight || !Backend || !Backend->IsSignedIn() || !UDabdabaPhoneComponent::Get(World ? World->GetFirstPlayerController() : nullptr))
	{
		return;
	}
	bRequestInFlight = true;
	const TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = FHttpModule::Get().CreateRequest();
	Request->SetVerb(TEXT("GET"));
	Request->SetURL(UDabdabaSettings::Get()->ResolveNakamaUrl() / TEXT("v2/notification?limit=50"));
	Request->SetHeader(TEXT("Authorization"), TEXT("Bearer ") + Backend->GetSessionToken());
	Request->OnProcessRequestComplete().BindWeakLambda(this, [this](FHttpRequestPtr, FHttpResponsePtr Response, bool bConnected)
	{
		bRequestInFlight = false;
		if (!bConnected || !Response.IsValid() || Response->GetResponseCode() != 200)
		{
			return;
		}
		TArray<FDabdabaInboxItem> Items;
		FString Cursor;
		if (ParseList(Response->GetContentAsString(), Items, Cursor))
		{
			Deliver(Items);
		}
	});
	Request->ProcessRequest();
}

bool UDabdabaInboxSubsystem::ParseList(const FString& Json, TArray<FDabdabaInboxItem>& OutItems, FString& OutCursor)
{
	OutItems.Reset();
	const TSharedPtr<FJsonObject> Root = DabdabaBackendJson::ParseObject(Json);
	if (!Root.IsValid())
	{
		return false;
	}
	OutCursor = DabdabaBackendJson::GetString(*Root, TEXT("cacheable_cursor"));
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (!Root->TryGetArrayField(TEXT("notifications"), List))
	{
		return true;
	}
	for (const TSharedPtr<FJsonValue>& Value : *List)
	{
		const TSharedPtr<FJsonObject>* Object = nullptr;
		if (!Value.IsValid() || !Value->TryGetObject(Object))
		{
			continue;
		}
		FDabdabaInboxItem Item;
		Item.Id = DabdabaBackendJson::GetString(**Object, TEXT("id"));
		Item.Code = static_cast<int32>(DabdabaBackendJson::GetInt64(**Object, TEXT("code")));
		Item.Subject = DabdabaBackendJson::GetString(**Object, TEXT("subject"));
		// Nakama sends content as JSON text inside the JSON.
		if (const TSharedPtr<FJsonObject> Content = DabdabaBackendJson::ParseObject(DabdabaBackendJson::GetString(**Object, TEXT("content"))))
		{
			Item.SessionId = DabdabaBackendJson::GetString(*Content, TEXT("session_id"));
			Item.MissionId = DabdabaBackendJson::GetString(*Content, TEXT("mission_id"));
			Item.Reason = DabdabaBackendJson::GetString(*Content, TEXT("reason"));
			Item.UntilUnix = DabdabaBackendJson::GetInt64(*Content, TEXT("until_ms")) / 1000;
		}
		if (!Item.Id.IsEmpty())
		{
			OutItems.Add(MoveTemp(Item));
		}
	}
	return true;
}

FDabdabaPhoneNotification UDabdabaInboxSubsystem::ToPhone(const FDabdabaInboxItem& Item)
{
	FDabdabaPhoneNotification Out;
	if (Item.Code == CodeHistoryInvite)
	{
		Out.App = DabdabaPhoneApps::History;
		Out.Title = DabdabaText::Get(TEXT("History.Invite.Title"));
		Out.Body = DabdabaText::Get(TEXT("History.Invite.Body"));
		Out.Severity = EDabdabaNotificationSeverity::Success;
		return Out;
	}
	Out.App = DabdabaPhoneApps::Messages;
	Out.Severity = Item.Code == CodeWarn ? EDabdabaNotificationSeverity::Warning : EDabdabaNotificationSeverity::Urgent;
	const TCHAR* TitleKey = TEXT("Moderation.Notice");
	switch (Item.Code)
	{
	case CodeWarn: TitleKey = TEXT("Moderation.Warned"); break;
	case CodeMute: TitleKey = TEXT("Moderation.Muted"); break;
	case CodeKick: TitleKey = TEXT("Moderation.Kicked"); break;
	case CodeBan: TitleKey = TEXT("Moderation.Banned"); break;
	default: break;
	}
	Out.Title = DabdabaText::Get(TitleKey);
	Out.Body = Item.UntilUnix > 0
		? FText::Format(DabdabaText::Get(TEXT("Moderation.ReasonUntil")), FText::FromString(Item.Reason),
			FText::FromString(FDateTime::FromUnixTimestamp(Item.UntilUnix + UDabdabaLiveOpsSubsystem::IstOffsetSeconds).ToString(TEXT("%d/%m %H:%M"))))
		: FText::FromString(Item.Reason.IsEmpty() ? Item.Subject : Item.Reason);
	return Out;
}

void UDabdabaInboxSubsystem::Deliver(const TArray<FDabdabaInboxItem>& Items)
{
	const UWorld* World = GetGameInstance()->GetWorld();
	UDabdabaPhoneComponent* Phone = UDabdabaPhoneComponent::Get(World ? World->GetFirstPlayerController() : nullptr);
	if (!Phone)
	{
		return;
	}
	TArray<FString> Handled;
	for (const FDabdabaInboxItem& Item : Items)
	{
		if (!Seen.Contains(Item.Id))
		{
			Seen.Add(Item.Id);
			Phone->AddLocalNotification(ToPhone(Item), Item.Code == CodeHistoryInvite ? Item.SessionId : FString());
		}
		Handled.Add(Item.Id);
	}
	if (Handled.Num() > 0)
	{
		DeleteHandled(Handled);
	}
}

void UDabdabaInboxSubsystem::DeleteHandled(const TArray<FString>& Ids)
{
	const UDabdabaBackendSubsystem* Backend = GetGameInstance()->GetSubsystem<UDabdabaBackendSubsystem>();
	FString Query;
	for (const FString& Id : Ids)
	{
		Query += (Query.IsEmpty() ? TEXT("?ids=") : TEXT("&ids=")) + FGenericPlatformHttp::UrlEncode(Id);
	}
	const TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = FHttpModule::Get().CreateRequest();
	Request->SetVerb(TEXT("DELETE"));
	Request->SetURL(UDabdabaSettings::Get()->ResolveNakamaUrl() / TEXT("v2/notification") + Query);
	Request->SetHeader(TEXT("Authorization"), TEXT("Bearer ") + Backend->GetSessionToken());
	Request->ProcessRequest();
}

void UDabdabaInboxSubsystem::HandleEventSoon(const FDabdabaEventOccurrence& Occurrence)
{
	const UWorld* World = GetGameInstance()->GetWorld();
	FDabdabaPhoneNotification Notification;
	Notification.App = DabdabaPhoneApps::Chirp;
	Notification.Title = FText::FromString(Occurrence.DisplayName);
	const int64 Minutes = FMath::Max<int64>(1, (Occurrence.StartUnix - FDateTime::UtcNow().ToUnixTimestamp() + 59) / 60);
	Notification.Body = FText::Format(DabdabaText::Get(TEXT("Events.StartsIn")), FText::AsNumber(Minutes));
	if (UDabdabaPhoneComponent* Phone = UDabdabaPhoneComponent::Get(World ? World->GetFirstPlayerController() : nullptr))
	{
		Phone->AddLocalNotification(Notification, FString());
	}
}
