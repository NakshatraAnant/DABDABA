// Copyright [Working title]. All rights reserved.

#include "Social/BharatSafetySubsystem.h"

#include "Backend/BharatBackendJson.h"
#include "Backend/BharatBackendSubsystem.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/GameInstance.h"
#include "Kismet/GameplayStatics.h"
#include "Social/BharatChatSubsystem.h"
#include "Social/BharatSocialComponent.h"
#include "Social/BharatSocialTypes.h"

namespace
{
	const TCHAR* SafetySlot = TEXT("BharatSafety");
	constexpr int32 ReportChatLines = 30;

	TSharedRef<FJsonObject> TargetPayload(const FString& UserId)
	{
		const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
		Payload->SetStringField(TEXT("target_user_id"), UserId);
		return Payload;
	}
}

bool UBharatSafetySubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return !IsRunningDedicatedServer() && Super::ShouldCreateSubsystem(Outer);
}

void UBharatSafetySubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (const UBharatSafetySave* Saved = Cast<UBharatSafetySave>(UGameplayStatics::LoadGameFromSlot(SafetySlot, 0)))
	{
		MutedText = Saved->MutedText;
		MutedVoice = Saved->MutedVoice;
	}
	if (UBharatBackendSubsystem* Backend = Collection.InitializeDependency<UBharatBackendSubsystem>())
	{
		Backend->OnSessionChanged.AddUniqueDynamic(this, &UBharatSafetySubsystem::HandleSession);
	}
}

void UBharatSafetySubsystem::HandleSession(bool bSignedIn)
{
	Blocked.Reset();
	ModQueue.Reset();
	if (!bSignedIn)
	{
		return;
	}
	GetGameInstance()->GetSubsystem<UBharatBackendSubsystem>()->CallRpc(TEXT("block_list"), MakeShared<FJsonObject>(), FBharatRpcComplete::CreateWeakLambda(this, [this](const FBharatRpcResult& Result)
	{
		TArray<FString> Ids;
		if (Result.bOk && Result.Payload.IsValid() && Result.Payload->TryGetStringArrayField(TEXT("blocked"), Ids))
		{
			Blocked = TSet<FString>(Ids);
			OnListsChanged.Broadcast();
		}
	}));
}

void UBharatSafetySubsystem::Persist() const
{
	UBharatSafetySave* Data = Cast<UBharatSafetySave>(UGameplayStatics::CreateSaveGameObject(UBharatSafetySave::StaticClass()));
	Data->MutedText = MutedText;
	Data->MutedVoice = MutedVoice;
	UGameplayStatics::SaveGameToSlot(Data, SafetySlot, 0);
}

void UBharatSafetySubsystem::SetTextMuted(const FString& UserId, bool bMuted)
{
	if (!UserId.IsEmpty())
	{
		bMuted ? (void)MutedText.Add(UserId) : (void)MutedText.Remove(UserId);
		Persist();
		OnListsChanged.Broadcast();
	}
}

void UBharatSafetySubsystem::SetVoiceMuted(const FString& UserId, bool bMuted)
{
	if (!UserId.IsEmpty())
	{
		bMuted ? (void)MutedVoice.Add(UserId) : (void)MutedVoice.Remove(UserId);
		Persist();
		OnListsChanged.Broadcast();
	}
}

void UBharatSafetySubsystem::SetBlocked(const FString& UserId, bool bBlocked)
{
	UBharatBackendSubsystem* Backend = GetGameInstance()->GetSubsystem<UBharatBackendSubsystem>();
	if (UserId.IsEmpty() || !Backend)
	{
		return;
	}
	// Hide at once: someone who blocks a player should not wait for the network. Undone if Nakama refuses.
	bBlocked ? (void)Blocked.Add(UserId) : (void)Blocked.Remove(UserId);
	OnListsChanged.Broadcast();
	Backend->CallRpc(bBlocked ? TEXT("block_player") : TEXT("unblock_player"), TargetPayload(UserId), FBharatRpcComplete::CreateWeakLambda(this, [this, UserId, bBlocked](const FBharatRpcResult& Result)
	{
		if (!Result.bOk)
		{
			bBlocked ? (void)Blocked.Remove(UserId) : (void)Blocked.Add(UserId);
			OnListsChanged.Broadcast();
		}
		OnActionDone.Broadcast(bBlocked ? TEXT("block") : TEXT("unblock"), Result.bOk, Result.Reason);
	}));
}

