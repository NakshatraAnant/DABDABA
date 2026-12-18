// Copyright [Working title]. All rights reserved.

#include "Social/BharatReplayClipSubsystem.h"

#include "Async/Async.h"
#include "Backend/BharatServerBackendSubsystem.h"
#include "Character/BharatCharacter.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "Law/BharatWantedComponent.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Net/BharatPlayerState.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Social/BharatSocialTypes.h"

void FBharatClipBuffer::Add(FBharatClipFrame&& Frame)
{
	const double Oldest = Frame.TimeSeconds - WindowSeconds;
	Frames.Add(MoveTemp(Frame));
	int32 Expired = 0;
	while (Expired < Frames.Num() && Frames[Expired].TimeSeconds < Oldest)
	{
		++Expired;
	}
	if (Expired > 0)
	{
		Frames.RemoveAt(0, Expired, EAllowShrinking::No);
	}
}

TArray<FBharatClipFrame> FBharatClipBuffer::Extract(double NowSeconds, const FString& ReporterId, const FString& TargetId, double RadiusCm) const
{
	TArray<FBharatClipFrame> Out;
	for (const FBharatClipFrame& Frame : Frames)
	{
		if (Frame.TimeSeconds < NowSeconds - WindowSeconds)
		{
			continue;
		}
		const FBharatClipSample* Reporter = Frame.Players.Find(ReporterId);
		const FBharatClipSample* Target = Frame.Players.Find(TargetId);
		if (!Reporter && !Target)
		{
			continue;
		}
		FBharatClipFrame Kept;
		Kept.TimeSeconds = Frame.TimeSeconds;
		for (const TPair<FString, FBharatClipSample>& Pair : Frame.Players)
		{
			const bool bNear = (Reporter && FVector::DistSquared(Pair.Value.Location, Reporter->Location) <= FMath::Square(RadiusCm))
				|| (Target && FVector::DistSquared(Pair.Value.Location, Target->Location) <= FMath::Square(RadiusCm));
			if (bNear)
			{
				Kept.Players.Add(Pair.Key, Pair.Value);
			}
		}
		Out.Add(MoveTemp(Kept));
	}
	return Out;
}

bool UBharatReplayClipSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && World->GetNetMode() != NM_Client && Super::ShouldCreateSubsystem(Outer);
}

void UBharatReplayClipSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	StorageDir = FPlatformMisc::GetEnvironmentVariable(TEXT("BHARAT_CLIP_STORAGE_DIR"));
	if (StorageDir.IsEmpty())
	{
		StorageDir = FPaths::ProjectSavedDir() / TEXT("ReportClips");
	}
}

TStatId UBharatReplayClipSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UBharatReplayClipSubsystem, STATGROUP_Tickables);
}

void UBharatReplayClipSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	// A listen server or standalone test session changes net mode after creation, so this is checked live.
	if (GetWorld()->GetNetMode() == NM_Client)
	{
		return;
	}
	SampleAccumulator += DeltaTime;
	if (SampleAccumulator >= SampleInterval)
	{
		SampleAccumulator = 0.f;
		Sample();
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now >= NextCleanupAt)
	{
		NextCleanupAt = Now + 3600.0;
		Async(EAsyncExecution::ThreadPool, [Directory = StorageDir]() { DeleteExpiredClips(Directory, FDateTime::UtcNow()); });
	}
	for (auto It = OpenClips.CreateIterator(); It; ++It)
	{
		if (Now - It.Value().CapturedAt > UnattachedClipSeconds)
		{
			It.RemoveCurrent();
		}
	}
}

