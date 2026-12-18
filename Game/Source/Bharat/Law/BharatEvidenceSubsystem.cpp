// Copyright [Working title]. All rights reserved.

#include "Law/BharatEvidenceSubsystem.h"

#include "Economy/BharatEconomyTypes.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "HAL/IConsoleManager.h"
#include "Jobs/BharatJobSubsystem.h"
#include "Law/BharatCctvCamera.h"
#include "Law/BharatEvidenceActor.h"
#include "Law/BharatGameplayHelpers.h"
#include "Law/BharatLawSettings.h"
#include "Law/BharatLawSubsystem.h"
#include "Misc/Guid.h"
#include "Net/BharatPlayerState.h"
#include "TimerManager.h"

#define LOCTEXT_NAMESPACE "BharatEvidence"

namespace
{
	TArray<bharat::rules::FEvidenceItem> ToRulesItems(const FBharatCase& Case)
	{
		TArray<bharat::rules::FEvidenceItem> Items;
		for (const FBharatEvidenceRecord& Record : Case.Evidence)
		{
			Items.Add({BharatLaw::ToRules(Record.Kind), static_cast<double>(Record.CreatedUnix), TCHAR_TO_UTF8(*Record.SourceId)});
		}
		return Items;
	}
}

bool UBharatEvidenceSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UBharatEvidenceSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (InWorld.GetNetMode() != NM_Client)
	{
		// Evidence ages in game days; a one-minute sweep is plenty and keeps the server cheap.
		InWorld.GetTimerManager().SetTimer(PurgeTimer, FTimerDelegate::CreateUObject(this, &UBharatEvidenceSubsystem::PurgeExpired), 60.f, true);
	}
}

void UBharatEvidenceSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(PurgeTimer);
	}
	Cases.Reset();
	Warrants.Reset();
	Super::Deinitialize();
}

double UBharatEvidenceSubsystem::SecondsPerGameDay() const
{
	return BharatEconomy::GetEconomyRules(this).TimeRealSecondsPerGameDay;
}

FString UBharatEvidenceSubsystem::OpenCase(APawn* Offender, FName CrimeId, const FVector& Location, AActor* Victim)
{
	const FString SuspectId = BharatGameplay::GetCharacterId(Offender);
	UWorld* World = GetWorld();
	if (SuspectId.IsEmpty() || !World)
	{
		return FString();
	}
	const FBharatLawRulesRow& Rules = BharatLaw::GetLawRules(this);
	const int64 Now = BharatGameplay::NowUnix(this);

	FBharatCase Case;
	Case.CaseId = FString::Printf(TEXT("case_%d_%s"), NextId++, *FGuid::NewGuid().ToString(EGuidFormats::Short));
	Case.SuspectCharacterId = SuspectId;
	if (const ABharatPlayerState* PlayerState = BharatGameplay::GetBharatPlayerState(Offender))
	{
		Case.SuspectPublicName = PlayerState->GetPublicName();
	}
	Case.CrimeId = CrimeId;
	Case.Location = Location;
	Case.CreatedUnix = Now;
	Cases.Add(Case.CaseId, Case);
	const FString CaseId = Case.CaseId;

	// CCTV: every working camera that sees the offender records a 20 s clip (metadata only; no video leaves the server).
	const FVector OffenderEyes = BharatGameplay::EyeLocation(Offender);
	for (const TWeakObjectPtr<ABharatCctvCamera>& Camera : Cameras)
	{
		if (Camera.IsValid() && Camera->CanSee(OffenderEyes, Offender))
		{
			FBharatEvidenceRecord Clip;
			Clip.Kind = EBharatEvidenceKind::CctvClip;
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
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BharatWitnesses), false, Offender);
	World->OverlapMultiByObjectType(Overlaps, Location, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(RadiusCm), Params);
	const UBharatLawSubsystem* Law = World->GetSubsystem<UBharatLawSubsystem>();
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
		const FVector WitnessEyes = BharatGameplay::EyeLocation(Witness);
		if (!BharatGameplay::HasLineOfSight(World, WitnessEyes, OffenderEyes, Witness, Offender))
		{
			continue;
		}
		if (BharatGameplay::IsPlayerPawn(Witness))
		{
			const FString WitnessId = BharatGameplay::GetCharacterId(Witness);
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
		if (bharat::rules::DoesWitnessReport(FMath::FRand(), Rules.EvidenceWitnessNpcReportChancePercent))
		{
			FBharatEvidenceRecord Statement;
			Statement.Kind = EBharatEvidenceKind::NpcWitness;
			Statement.SourceId = Witness->GetName();
			Statement.CreatedUnix = Now;
			Statement.Location = Location;
			AddEvidence(CaseId, Statement);
		}
	}
	UE_LOG(LogBharatLaw, Log, TEXT("Case %s opened for %s (%s): %d evidence"), *CaseId, *SuspectId, *CrimeId.ToString(), Cases[CaseId].Evidence.Num());
	return CaseId;
}