TArray<FName> UBharatSafetySubsystem::GetReportReasons()
{
	return {TEXT("harassment"), TEXT("hate_speech"), TEXT("cheating"), TEXT("random_killing"), TEXT("vehicle_ramming"), TEXT("griefing"),
		TEXT("impersonation"), TEXT("real_money_trading"), TEXT("underage"), TEXT("inappropriate_name"), TEXT("other")};
}

TArray<FName> UBharatSafetySubsystem::GetModActions()
{
	return {TEXT("warn"), TEXT("mute"), TEXT("unmute"), TEXT("kick"), TEXT("temp_ban"), TEXT("perm_ban"), TEXT("unban"), TEXT("shadow_mute"),
		TEXT("unshadow_mute"), TEXT("strike"), TEXT("dismiss")};
}

void UBharatSafetySubsystem::ReportPlayer(const FString& TargetUserId, FName Reason, const FString& Details)
{
	if (TargetUserId.IsEmpty() || !GetReportReasons().Contains(Reason))
	{
		OnActionDone.Broadcast(TEXT("report"), false, TEXT("bad_payload"));
		return;
	}
	const UBharatChatSubsystem* Chat = GetGameInstance()->GetSubsystem<UBharatChatSubsystem>();
	const TArray<FString> ChatLog = Chat ? Chat->BuildReportExcerpt(TargetUserId, ReportChatLines) : TArray<FString>();
	UBharatSocialComponent* Social = UBharatSocialComponent::GetLocal(GetGameInstance());
	if (!Social)
	{
		SendReport(TargetUserId, Reason, Details, FString(), ChatLog);
		return;
	}
	// The report is filed even when the server has no clip.
	Social->CaptureClip(TargetUserId, FBharatClipReady::CreateWeakLambda(this, [this, TargetUserId, Reason, Details, ChatLog](const FString& ClipId, const FString&)
	{
		SendReport(TargetUserId, Reason, Details, ClipId, ChatLog);
	}));
}

void UBharatSafetySubsystem::SendReport(const FString& TargetUserId, FName Reason, const FString& Details, const FString& ClipId, const TArray<FString>& ChatLog)
{
	UBharatBackendSubsystem* Backend = GetGameInstance()->GetSubsystem<UBharatBackendSubsystem>();
	const TSharedRef<FJsonObject> Payload = TargetPayload(TargetUserId);
	Payload->SetStringField(TEXT("reason"), Reason.ToString());
	Payload->SetStringField(TEXT("details"), Details.Left(1000));
	Payload->SetStringField(TEXT("chat_excerpt"), FString::Join(ChatLog, TEXT("\n")).Right(4000));
	if (!ClipId.IsEmpty())
	{
		Payload->SetStringField(TEXT("clip_id"), ClipId);
	}
	Backend->CallRpc(TEXT("report_player"), Payload, FBharatRpcComplete::CreateWeakLambda(this, [this, ClipId, ChatLog](const FBharatRpcResult& Result)
	{
		if (Result.bOk && Result.Payload.IsValid() && !ClipId.IsEmpty())
		{
			if (UBharatSocialComponent* Social = UBharatSocialComponent::GetLocal(GetGameInstance()))
			{
				Social->AttachClip(BharatBackendJson::GetString(*Result.Payload, TEXT("report_id")), ClipId, ChatLog);
			}
		}
		OnActionDone.Broadcast(TEXT("report"), Result.bOk, Result.Reason);
	}));
}

