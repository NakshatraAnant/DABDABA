// Copyright DABDABA. All rights reserved.

#include "Law/DabdabaEvidenceSubsystem.h"

#include "Backend/DabdabaBackendJson.h"
#include "Backend/DabdabaServerBackendSubsystem.h"
#include "Dom/JsonObject.h"
#include "Economy/DabdabaEconomyTypes.h"
#include "Engine/GameInstance.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "HAL/IConsoleManager.h"
#include "Jobs/DabdabaJobSubsystem.h"
#include "JsonObjectConverter.h"
#include "Law/DabdabaCctvCamera.h"
#include "Law/DabdabaEvidenceActor.h"
#include "Law/DabdabaGameplayHelpers.h"
#include "Law/DabdabaLawSettings.h"
#include "Law/DabdabaLawSubsystem.h"
#include "Misc/Guid.h"
#include "Net/DabdabaPlayerState.h"
#include "TimerManager.h"

#define LOCTEXT_NAMESPACE "DabdabaEvidence"

namespace
{
	TArray<dabdaba::rules::FEvidenceItem> ToRulesItems(const FDabdabaCase& Case)
	{
		TArray<dabdaba::rules::FEvidenceItem> Items;
		for (const FDabdabaEvidenceRecord& Record : Case.Evidence)
		{
			Items.Add({DabdabaLaw::ToRules(Record.Kind), static_cast<double>(Record.CreatedUnix), TCHAR_TO_UTF8(*Record.SourceId)});
		}
		return Items;
	}
}

bool UDabdabaEvidenceSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UDabdabaEvidenceSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (InWorld.GetNetMode() != NM_Client)
	{
		// Evidence ages in game days; a one-minute sweep is plenty and keeps the server cheap.
		InWorld.GetTimerManager().SetTimer(PurgeTimer, FTimerDelegate::CreateUObject(this, &UDabdabaEvidenceSubsystem::PurgeExpired), 60.f, true, 5.f);
	}
}

void UDabdabaEvidenceSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(PurgeTimer);
	}
	Cases.Reset();
	Warrants.Reset();
	Super::Deinitialize();
}

double UDabdabaEvidenceSubsystem::SecondsPerGameDay() const
{
	return DabdabaEconomy::GetEconomyRules(this).TimeRealSecondsPerGameDay;
}