void UBharatEvidenceSubsystem::AddEvidence(const FString& CaseId, const FBharatEvidenceRecord& Record)
{
	FBharatCase* Case = Cases.Find(CaseId);
	if (!Case || Case->bClosed)
	{
		return;
	}
	Case->Evidence.Add(Record);
	OnEvidenceAdded.Broadcast(CaseId, Record);
}

void UBharatEvidenceSubsystem::RecordCasing(APawn* Shooter, FName WeaponRowId, const FVector& Location)
{
	UWorld* World = GetWorld();
	const FString ShooterId = BharatGameplay::GetCharacterId(Shooter);
	if (!World || ShooterId.IsEmpty())
	{
		return;
	}
	const UBharatLawSettings* Settings = GetDefault<UBharatLawSettings>();
	UClass* CasingClass = Settings->CasingClass.IsNull() ? ABharatEvidenceActor::StaticClass() : Settings->CasingClass.LoadSynchronous();
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (ABharatEvidenceActor* Casing = World->SpawnActor<ABharatEvidenceActor>(CasingClass ? CasingClass : ABharatEvidenceActor::StaticClass(), Location, FRotator::ZeroRotator, SpawnParams))
	{
		const FBharatLawRulesRow& Rules = BharatLaw::GetLawRules(this);
		Casing->InitCasing(ShooterId, WeaponRowId, BharatGameplay::NowUnix(this), static_cast<float>(Rules.EvidenceCasingRetentionGameDays * SecondsPerGameDay()));
	}
}

void UBharatEvidenceSubsystem::RecordFingerprint(APawn* Toucher, AActor* Vehicle)
{
	const FString Id = BharatGameplay::GetCharacterId(Toucher);
	if (Id.IsEmpty() || !Vehicle)
	{
		return;
	}
	TArray<FFingerprint>& Prints = Fingerprints.FindOrAdd(Vehicle);
	Prints.RemoveAll([&Id](const FFingerprint& Print) { return Print.CharacterId == Id; });
	Prints.Add({Id, BharatGameplay::NowUnix(this)});
}

FBharatCase* UBharatEvidenceSubsystem::FindLatestOpenCase(const FString& SuspectCharacterId)
{
	FBharatCase* Latest = nullptr;
	for (TPair<FString, FBharatCase>& Pair : Cases)
	{
		FBharatCase& Case = Pair.Value;
		if (!Case.bClosed && Case.SuspectCharacterId == SuspectCharacterId && (!Latest || Case.CreatedUnix > Latest->CreatedUnix))
		{
			Latest = &Case;
		}
	}
	return Latest;
}

