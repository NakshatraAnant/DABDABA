// Copyright [Working title]. All rights reserved.

#include "Phone/BharatInboxSubsystem.h"

#include "Backend/BharatBackendJson.h"
#include "Backend/BharatBackendSubsystem.h"
#include "Core/BharatSettings.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GenericPlatform/GenericPlatformHttp.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "LiveOps/BharatLiveOpsSubsystem.h"
#include "Phone/BharatPhoneComponent.h"
#include "UI/BharatText.h"

bool UBharatInboxSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return !IsRunningDedicatedServer() && Super::ShouldCreateSubsystem(Outer);
}

void UBharatInboxSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Collection.InitializeDependency<UBharatBackendSubsystem>();
	if (UBharatLiveOpsSubsystem* LiveOps = Collection.InitializeDependency<UBharatLiveOpsSubsystem>())
	{
		LiveOps->OnEventSoon.AddUniqueDynamic(this, &UBharatInboxSubsystem::HandleEventSoon);
	}
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UBharatInboxSubsystem::Tick), PollSeconds);
}

void UBharatInboxSubsystem::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
	Super::Deinitialize();
}

bool UBharatInboxSubsystem::Tick(float)
{
	CheckNow();
	return true;
}

void UBharatInboxSubsystem::CheckNow()
{
	const UBharatBackendSubsystem* Backend = GetGameInstance()->GetSubsystem<UBharatBackendSubsystem>();
	const UWorld* World = GetGameInstance()->GetWorld();
	// Wait for a phone to deliver to; persistent notifications keep until then.
	if (bRequestInFlight || !Backend || !Backend->IsSignedIn() || !UBharatPhoneComponent::Get(World ? World->GetFirstPlayerController() : nullptr))
	{
		return;
	}
	bRequestInFlight = true;
	const TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = FHttpModule::Get().CreateRequest();
	Request->SetVerb(TEXT("GET"));
	Request->SetURL(UBharatSettings::Get()->ResolveNakamaUrl() / TEXT("v2/notification?limit=50"));
	Request->SetHeader(TEXT("Authorization"), TEXT("Bearer ") + Backend->GetSessionToken());
	Request->OnProcessRequestComplete().BindWeakLambda(this, [this](FHttpRequestPtr, FHttpResponsePtr Response, bool bConnected)
	{
		bRequestInFlight = false;
		if (!bConnected || !Response.IsValid() || Response->GetResponseCode() != 200)
		{
			return;
		}
		TArray<FBharatInboxItem> Items;
		FString Cursor;
		if (ParseList(Response->GetContentAsString(), Items, Cursor))
		{
			Deliver(Items);
		}
	});
	Request->ProcessRequest();
}

bool UBharatInboxSubsystem::ParseList(const FString& Json, TArray<FBharatInboxItem>& OutItems, FString& OutCursor)
{
	OutItems.Reset();
	const TSharedPtr<FJsonObject> Root = BharatBackendJson::ParseObject(Json);
	if (!Root.IsValid())
	{
		return false;
	}
	OutCursor = BharatBackendJson::GetString(*Root, TEXT("cacheable_cursor"));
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
		FBharatInboxItem Item;
		Item.Id = BharatBackendJson::GetString(**Object, TEXT("id"));
		Item.Code = static_cast<int32>(BharatBackendJson::GetInt64(**Object, TEXT("code")));
		Item.Subject = BharatBackendJson::GetString(**Object, TEXT("subject"));
		// Nakama sends content as JSON text inside the JSON.
		if (const TSharedPtr<FJsonObject> Content = BharatBackendJson::ParseObject(BharatBackendJson::GetString(**Object, TEXT("content"))))
		{
			Item.SessionId = BharatBackendJson::GetString(*Content, TEXT("session_id"));
			Item.MissionId = BharatBackendJson::GetString(*Content, TEXT("mission_id"));
			Item.Reason = BharatBackendJson::GetString(*Content, TEXT("reason"));
			Item.UntilUnix = BharatBackendJson::GetInt64(*Content, TEXT("until_ms")) / 1000;
		}
		if (!Item.Id.IsEmpty())
		{
			OutItems.Add(MoveTemp(Item));
		}
	}
	return true;
}