FString UDabdabaEvidenceSubsystem::OpenCase(APawn* Offender, FName CrimeId, const FVector& Location, AActor* Victim)
{
	const FString SuspectId = DabdabaGameplay::GetCharacterId(Offender);
	UWorld* World = GetWorld();
	if (SuspectId.IsEmpty() || !World)
	{
		return FString();
	}
	const FDabdabaLawRulesRow& Rules = DabdabaLaw::GetLawRules(this);
	const int64 Now = DabdabaGameplay::NowUnix(this);

	FDabdabaCase Case;
	Case.CaseId = FString::Printf(TEXT("case_%d_%s"), NextId++, *FGuid::NewGuid().ToString(EGuidFormats::Short));
	Case.SuspectCharacterId = SuspectId;
	if (const ADabdabaPlayerState* PlayerState = DabdabaGameplay::GetDabdabaPlayerState(Offender))
	{
		Case.SuspectPublicName = PlayerState->GetPublicName();
	}
	Case.CrimeId = CrimeId;
	Case.Location = Location;
	Case.CreatedUnix = Now;
	Cases.Add(Case.CaseId, Case);
	const FString CaseId = Case.CaseId;

	// CCTV: every working camera that sees the offender records a 20 s clip (metadata only; no video leaves the server).
	const FVector OffenderEyes = DabdabaGameplay::EyeLocation(Offender);
	for (const TWeakObjectPtr<ADabdabaCctvCamera>& Camera : Cameras)
	{
		if (Camera.IsValid() && Camera->CanSee(OffenderEyes, Offender))
		{
			FDabdabaEvidenceRecord Clip;
			Clip.Kind = EDabdabaEvidenceKind::CctvClip;
			Clip.SourceId = Camera->GetCameraId();
			Clip.CreatedUnix = Now;
			Clip.ClipEndUnix = Now + FMath::RoundToInt64(Rules.EvidenceCctvClipSeconds);
			Clip.Location = Location;
			AddEvidence(CaseId, Clip);
		}
	}

	// Witnesses: networked NPCs in the radius who can see it may report; players nearby may file a statement later.
	const float RadiusCm = Rules.EvidenceWitnessNpcRadiusM * 100.f;
	TArray<FOverlapResult> Overlaps;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(DabdabaWitnesses), false, Offender);
	World->OverlapMultiByObjectType(Overlaps, Location, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(RadiusCm), Params);
	const UDabdabaLawSubsystem* Law = World->GetSubsystem<UDabdabaLawSubsystem>();
	const TArray<APawn*> Police = Law ? Law->GetAllPolicePawns() : TArray<APawn*>();
	TSet<APawn*> Seen;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		APawn* Witness = Cast<APawn>(Overlap.GetActor());
		if (!Witness || Witness == Offender || Witness == Victim || Seen.Contains(Witness))
		{
			continue;
		}
		Seen.Add(Witness);
		const FVector WitnessEyes = DabdabaGameplay::EyeLocation(Witness);
		if (!DabdabaGameplay::HasLineOfSight(World, WitnessEyes, OffenderEyes, Witness, Offender))
		{
			continue;
		}
		if (DabdabaGameplay::IsPlayerPawn(Witness))
		{
			const FString WitnessId = DabdabaGameplay::GetCharacterId(Witness);
			if (!WitnessId.IsEmpty())
			{
				Cases[CaseId].PotentialWitnessIds.AddUnique(WitnessId);
			}
			continue;
		}
		if (Police.Contains(Witness))
		{
			continue; // police seeing it raise no "witness" point: they are already chasing
		}
		if (dabdaba::rules::DoesWitnessReport(FMath::FRand(), Rules.EvidenceWitnessNpcReportChancePercent))
		{
			FDabdabaEvidenceRecord Statement;
			Statement.Kind = EDabdabaEvidenceKind::NpcWitness;
			Statement.SourceId = Witness->GetName();
			Statement.CreatedUnix = Now;
			Statement.Location = Location;
			AddEvidence(CaseId, Statement);
		}
	}
	UE_LOG(LogDabdabaLaw, Log, TEXT("Case %s opened for %s (%s): %d evidence"), *CaseId, *SuspectId, *CrimeId.ToString(), Cases[CaseId].Evidence.Num());
	return CaseId;
}

void UDabdabaEvidenceSubsystem::AddEvidence(const FString& CaseId, const FDabdabaEvidenceRecord& Record)
{
	FDabdabaCase* Case = Cases.Find(CaseId);
	if (!Case || Case->bClosed)
	{
		return;
	}
	Case->Evidence.Add(Record);
	OnEvidenceAdded.Broadcast(CaseId, Record);
}

void UDabdabaEvidenceSubsystem::RecordCasing(APawn* Shooter, FName WeaponRowId, const FVector& Location)
{
	UWorld* World = GetWorld();
	const FString ShooterId = DabdabaGameplay::GetCharacterId(Shooter);
	if (!World || ShooterId.IsEmpty())
	{
		return;
	}
	const UDabdabaLawSettings* Settings = GetDefault<UDabdabaLawSettings>();
	UClass* CasingClass = Settings->CasingClass.IsNull() ? ADabdabaEvidenceActor::StaticClass() : Settings->CasingClass.LoadSynchronous();
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (ADabdabaEvidenceActor* Casing = World->SpawnActor<ADabdabaEvidenceActor>(CasingClass ? CasingClass : ADabdabaEvidenceActor::StaticClass(), Location, FRotator::ZeroRotator, SpawnParams))
	{
		const FDabdabaLawRulesRow& Rules = DabdabaLaw::GetLawRules(this);
		Casing->InitCasing(ShooterId, WeaponRowId, DabdabaGameplay::NowUnix(this), static_cast<float>(Rules.EvidenceCasingRetentionGameDays * SecondsPerGameDay()));
	}
}

void UDabdabaEvidenceSubsystem::RecordFingerprint(APawn* Toucher, AActor* Vehicle)
{
	const FString Id = DabdabaGameplay::GetCharacterId(Toucher);
	if (Id.IsEmpty() || !Vehicle)
	{
		return;
	}
	TArray<FFingerprint>& Prints = Fingerprints.FindOrAdd(Vehicle);
	Prints.RemoveAll([&Id](const FFingerprint& Print) { return Print.CharacterId == Id; });
	Prints.Add({Id, DabdabaGameplay::NowUnix(this)});
}