bool UBharatSafetySubsystem::ParseModQueue(const FJsonObject& Payload, TArray<FBharatModReport>& Out)
{
	Out.Reset();
	const TArray<TSharedPtr<FJsonValue>>* Reports = nullptr;
	if (!Payload.TryGetArrayField(TEXT("reports"), Reports))
	{
		return false;
	}
	for (const TSharedPtr<FJsonValue>& Value : *Reports)
	{
		const TSharedPtr<FJsonObject>* Item = nullptr;
		if (!Value.IsValid() || !Value->TryGetObject(Item))
		{
			continue;
		}
		FBharatModReport& Report = Out.AddDefaulted_GetRef();
		Report.Id = BharatBackendJson::GetString(**Item, TEXT("id"));
		Report.ReporterUserId = BharatBackendJson::GetString(**Item, TEXT("reporter_user_id"));
		Report.TargetUserId = BharatBackendJson::GetString(**Item, TEXT("target_user_id"));
		Report.Reason = BharatBackendJson::GetString(**Item, TEXT("reason"));
		Report.Details = BharatBackendJson::GetString(**Item, TEXT("details"));
		Report.ClipUri = BharatBackendJson::GetString(**Item, TEXT("clip_uri"));
		Report.ChatExcerpt = BharatBackendJson::GetString(**Item, TEXT("chat_excerpt"));
		Report.CreatedUnix = BharatBackendJson::GetInt64(**Item, TEXT("created_ms")) / 1000;
		Report.TargetStrikes = static_cast<int32>(BharatBackendJson::GetInt64(**Item, TEXT("target_strikes")));
		Report.ReportsAgainstTarget = static_cast<int32>(BharatBackendJson::GetInt64(**Item, TEXT("reports_against_target")));
		Report.bAppSuspicious = BharatBackendJson::GetBool(**Item, TEXT("target_app_suspicious"));
	}
	return true;
}

void UBharatSafetySubsystem::RefreshModQueue()
{
	const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetStringField(TEXT("status"), TEXT("open"));
	Payload->SetNumberField(TEXT("limit"), 50);
	GetGameInstance()->GetSubsystem<UBharatBackendSubsystem>()->CallRpc(TEXT("mod_queue"), Payload, FBharatRpcComplete::CreateWeakLambda(this, [this](const FBharatRpcResult& Result)
	{
		if (Result.bOk && Result.Payload.IsValid())
		{
			ParseModQueue(*Result.Payload, ModQueue);
		}
		OnActionDone.Broadcast(TEXT("mod_queue"), Result.bOk, Result.Reason);
	}));
}

void UBharatSafetySubsystem::ModAction(const FString& ReportId, const FString& TargetUserId, FName Action, const FString& Reason)
{
	if (!GetModActions().Contains(Action) || Reason.TrimStartAndEnd().IsEmpty())
	{
		OnActionDone.Broadcast(TEXT("mod_action"), false, TEXT("bad_payload"));
		return;
	}
	const TSharedRef<FJsonObject> Payload = TargetPayload(TargetUserId);
	Payload->SetStringField(TEXT("action"), Action.ToString());
	Payload->SetStringField(TEXT("reason"), Reason.Left(500));
	if (!ReportId.IsEmpty())
	{
		Payload->SetStringField(TEXT("report_id"), ReportId);
	}
	GetGameInstance()->GetSubsystem<UBharatBackendSubsystem>()->CallRpc(TEXT("mod_action"), Payload, FBharatRpcComplete::CreateWeakLambda(this, [this](const FBharatRpcResult& Result)
	{
		OnActionDone.Broadcast(TEXT("mod_action"), Result.bOk, Result.Reason);
		if (Result.bOk)
		{
			RefreshModQueue();
		}
	}));
}