bool UBharatEvidenceSubsystem::CollectEvidenceActor(APawn* Officer, ABharatEvidenceActor* Item)
{
	if (!IsValid(Item) || !IsValid(Officer))
	{
		return false;
	}
	bool bAdded = false;
	if (FBharatCase* Case = FindLatestOpenCase(Item->GetShooterCharacterId()))
	{
		FBharatEvidenceRecord Record;
		Record.Kind = EBharatEvidenceKind::CasingMatch;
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

int32 UBharatEvidenceSubsystem::DustVehicle(APawn* Officer, AActor* Vehicle)
{
	TArray<FFingerprint>* Prints = Fingerprints.Find(Vehicle);
	if (!Prints || !IsValid(Officer))
	{
		return 0;
	}
	const bharat::rules::FEvidenceRetention Retention = BharatLaw::BuildEvidenceRetention(BharatLaw::GetLawRules(this), SecondsPerGameDay());
	const int64 Now = BharatGameplay::NowUnix(this);
	int32 Matched = 0;
	for (const FFingerprint& Print : *Prints)
	{
		if (Now - Print.Unix >= Retention.SecondsFor(bharat::rules::EEvidenceKind::Fingerprint))
		{
			continue;
		}
		if (FBharatCase* Case = FindLatestOpenCase(Print.CharacterId))
		{
			FBharatEvidenceRecord Record;
			Record.Kind = EBharatEvidenceKind::Fingerprint;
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

bool UBharatEvidenceSubsystem::AddPlayerReport(APawn* Reporter, APawn* Suspect)
{
	const FString ReporterId = BharatGameplay::GetCharacterId(Reporter);
	const FString SuspectId = BharatGameplay::GetCharacterId(Suspect);
	if (ReporterId.IsEmpty() || SuspectId.IsEmpty())
	{
		return false;
	}
	for (TPair<FString, FBharatCase>& Pair : Cases)
	{
		FBharatCase& Case = Pair.Value;
		if (!Case.bClosed && Case.SuspectCharacterId == SuspectId && Case.PotentialWitnessIds.Contains(ReporterId))
		{
			FBharatEvidenceRecord Record;
			Record.Kind = EBharatEvidenceKind::PlayerReport;
			Record.SourceId = ReporterId;
			Record.CreatedUnix = BharatGameplay::NowUnix(this);
			Record.Location = Case.Location;
			AddEvidence(Case.CaseId, Record);
			return true;
		}
	}
	return false;
}

int32 UBharatEvidenceSubsystem::GetCasePoints(const FString& CaseId) const
{
	const FBharatCase* Case = Cases.Find(CaseId);
	if (!Case)
	{
		return 0;
	}
	const FBharatLawRulesRow& Rules = BharatLaw::GetLawRules(this);
	const TArray<bharat::rules::FEvidenceItem> Items = ToRulesItems(*Case);
	return bharat::rules::CaseEvidencePoints(std::vector<bharat::rules::FEvidenceItem>(Items.GetData(), Items.GetData() + Items.Num()),
		static_cast<double>(BharatGameplay::NowUnix(this)), BharatLaw::BuildEvidencePoints(Rules), BharatLaw::BuildEvidenceRetention(Rules, SecondsPerGameDay()));
}

bool UBharatEvidenceSubsystem::RequestWarrant(APawn* Officer, const FString& CaseId, FText& OutReason)
{
	FBharatCase* Case = Cases.Find(CaseId);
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
	const FBharatLawRulesRow& Rules = BharatLaw::GetLawRules(this);
	const int32 Points = GetCasePoints(CaseId);
	if (!bharat::rules::IsWarrantGranted(Points, Rules.EvidenceWarrantMinEvidencePoints))
	{
		OutReason = FText::Format(LOCTEXT("NotEnough", "The judge needs {0} evidence points; this case has {1}."), Rules.EvidenceWarrantMinEvidencePoints, Points);
		return false;
	}
	const int64 Now = BharatGameplay::NowUnix(this);
	FBharatWarrant Warrant;
	Warrant.WarrantId = FString::Printf(TEXT("warrant_%s"), *FGuid::NewGuid().ToString(EGuidFormats::Short));
	Warrant.CaseId = CaseId;
	Warrant.SuspectCharacterId = Case->SuspectCharacterId;
	Warrant.IssuedUnix = Now;
	Warrant.ExpiresUnix = Now + FMath::RoundToInt64(FBharatTuning::Get(this, TEXT("law.warrant_valid_game_days")) * SecondsPerGameDay());
	Case->WarrantId = Warrant.WarrantId;
	Warrants.Add(Warrant);
	OnWarrantIssued.Broadcast(Warrant);
	OutReason = FText::Format(LOCTEXT("Granted", "Warrant granted against {0}."), Case->SuspectPublicName);
	UE_LOG(LogBharatLaw, Log, TEXT("Warrant %s for case %s (%d points) requested by %s"), *Warrant.WarrantId, *CaseId, Points, *GetNameSafe(Officer));
	return true;
}

bool UBharatEvidenceSubsystem::FindWarrant(const FString& SuspectCharacterId, FBharatWarrant& OutWarrant) const
{
	const int64 Now = BharatGameplay::NowUnix(this);
	for (const FBharatWarrant& Warrant : Warrants)
	{
		if (Warrant.SuspectCharacterId == SuspectCharacterId && Warrant.ExpiresUnix > Now)
		{
			OutWarrant = Warrant;
			return true;
		}
	}
	return false;
}

int32 UBharatEvidenceSubsystem::CloseCasesFor(const FString& SuspectCharacterId)
{
	int32 Closed = 0;
	for (TPair<FString, FBharatCase>& Pair : Cases)
	{
		if (!Pair.Value.bClosed && Pair.Value.SuspectCharacterId == SuspectCharacterId)
		{
			Pair.Value.bClosed = true;
			++Closed;
		}
	}
	Warrants.RemoveAll([&SuspectCharacterId](const FBharatWarrant& Warrant) { return Warrant.SuspectCharacterId == SuspectCharacterId; });
	return Closed;
}

const FBharatCase* UBharatEvidenceSubsystem::FindCase(const FString& CaseId) const
{
	return Cases.Find(CaseId);
}

TArray<FBharatCaseSummary> UBharatEvidenceSubsystem::GetCaseSummaries() const
{
	TArray<FBharatCaseSummary> Out;
	const int32 Threshold = BharatLaw::GetLawRules(this).EvidenceWarrantMinEvidencePoints;
	for (const TPair<FString, FBharatCase>& Pair : Cases)
	{
		const FBharatCase& Case = Pair.Value;
		if (Case.bClosed)
		{
			continue;
		}
		FBharatCaseSummary Summary;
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
	Out.Sort([](const FBharatCaseSummary& A, const FBharatCaseSummary& B) { return A.CreatedUnix > B.CreatedUnix; });
	return Out;
}

bool UBharatEvidenceSubsystem::IsSeenByAnyCamera(const FVector& Point, const AActor* Ignore) const
{
	for (const TWeakObjectPtr<ABharatCctvCamera>& Camera : Cameras)
	{
		if (Camera.IsValid() && Camera->CanSee(Point, Ignore))
		{
			return true;
		}
	}
	return false;
}

void UBharatEvidenceSubsystem::RegisterCamera(ABharatCctvCamera* Camera)
{
	Cameras.AddUnique(Camera);
}

void UBharatEvidenceSubsystem::UnregisterCamera(ABharatCctvCamera* Camera)
{
	Cameras.Remove(Camera);
}

void UBharatEvidenceSubsystem::PurgeExpired()
{
	const FBharatLawRulesRow& Rules = BharatLaw::GetLawRules(this);
	const bharat::rules::FEvidenceRetention Retention = BharatLaw::BuildEvidenceRetention(Rules, SecondsPerGameDay());
	const int64 Now = BharatGameplay::NowUnix(this);
	const double CaseLifetime = Retention.CctvGameDays * Retention.RealSecondsPerGameDay;
	for (auto It = Cases.CreateIterator(); It; ++It)
	{
		FBharatCase& Case = It.Value();
		Case.Evidence.RemoveAll([&](const FBharatEvidenceRecord& Record)
		{
			return bharat::rules::IsEvidenceExpired({BharatLaw::ToRules(Record.Kind), static_cast<double>(Record.CreatedUnix), ""}, static_cast<double>(Now), Retention);
		});
		if (Case.bClosed || static_cast<double>(Now - Case.CreatedUnix) >= CaseLifetime)
		{
			It.RemoveCurrent();
		}
	}
	Warrants.RemoveAll([Now](const FBharatWarrant& Warrant) { return Warrant.ExpiresUnix <= Now; });
	for (auto It = Fingerprints.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid())
		{
			It.RemoveCurrent();
			continue;
		}
		It.Value().RemoveAll([&](const FFingerprint& Print) { return Now - Print.Unix >= Retention.SecondsFor(bharat::rules::EEvidenceKind::Fingerprint); });
	}
}

void UBharatEvidenceSubsystem::PoliceBonus(APawn* Officer, const TCHAR* Kind, const FString& Ref) const
{
	if (UBharatJobSubsystem* Jobs = GetWorld() ? GetWorld()->GetSubsystem<UBharatJobSubsystem>() : nullptr)
	{
		Jobs->ReportPoliceBonus(Officer, FName(Kind), Ref);
	}
}

#if BHARAT_WITH_DEBUG_COMMANDS
static FAutoConsoleCommandWithWorldAndArgs GBharatEvidenceDumpCommand(
	TEXT("Bharat.Evidence.Dump"),
	TEXT("Prints open cases, their evidence points and warrants (server)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		if (const UBharatEvidenceSubsystem* Evidence = World ? World->GetSubsystem<UBharatEvidenceSubsystem>() : nullptr)
		{
			for (const FBharatCaseSummary& Case : Evidence->GetCaseSummaries())
			{
				UE_LOG(LogBharatLaw, Display, TEXT("%s %s %s: %d/%d points%s"), *Case.CaseId, *Case.SuspectPublicName.ToString(), *Case.CrimeId.ToString(),
					Case.EvidencePoints, Case.WarrantThreshold, Case.bHasWarrant ? TEXT(", warrant") : TEXT(""));
			}
		}
	}));
#endif

#undef LOCTEXT_NAMESPACE