FDabdabaCase* UDabdabaEvidenceSubsystem::FindLatestOpenCase(const FString& SuspectCharacterId)
{
	FDabdabaCase* Latest = nullptr;
	for (TPair<FString, FDabdabaCase>& Pair : Cases)
	{
		FDabdabaCase& Case = Pair.Value;
		if (!Case.bClosed && Case.SuspectCharacterId == SuspectCharacterId && (!Latest || Case.CreatedUnix > Latest->CreatedUnix))
		{
			Latest = &Case;
		}
	}
	return Latest;
}

bool UDabdabaEvidenceSubsystem::CollectEvidenceActor(APawn* Officer, ADabdabaEvidenceActor* Item)
{
	if (!IsValid(Item) || !IsValid(Officer))
	{
		return false;
	}
	bool bAdded = false;
	if (FDabdabaCase* Case = FindLatestOpenCase(Item->GetShooterCharacterId()))
	{
		FDabdabaEvidenceRecord Record;
		Record.Kind = EDabdabaEvidenceKind::CasingMatch;
		Record.SourceId = Item->GetName();
		Record.CreatedUnix = Item->GetCreatedUnix();
		Record.Location = Item->GetActorLocation();
		AddEvidence(Case->CaseId, Record);
		bAdded = true;
	}
	// Logging evidence is police work even when no case matches yet (it may be a stray from a range).
	// Nakama pays each ref once, ever; actor names repeat between sessions, so the time makes the ref unique.
	PoliceBonus(Officer, TEXT("evidence_logged"), FString::Printf(TEXT("casing:%s:%lld"), *Item->GetName(), Item->GetCreatedUnix()));
	Item->Destroy();
	return bAdded;
}

int32 UDabdabaEvidenceSubsystem::DustVehicle(APawn* Officer, AActor* Vehicle)
{
	TArray<FFingerprint>* Prints = Fingerprints.Find(Vehicle);
	if (!Prints || !IsValid(Officer))
	{
		return 0;
	}
	const dabdaba::rules::FEvidenceRetention Retention = DabdabaLaw::BuildEvidenceRetention(DabdabaLaw::GetLawRules(this), SecondsPerGameDay());
	const int64 Now = DabdabaGameplay::NowUnix(this);
	int32 Matched = 0;
	for (const FFingerprint& Print : *Prints)
	{
		if (Now - Print.Unix >= Retention.SecondsFor(dabdaba::rules::EEvidenceKind::Fingerprint))
		{
			continue;
		}
		if (FDabdabaCase* Case = FindLatestOpenCase(Print.CharacterId))
		{
			FDabdabaEvidenceRecord Record;
			Record.Kind = EDabdabaEvidenceKind::Fingerprint;
			Record.SourceId = Vehicle->GetName();
			Record.CreatedUnix = Print.Unix;
			Record.Location = Vehicle->GetActorLocation();
			AddEvidence(Case->CaseId, Record);
			++Matched;
		}
	}
	if (Matched > 0)
	{
		PoliceBonus(Officer, TEXT("evidence_logged"), FString::Printf(TEXT("prints:%s:%lld"), *Vehicle->GetName(), Now));
		// Lifted prints are used up, so the same car cannot be dusted again for another bonus.
		Fingerprints.Remove(Vehicle);
	}
	return Matched;
}

bool UDabdabaEvidenceSubsystem::AddPlayerReport(APawn* Reporter, APawn* Suspect)
{
	const FString ReporterId = DabdabaGameplay::GetCharacterId(Reporter);
	const FString SuspectId = DabdabaGameplay::GetCharacterId(Suspect);
	if (ReporterId.IsEmpty() || SuspectId.IsEmpty())
	{
		return false;
	}
	for (TPair<FString, FDabdabaCase>& Pair : Cases)
	{
		FDabdabaCase& Case = Pair.Value;
		if (!Case.bClosed && Case.SuspectCharacterId == SuspectId && Case.PotentialWitnessIds.Contains(ReporterId))
		{
			FDabdabaEvidenceRecord Record;
			Record.Kind = EDabdabaEvidenceKind::PlayerReport;
			Record.SourceId = ReporterId;
			Record.CreatedUnix = DabdabaGameplay::NowUnix(this);
			Record.Location = Case.Location;
			AddEvidence(Case.CaseId, Record);
			return true;
		}
	}
	return false;
}