FBharatPhoneNotification UBharatInboxSubsystem::ToPhone(const FBharatInboxItem& Item)
{
	FBharatPhoneNotification Out;
	if (Item.Code == CodeHistoryInvite)
	{
		Out.App = BharatPhoneApps::History;
		Out.Title = BharatText::Get(TEXT("History.Invite.Title"));
		Out.Body = BharatText::Get(TEXT("History.Invite.Body"));
		Out.Severity = EBharatNotificationSeverity::Success;
		return Out;
	}
	Out.App = BharatPhoneApps::Messages;
	Out.Severity = Item.Code == CodeWarn ? EBharatNotificationSeverity::Warning : EBharatNotificationSeverity::Urgent;
	const TCHAR* TitleKey = TEXT("Moderation.Notice");
	switch (Item.Code)
	{
	case CodeWarn: TitleKey = TEXT("Moderation.Warned"); break;
	case CodeMute: TitleKey = TEXT("Moderation.Muted"); break;
	case CodeKick: TitleKey = TEXT("Moderation.Kicked"); break;
	case CodeBan: TitleKey = TEXT("Moderation.Banned"); break;
	default: break;
	}
	Out.Title = BharatText::Get(TitleKey);
	Out.Body = Item.UntilUnix > 0
		? FText::Format(BharatText::Get(TEXT("Moderation.ReasonUntil")), FText::FromString(Item.Reason),
			FText::FromString(FDateTime::FromUnixTimestamp(Item.UntilUnix + UBharatLiveOpsSubsystem::IstOffsetSeconds).ToString(TEXT("%d/%m %H:%M"))))
		: FText::FromString(Item.Reason.IsEmpty() ? Item.Subject : Item.Reason);
	return Out;
}

void UBharatInboxSubsystem::Deliver(const TArray<FBharatInboxItem>& Items)
{
	const UWorld* World = GetGameInstance()->GetWorld();
	UBharatPhoneComponent* Phone = UBharatPhoneComponent::Get(World ? World->GetFirstPlayerController() : nullptr);
	if (!Phone)
	{
		return;
	}
	TArray<FString> Handled;
	for (const FBharatInboxItem& Item : Items)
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

void UBharatInboxSubsystem::DeleteHandled(const TArray<FString>& Ids)
{
	const UBharatBackendSubsystem* Backend = GetGameInstance()->GetSubsystem<UBharatBackendSubsystem>();
	FString Query;
	for (const FString& Id : Ids)
	{
		Query += (Query.IsEmpty() ? TEXT("?ids=") : TEXT("&ids=")) + FGenericPlatformHttp::UrlEncode(Id);
	}
	const TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = FHttpModule::Get().CreateRequest();
	Request->SetVerb(TEXT("DELETE"));
	Request->SetURL(UBharatSettings::Get()->ResolveNakamaUrl() / TEXT("v2/notification") + Query);
	Request->SetHeader(TEXT("Authorization"), TEXT("Bearer ") + Backend->GetSessionToken());
	Request->ProcessRequest();
}

void UBharatInboxSubsystem::HandleEventSoon(const FBharatEventOccurrence& Occurrence)
{
	const UWorld* World = GetGameInstance()->GetWorld();
	FBharatPhoneNotification Notification;
	Notification.App = BharatPhoneApps::Chirp;
	Notification.Title = FText::FromString(Occurrence.DisplayName);
	const int64 Minutes = FMath::Max<int64>(1, (Occurrence.StartUnix - FDateTime::UtcNow().ToUnixTimestamp() + 59) / 60);
	Notification.Body = FText::Format(BharatText::Get(TEXT("Events.StartsIn")), FText::AsNumber(Minutes));
	if (UBharatPhoneComponent* Phone = UBharatPhoneComponent::Get(World ? World->GetFirstPlayerController() : nullptr))
	{
		Phone->AddLocalNotification(Notification, FString());
	}
}