void UBharatReplayClipSubsystem::Sample()
{
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	if (!GameState)
	{
		return;
	}
	FBharatClipFrame Frame;
	Frame.TimeSeconds = GetWorld()->GetTimeSeconds();
	for (const APlayerState* Player : GameState->PlayerArray)
	{
		const ABharatPlayerState* BharatPlayer = Cast<ABharatPlayerState>(Player);
		const APawn* Pawn = BharatPlayer ? BharatPlayer->GetPawn() : nullptr;
		if (!Pawn || BharatPlayer->GetNakamaUserId().IsEmpty())
		{
			continue;
		}
		FBharatClipSample Sample;
		Sample.Location = Pawn->GetActorLocation();
		Sample.Yaw = Pawn->GetActorRotation().Yaw;
		Sample.SpeedKmh = Pawn->GetVelocity().Size() * 0.036f;
		const ABharatCharacter* Character = Cast<ABharatCharacter>(Pawn);
		Sample.bInVehicle = !Character || Character->GetCurrentVehicle() != nullptr;
		Sample.bDowned = Character && Character->IsDowned();
		if (const UBharatWantedComponent* Wanted = UBharatWantedComponent::Get(Pawn))
		{
			Sample.FirLevel = static_cast<uint8>(FMath::Clamp(Wanted->GetFirLevel(), 0, 255));
		}
		Frame.Players.Add(BharatPlayer->GetNakamaUserId(), Sample);
	}
	Buffer.Add(MoveTemp(Frame));
}

FString UBharatReplayClipSubsystem::CaptureClip(const FString& ReporterId, const FString& TargetId)
{
	FOpenClip Clip;
	Clip.CapturedAt = GetWorld()->GetTimeSeconds();
	Clip.Frames = Buffer.Extract(Clip.CapturedAt, ReporterId, TargetId, ContextRadiusCm);
	if (Clip.Frames.Num() == 0)
	{
		return FString();
	}
	Clip.ReporterId = ReporterId;
	Clip.TargetId = TargetId;
	const FString ClipId = FString::Printf(TEXT("clip_%s"), *FGuid::NewGuid().ToString(EGuidFormats::Digits).ToLower());
	OpenClips.Add(ClipId, MoveTemp(Clip));
	return ClipId;
}

FString UBharatReplayClipSubsystem::ToJson(const TArray<FBharatClipFrame>& Frames, const FString& ReporterId, const FString& TargetId, const TArray<FString>& ChatLog)
{
	FString Text;
	const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Text);
	Writer->WriteObjectStart();
	Writer->WriteValue(TEXT("version"), 1);
	Writer->WriteValue(TEXT("recorded_utc"), FDateTime::UtcNow().ToIso8601());
	Writer->WriteValue(TEXT("reporter_user_id"), ReporterId);
	Writer->WriteValue(TEXT("target_user_id"), TargetId);
	Writer->WriteArrayStart(TEXT("frames"));
	const double Start = Frames.Num() > 0 ? Frames[0].TimeSeconds : 0.0;
	for (const FBharatClipFrame& Frame : Frames)
	{
		Writer->WriteObjectStart();
		Writer->WriteValue(TEXT("t"), FMath::RoundToDouble((Frame.TimeSeconds - Start) * 100.0) / 100.0);
		Writer->WriteArrayStart(TEXT("players"));
		for (const TPair<FString, FBharatClipSample>& Pair : Frame.Players)
		{
			Writer->WriteObjectStart();
			Writer->WriteValue(TEXT("user_id"), Pair.Key);
			Writer->WriteValue(TEXT("x"), FMath::RoundToDouble(Pair.Value.Location.X));
			Writer->WriteValue(TEXT("y"), FMath::RoundToDouble(Pair.Value.Location.Y));
			Writer->WriteValue(TEXT("z"), FMath::RoundToDouble(Pair.Value.Location.Z));
			Writer->WriteValue(TEXT("yaw"), FMath::RoundToInt(Pair.Value.Yaw));
			Writer->WriteValue(TEXT("kmh"), FMath::RoundToInt(Pair.Value.SpeedKmh));
			Writer->WriteValue(TEXT("vehicle"), Pair.Value.bInVehicle);
			Writer->WriteValue(TEXT("downed"), Pair.Value.bDowned);
			Writer->WriteValue(TEXT("fir"), static_cast<int32>(Pair.Value.FirLevel));
			Writer->WriteObjectEnd();
		}
		Writer->WriteArrayEnd();
		Writer->WriteObjectEnd();
	}
	Writer->WriteArrayEnd();
	// The positions and actions come from this server. The chat lines were sent by the reporter's phone and may be edited.
	Writer->WriteValue(TEXT("chat_log_source"), TEXT("reporter_client"));
	Writer->WriteArrayStart(TEXT("chat_log"));
	for (const FString& Line : ChatLog)
	{
		Writer->WriteValue(Line);
	}
	Writer->WriteArrayEnd();
	Writer->WriteObjectEnd();
	Writer->Close();
	return Text;
}