int32 UDabdabaEvidenceSubsystem::GetCasePoints(const FString& CaseId) const
{
	const FDabdabaCase* Case = Cases.Find(CaseId);
	if (!Case)
	{
		return 0;
	}
	const FDabdabaLawRulesRow& Rules = DabdabaLaw::GetLawRules(this);
	const TArray<dabdaba::rules::FEvidenceItem> Items = ToRulesItems(*Case);
	return dabdaba::rules::CaseEvidencePoints(std::vector<dabdaba::rules::FEvidenceItem>(Items.GetData(), Items.GetData() + Items.Num()),
		static_cast<double>(DabdabaGameplay::NowUnix(this)), DabdabaLaw::BuildEvidencePoints(Rules), DabdabaLaw::BuildEvidenceRetention(Rules, SecondsPerGameDay()));
}

bool UDabdabaEvidenceSubsystem::RequestWarrant(APawn* Officer, const FString& CaseId, FText& OutReason)
{
	FDabdabaCase* Case = Cases.Find(CaseId);
	if (!Case || Case->bClosed)
	{
		OutReason = LOCTEXT("NoCase", "No open case with that number.");
		return false;
	}
	if (!Case->WarrantId.IsEmpty())
	{
		OutReason = LOCTEXT("HasWarrant", "This case already has a warrant.");
		return false;
	}
	const FDabdabaLawRulesRow& Rules = DabdabaLaw::GetLawRules(this);
	const int32 Points = GetCasePoints(CaseId);
	if (!dabdaba::rules::IsWarrantGranted(Points, Rules.EvidenceWarrantMinEvidencePoints))
	{
		OutReason = FText::Format(LOCTEXT("NotEnough", "The judge needs {0} evidence points; this case has {1}."), Rules.EvidenceWarrantMinEvidencePoints, Points);
		return false;
	}
	const int64 Now = DabdabaGameplay::NowUnix(this);
	FDabdabaWarrant Warrant;
	Warrant.WarrantId = FString::Printf(TEXT("warrant_%s"), *FGuid::NewGuid().ToString(EGuidFormats::Short));
	Warrant.CaseId = CaseId;
	Warrant.SuspectCharacterId = Case->SuspectCharacterId;
	Warrant.IssuedUnix = Now;
	Warrant.ExpiresUnix = Now + FMath::RoundToInt64(FDabdabaTuning::Get(this, TEXT("law.warrant_valid_game_days")) * SecondsPerGameDay());
	Case->WarrantId = Warrant.WarrantId;
	Warrants.Add(Warrant);
	OnWarrantIssued.Broadcast(Warrant);
	OutReason = FText::Format(LOCTEXT("Granted", "Warrant granted against {0}."), Case->SuspectPublicName);
	UE_LOG(LogDabdabaLaw, Log, TEXT("Warrant %s for case %s (%d points) requested by %s"), *Warrant.WarrantId, *CaseId, Points, *GetNameSafe(Officer));
	return true;
}

bool UDabdabaEvidenceSubsystem::FindWarrant(const FString& SuspectCharacterId, FDabdabaWarrant& OutWarrant) const
{
	const int64 Now = DabdabaGameplay::NowUnix(this);
	for (const FDabdabaWarrant& Warrant : Warrants)
	{
		if (Warrant.SuspectCharacterId == SuspectCharacterId && Warrant.ExpiresUnix > Now)
		{
			OutWarrant = Warrant;
			return true;
		}
	}
	return false;
}

int32 UDabdabaEvidenceSubsystem::CloseCasesFor(const FString& SuspectCharacterId)
{
	int32 Closed = 0;
	for (TPair<FString, FDabdabaCase>& Pair : Cases)
	{
		if (!Pair.Value.bClosed && Pair.Value.SuspectCharacterId == SuspectCharacterId)
		{
			Pair.Value.bClosed = true;
			++Closed;
		}
	}
	Warrants.RemoveAll([&SuspectCharacterId](const FDabdabaWarrant& Warrant) { return Warrant.SuspectCharacterId == SuspectCharacterId; });
	return Closed;
}

const FDabdabaCase* UDabdabaEvidenceSubsystem::FindCase(const FString& CaseId) const
{
	return Cases.Find(CaseId);
}

TArray<FDabdabaCaseSummary> UDabdabaEvidenceSubsystem::GetCaseSummaries() const
{
	TArray<FDabdabaCaseSummary> Out;
	const int32 Threshold = DabdabaLaw::GetLawRules(this).EvidenceWarrantMinEvidencePoints;
	for (const TPair<FString, FDabdabaCase>& Pair : Cases)
	{
		const FDabdabaCase& Case = Pair.Value;
		if (Case.bClosed)
		{
			continue;
		}
		FDabdabaCaseSummary Summary;
		Summary.CaseId = Case.CaseId;
		Summary.SuspectPublicName = Case.SuspectPublicName;
		Summary.CrimeId = Case.CrimeId;
		Summary.Location = Case.Location;
		Summary.EvidencePoints = GetCasePoints(Case.CaseId);
		Summary.WarrantThreshold = Threshold;
		Summary.bHasWarrant = !Case.WarrantId.IsEmpty();
		Summary.CreatedUnix = Case.CreatedUnix;
		Out.Add(Summary);
	}
	Out.Sort([](const FDabdabaCaseSummary& A, const FDabdabaCaseSummary& B) { return A.CreatedUnix > B.CreatedUnix; });
	return Out;
}

bool UDabdabaEvidenceSubsystem::IsSeenByAnyCamera(const FVector& Point, const AActor* Ignore) const
{
	for (const TWeakObjectPtr<ADabdabaCctvCamera>& Camera : Cameras)
	{
		if (Camera.IsValid() && Camera->CanSee(Point, Ignore))
		{
			return true;
		}
	}
	return false;
}

void UDabdabaEvidenceSubsystem::RegisterCamera(ADabdabaCctvCamera* Camera)
{
	Cameras.AddUnique(Camera);
}

void UDabdabaEvidenceSubsystem::UnregisterCamera(ADabdabaCctvCamera* Camera)
{
	Cameras.Remove(Camera);
}

void UDabdabaEvidenceSubsystem::PurgeExpired()
{
	const FDabdabaLawRulesRow& Rules = DabdabaLaw::GetLawRules(this);
	const dabdaba::rules::FEvidenceRetention Retention = DabdabaLaw::BuildEvidenceRetention(Rules, SecondsPerGameDay());
	const int64 Now = DabdabaGameplay::NowUnix(this);
	const double CaseLifetime = Retention.CctvGameDays * Retention.RealSecondsPerGameDay;
	for (auto It = Cases.CreateIterator(); It; ++It)
	{
		FDabdabaCase& Case = It.Value();
		Case.Evidence.RemoveAll([&](const FDabdabaEvidenceRecord& Record)
		{
			return dabdaba::rules::IsEvidenceExpired({DabdabaLaw::ToRules(Record.Kind), static_cast<double>(Record.CreatedUnix), ""}, static_cast<double>(Now), Retention);
		});
		if (Case.bClosed || static_cast<double>(Now - Case.CreatedUnix) >= CaseLifetime)
		{
			It.RemoveCurrent();
		}
	}
	Warrants.RemoveAll([Now](const FDabdabaWarrant& Warrant) { return Warrant.ExpiresUnix <= Now; });
	for (auto It = Fingerprints.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid())
		{
			It.RemoveCurrent();
			continue;
		}
		It.Value().RemoveAll([&](const FFingerprint& Print) { return Now - Print.Unix >= Retention.SecondsFor(dabdaba::rules::EEvidenceKind::Fingerprint); });
	}
	SyncBook();
}

FDabdabaCaseBook UDabdabaEvidenceSubsystem::ExportBook() const
{
	FDabdabaCaseBook Book;
	for (const TPair<FString, FDabdabaCase>& Pair : Cases)
	{
		if (!Pair.Value.bClosed)
		{
			Book.Cases.Add(Pair.Value);
		}
	}
	Book.Warrants = Warrants;
	return Book;
}