void UBharatReplayClipSubsystem::WriteAndAttach(const FString& ClipId, const FString& ReportId, const TArray<FString>& ChatLog)
{
	FOpenClip Clip;
	if (!OpenClips.RemoveAndCopyValue(ClipId, Clip))
	{
		return;
	}
	const FString Path = StorageDir / (ClipId + TEXT(".json"));
	TWeakObjectPtr<UBharatReplayClipSubsystem> WeakThis(this);
	Async(EAsyncExecution::ThreadPool, [WeakThis, Clip = MoveTemp(Clip), ClipId, ReportId, ChatLog, Path]()
	{
		const bool bSaved = FFileHelper::SaveStringToFile(ToJson(Clip.Frames, Clip.ReporterId, Clip.TargetId, ChatLog), *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		AsyncTask(ENamedThreads::GameThread, [WeakThis, bSaved, ClipId, ReportId, ChatLog, Path]()
		{
			const UBharatReplayClipSubsystem* Self = WeakThis.Get();
			if (!bSaved)
			{
				UE_LOG(LogBharatSocial, Error, TEXT("Could not write report clip %s"), *Path);
				return;
			}
			const UGameInstance* GameInstance = Self && Self->GetWorld() ? Self->GetWorld()->GetGameInstance() : nullptr;
			UBharatServerBackendSubsystem* Backend = GameInstance ? GameInstance->GetSubsystem<UBharatServerBackendSubsystem>() : nullptr;
			if (!Backend)
			{
				return;
			}
			TArray<TSharedPtr<FJsonValue>> Log;
			for (const FString& Line : ChatLog)
			{
				Log.Add(MakeShared<FJsonValueString>(Line));
			}
			const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
			Payload->SetStringField(TEXT("report_id"), ReportId);
			// A file name, not a full path: the moderator tool resolves it inside the clip store.
			Payload->SetStringField(TEXT("clip_uri"), FString::Printf(TEXT("clips/%s.json"), *ClipId));
			Payload->SetArrayField(TEXT("chat_log"), Log);
			Backend->CallServerRpc(TEXT("srv_report_clip"), Payload, FBharatRpcComplete::CreateLambda([ReportId](const FBharatRpcResult& Result)
			{
				UE_CLOG(!Result.bOk, LogBharatSocial, Warning, TEXT("srv_report_clip failed for report %s: %s"), *ReportId, *Result.Reason);
			}));
		});
	});
}

int32 UBharatReplayClipSubsystem::DeleteExpiredClips(const FString& Directory, const FDateTime& NowUtc)
{
	TArray<FString> Files;
	IFileManager& FileManager = IFileManager::Get();
	// Only this system's own files (clip_*.json) are ever removed.
	FileManager.FindFiles(Files, *(Directory / TEXT("clip_*.json")), true, false);
	int32 Deleted = 0;
	for (const FString& File : Files)
	{
		const FString Path = Directory / File;
		if (NowUtc - FileManager.GetTimeStamp(*Path) > FTimespan::FromDays(RetentionDays))
		{
			Deleted += FileManager.Delete(*Path) ? 1 : 0;
		}
	}
	UE_CLOG(Deleted > 0, LogBharatSocial, Log, TEXT("Deleted %d report clips older than %d days"), Deleted, RetentionDays);
	return Deleted;
}