void UDabdabaEvidenceSubsystem::ImportBook(const FDabdabaCaseBook& Book)
{
	for (const FDabdabaCase& Case : Book.Cases)
	{
		if (!Case.CaseId.IsEmpty() && !Case.SuspectCharacterId.IsEmpty() && !Cases.Contains(Case.CaseId))
		{
			Cases.Add(Case.CaseId, Case);
		}
	}
	for (const FDabdabaWarrant& Warrant : Book.Warrants)
	{
		if (!Warrants.ContainsByPredicate([&Warrant](const FDabdabaWarrant& Each) { return Each.WarrantId == Warrant.WarrantId; }))
		{
			Warrants.Add(Warrant);
		}
	}
}

void UDabdabaEvidenceSubsystem::SyncBook()
{
	const UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	const UDabdabaServerBackendSubsystem* Backend = GameInstance ? GameInstance->GetSubsystem<UDabdabaServerBackendSubsystem>() : nullptr;
	if (bBookPending || !Backend || !Backend->IsConfigured() || Backend->GetServerId().IsEmpty())
	{
		return;
	}
	const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetStringField(TEXT("server_id"), Backend->GetServerId());
	if (!bBookLoaded)
	{
		// Nothing is saved before the old book is read, so a failed read can never wipe it.
		bBookPending = true;
		DabdabaGameplay::CallServerRpc(this, TEXT("srv_cases_load"), Payload, FDabdabaRpcComplete::CreateWeakLambda(this, [this](const FDabdabaRpcResult& Result)
		{
			bBookPending = false;
			if (!Result.bOk || !Result.Payload.IsValid())
			{
				UE_LOG(LogDabdabaLaw, Warning, TEXT("Saved cases not read yet: %s"), *Result.Reason);
				return;
			}
			bBookLoaded = true;
			FDabdabaCaseBook Book;
			const TSharedPtr<FJsonObject> Saved = DabdabaBackendJson::GetObject(*Result.Payload, TEXT("book"));
			if (Saved.IsValid() && FJsonObjectConverter::JsonObjectToUStruct(Saved.ToSharedRef(), &Book))
			{
				ImportBook(Book);
				UE_LOG(LogDabdabaLaw, Log, TEXT("%d saved cases are open again"), Book.Cases.Num());
			}
		}));
		return;
	}
	const FDabdabaCaseBook Book = ExportBook();
	FString Text;
	const TSharedPtr<FJsonObject> BookJson = FJsonObjectConverter::UStructToJsonObject(Book);
	if (!BookJson.IsValid() || !FJsonObjectConverter::UStructToJsonObjectString(Book, Text) || Text == SavedBook)
	{
		return;
	}
	Payload->SetObjectField(TEXT("book"), BookJson);
	bBookPending = true;
	DabdabaGameplay::CallServerRpc(this, TEXT("srv_cases_save"), Payload, FDabdabaRpcComplete::CreateWeakLambda(this, [this, Text](const FDabdabaRpcResult& Result)
	{
		bBookPending = false;
		if (Result.bOk)
		{
			SavedBook = Text;
		}
		else
		{
			UE_LOG(LogDabdabaLaw, Warning, TEXT("Cases not saved: %s"), *Result.Reason);
		}
	}));
}

void UDabdabaEvidenceSubsystem::PoliceBonus(APawn* Officer, const TCHAR* Kind, const FString& Ref) const
{
	if (UDabdabaJobSubsystem* Jobs = GetWorld() ? GetWorld()->GetSubsystem<UDabdabaJobSubsystem>() : nullptr)
	{
		Jobs->ReportPoliceBonus(Officer, FName(Kind), Ref);
	}
}

#if DABDABA_WITH_DEBUG_COMMANDS
static FAutoConsoleCommandWithWorldAndArgs GDabdabaEvidenceDumpCommand(
	TEXT("Dabdaba.Evidence.Dump"),
	TEXT("Prints open cases, their evidence points and warrants (server)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		if (const UDabdabaEvidenceSubsystem* Evidence = World ? World->GetSubsystem<UDabdabaEvidenceSubsystem>() : nullptr)
		{
			for (const FDabdabaCaseSummary& Case : Evidence->GetCaseSummaries())
			{
				UE_LOG(LogDabdabaLaw, Display, TEXT("%s %s %s: %d/%d points%s"), *Case.CaseId, *Case.SuspectPublicName.ToString(), *Case.CrimeId.ToString(),
					Case.EvidencePoints, Case.WarrantThreshold, Case.bHasWarrant ? TEXT(", warrant") : TEXT(""));
			}
		}
	}));
#endif

#undef LOCTEXT_NAMESPACE
