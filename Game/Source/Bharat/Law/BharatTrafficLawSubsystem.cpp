// Copyright [Working title]. All rights reserved.

#include "Law/BharatTrafficLawSubsystem.h"

#include "Backend/BharatBackendJson.h"
#include "Backend/BharatServerBackendSubsystem.h"
#include "Character/BharatCharacter.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Jobs/BharatJobSubsystem.h"
#include "Law/BharatFactionComponent.h"
#include "Law/BharatGameplayHelpers.h"
#include "Law/BharatLawSubsystem.h"
#include "Law/BharatTrafficCamera.h"
#include "Law/BharatTrafficLawOfficer.h"
#include "Net/BharatPlayerState.h"
#include "Phone/BharatPhoneComponent.h"
#include "Phone/BharatPhoneTypes.h"
#include "Vehicles/BharatVehicleInteractionComponent.h"
#include "Vehicles/BharatVehiclePawn.h"
#include "World/BharatRoadGraphSubsystem.h"
#include "World/BharatWorldTypes.h"
#include "World/BharatZoneSubsystem.h"

#define LOCTEXT_NAMESPACE "BharatTrafficLaw"

namespace
{
	constexpr double SeenSeconds = 120.0;
	/** A stop line this far ahead starts to matter. */
	constexpr double SignalWatchM = 45.0;

	void PushChallanNote(const ABharatCharacter* To, const FText& Title, const FText& Body, EBharatNotificationSeverity Severity)
	{
		const ABharatPlayerState* State = BharatGameplay::GetBharatPlayerState(To);
		if (APlayerController* Controller = State ? State->GetPlayerController() : nullptr)
		{
			FBharatPhoneNotification Note;
			Note.App = BharatPhoneApps::Kaagaz;
			Note.Title = Title;
			Note.Body = Body;
			Note.Severity = Severity;
			UBharatPhoneComponent::PushNotification(Controller, Note);
		}
	}
}

bool UBharatTrafficLawSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return Super::ShouldCreateSubsystem(Outer) && World && World->IsGameWorld() && World->GetNetMode() != NM_Client;
}

TStatId UBharatTrafficLawSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UBharatTrafficLawSubsystem, STATGROUP_Tickables);
}

void UBharatTrafficLawSubsystem::RegisterCamera(ABharatTrafficCamera* Camera)
{
	Cameras.AddUnique(Camera);
}

void UBharatTrafficLawSubsystem::UnregisterCamera(ABharatTrafficCamera* Camera)
{
	Cameras.Remove(Camera);
}

void UBharatTrafficLawSubsystem::RegisterNoParkingZone(ABharatTrafficLawNoParkingZone* Zone)
{
	NoParkingZones.AddUnique(Zone);
}

void UBharatTrafficLawSubsystem::UnregisterNoParkingZone(ABharatTrafficLawNoParkingZone* Zone)
{
	NoParkingZones.Remove(Zone);
}

void UBharatTrafficLawSubsystem::ReportPhoneUse(ABharatCharacter* Character, bool bInUse)
{
	if (bInUse && IsValid(Character))
	{
		PhoneUsers.Add(Character);
	}
	else
	{
		PhoneUsers.Remove(Character);
	}
}

float UBharatTrafficLawSubsystem::GetSpeedLimitKmh(const FVector& Location) const
{
	if (UBharatRoadGraphSubsystem* Roads = GetWorld()->GetSubsystem<UBharatRoadGraphSubsystem>())
	{
		const FBharatLaneHit Lane = Roads->FindNearestLane(Location, 1000.f);
		if (Lane.IsValid() && Lane.Lane->SpeedLimitKmh > 0.f)
		{
			return Lane.Lane->SpeedLimitKmh;
		}
	}
	if (const UBharatZoneSubsystem* Zones = GetWorld()->GetSubsystem<UBharatZoneSubsystem>())
	{
		return Zones->GetSpeedLimitKmh(Zones->GetZoneAt(Location));
	}
	return FBharatWorldStatics::GetSettings(this).DefaultCitySpeedKmh;
}

// ------------------------------------------------------------------------------------------------- watching

void UBharatTrafficLawSubsystem::Tick(float DeltaTime)
{
	Accumulated += DeltaTime;
	const float Step = 1.f / FMath::Max(1.f, FBharatWorldStatics::GetSettings(this).LawTickHz);
	if (Accumulated < Step)
	{
		return;
	}
	const float Seconds = Accumulated;
	Accumulated = 0.f;
	const UBharatLawSubsystem* Law = GetWorld()->GetSubsystem<UBharatLawSubsystem>();
	if (Law && !Law->IsCityLawActive())
	{
		return;
	}
	for (auto It = Tracks.CreateIterator(); It; ++It)
	{
		if (!It->Key.IsValid())
		{
			It.RemoveCurrent();
		}
	}
	for (TActorIterator<ABharatVehiclePawn> It(GetWorld()); It; ++It)
	{
		FTrack& Track = Tracks.FindOrAdd(*It);
		ABharatCharacter* Driver = It->GetDriver();
		if (IsValid(Driver) && BharatGameplay::IsPlayerPawn(Driver))
		{
			Track.LastDriver = Driver;
			Track.ParkedSeconds = 0.f;
			Track.bParkingFined = false;
			Watch(**It, Track, Seconds);
		}
		else
		{
			Track.bApproaching = false;
			WatchParked(**It, Track, Seconds);
		}
	}
}

bool UBharatTrafficLawSubsystem::UpdateSignal(const ABharatVehiclePawn& Vehicle, FTrack& Track)
{
	UBharatRoadGraphSubsystem* Roads = GetWorld()->GetSubsystem<UBharatRoadGraphSubsystem>();
	if (!Roads)
	{
		return false;
	}
	const FBharatTrafficSettingsRow& Settings = FBharatWorldStatics::GetSettings(this);
	const FVector Heading = Vehicle.GetActorForwardVector().GetSafeNormal2D();
	// The front of the vehicle is what crosses a stop line.
	const FVector Front = Vehicle.GetActorLocation() + Heading * 150.0;
	const double SpeedMs = FVector::DotProduct(Vehicle.GetVelocity(), Heading) / 100.0;

	if (Track.bApproaching)
	{
		const double Before = Track.SignedDistanceM;
		Track.SignedDistanceM = FVector::DotProduct(Track.StopLine - Front, Track.StopDirection) / 100.0;
		const double Sideways = FMath::Abs(FVector::CrossProduct(Track.StopDirection, Track.StopLine - Front).Z) / 100.0;
		const FBharatRoadTile& Tile = Roads->GetTile(Track.SignalTile);
		if (!Tile.Signals.IsValidIndex(Track.SignalIndex) || Sideways > 12.0 || Track.SignedDistanceM > SignalWatchM * 1.5)
		{
			Track.bApproaching = false;
			return false;
		}
		const bharat::rules::FSignalState Light = Roads->GetSignalState(Tile.Signals[Track.SignalIndex], Track.SignalGroup, Roads->GetServerSecondsPrecise());
		const bool bJumped = SpeedMs > 0.5 && bharat::rules::IsSignalJump(Before, Track.SignedDistanceM, Light.Light, SpeedMs, Settings.AmberComfortDecelMs2);
		if (Track.SignedDistanceM <= 0.0)
		{
			Track.bApproaching = false;
		}
		return bJumped;
	}

	const FBharatLaneHit Lane = Roads->FindNearestLane(Front, 600.f);
	if (!Lane.IsValid() || Lane.Lane->SignalIndex == INDEX_NONE || FVector::DotProduct(Lane.Direction, Heading) < 0.5)
	{
		return false;
	}
	const double Ahead = (Lane.Lane->StopLineDistance - Lane.DistanceAlong) / 100.0;
	if (Ahead > 0.0 && Ahead <= SignalWatchM)
	{
		Lane.Lane->Line.Sample(Lane.Lane->StopLineDistance, Track.StopLine, Track.StopDirection);
		Track.StopDirection = Track.StopDirection.GetSafeNormal2D();
		Track.SignalTile = Lane.Tile;
		Track.SignalIndex = Lane.Lane->SignalIndex;
		Track.SignalGroup = Lane.Lane->SignalGroup;
		Track.SignedDistanceM = FVector::DotProduct(Track.StopLine - Front, Track.StopDirection) / 100.0;
		Track.bApproaching = Track.SignedDistanceM > 0.0;
	}
	return false;
}

void UBharatTrafficLawSubsystem::Watch(ABharatVehiclePawn& Vehicle, FTrack& Track, float Seconds)
{
	ABharatCharacter* Driver = Vehicle.GetDriver();
	const FBharatVehicleRow* Row = Vehicle.GetRow();
	if (!Row)
	{
		return;
	}
	const FBharatTrafficSettingsRow& Settings = FBharatWorldStatics::GetSettings(this);
	const FVector Location = Vehicle.GetActorLocation();

	FBharatTrafficObservation Seen;
	Seen.Class = Vehicle.GetVehicleClass();
	Seen.SpeedKmh = Vehicle.GetSpeedKmh();
	Seen.LimitKmh = GetSpeedLimitKmh(Location);
	Seen.ToleranceKmh = Settings.SpeedToleranceKmh;
	Seen.OverspeedMinSeconds = Settings.OverspeedMinSeconds;
	Track.SecondsOver = bharat::rules::IsOverSpeed(Seen.SpeedKmh, Seen.LimitKmh, Seen.ToleranceKmh) ? Track.SecondsOver + Seconds : 0.f;
	Seen.SecondsOverLimit = Track.SecondsOver;
	Seen.Occupants = Vehicle.GetOccupantCount();
	Seen.bHelmetRequired = Row->bHelmetRequired;
	Seen.bDriverHelmet = Driver->IsWearingHelmet();
	for (const ABharatCharacter* Passenger : Vehicle.GetPassengers())
	{
		Seen.bPillionsHelmet &= Passenger->IsWearingHelmet();
	}
	Seen.bSeatbeltFitted = Row->bSeatbelt;
	Seen.bDriverSeatbelt = Driver->IsWearingSeatbelt();
	Seen.bPhoneInUse = PhoneUsers.Contains(Driver);
	Seen.bJumpedSignal = UpdateSignal(Vehicle, Track);

	if (UBharatRoadGraphSubsystem* Roads = GetWorld()->GetSubsystem<UBharatRoadGraphSubsystem>())
	{
		const FBharatLaneHit Lane = Roads->FindNearestLane(Location, 500.f);
		const FVector Heading = Vehicle.GetVelocity().GetSafeNormal2D();
		const bool bAgainst = Lane.IsValid() && Lane.Lane->bOneWay && bharat::rules::IsWrongWay(Heading.X, Heading.Y, Lane.Direction.X, Lane.Direction.Y, Seen.SpeedKmh);
		Track.WrongWayM = bAgainst ? Track.WrongWayM + Seen.SpeedKmh / 3.6f * Seconds : 0.f;
		Seen.bWrongWay = Track.WrongWayM >= Settings.WrongWayMinDistanceM;
	}

	for (const FName& Offence : FBharatTrafficLawRules::Evaluate(Seen))
	{
		HandleOffence(Vehicle, Track, Driver, Offence);
	}
}

void UBharatTrafficLawSubsystem::WatchParked(ABharatVehiclePawn& Vehicle, FTrack& Track, float Seconds)
{
	ABharatCharacter* Owner = Track.LastDriver.Get();
	if (!IsValid(Owner) || Track.bParkingFined || Vehicle.GetSpeedKmh() > 1.f || !IsNoParking(Vehicle.GetActorLocation()))
	{
		Track.ParkedSeconds = 0.f;
		return;
	}
	Track.ParkedSeconds += Seconds;
	if (Track.ParkedSeconds >= FBharatWorldStatics::GetSettings(this).NoParkingMinS)
	{
		bool bNpc = false;
		if (FindCamera(Vehicle) || FindPoliceWitness(Vehicle, bNpc))
		{
			Track.bParkingFined = true;
			HandleOffence(Vehicle, Track, Owner, BharatOffences::NoParking);
		}
	}
}

bool UBharatTrafficLawSubsystem::IsNoParking(const FVector& Location) const
{
	for (const TWeakObjectPtr<ABharatTrafficLawNoParkingZone>& Zone : NoParkingZones)
	{
		if (Zone.IsValid() && Zone->EncompassesPoint(Location))
		{
			return true;
		}
	}
	UBharatRoadGraphSubsystem* Roads = GetWorld()->GetSubsystem<UBharatRoadGraphSubsystem>();
	return Roads && Roads->IsNoParking(Location);
}

ABharatTrafficCamera* UBharatTrafficLawSubsystem::FindCamera(const ABharatVehiclePawn& Vehicle) const
{
	for (const TWeakObjectPtr<ABharatTrafficCamera>& Camera : Cameras)
	{
		if (Camera.IsValid() && Camera->CanSee(Vehicle))
		{
			return Camera.Get();
		}
	}
	return nullptr;
}

APawn* UBharatTrafficLawSubsystem::FindPoliceWitness(const ABharatVehiclePawn& Vehicle, bool& bOutNpc) const
{
	const UBharatLawSubsystem* Law = GetWorld()->GetSubsystem<UBharatLawSubsystem>();
	if (!Law)
	{
		return nullptr;
	}
	const double Range = FBharatWorldStatics::GetSettings(this).PoliceWitnessRangeM * 100.0;
	const FVector Target = Vehicle.GetActorLocation() + FVector(0.0, 0.0, 100.0);
	APawn* PlayerOfficer = nullptr;
	for (APawn* Officer : Law->GetAllPolicePawns())
	{
		if (!IsValid(Officer) || Officer == Vehicle.GetDriver() || FVector::DistSquared(Officer->GetActorLocation(), Target) > Range * Range
			|| !BharatGameplay::HasLineOfSight(GetWorld(), BharatGameplay::EyeLocation(Officer), Target, Officer, &Vehicle))
		{
			continue;
		}
		if (!BharatGameplay::IsPlayerPawn(Officer))
		{
			bOutNpc = true;
			return Officer;
		}
		PlayerOfficer = Officer;
	}
	bOutNpc = false;
	return PlayerOfficer;
}

void UBharatTrafficLawSubsystem::HandleOffence(ABharatVehiclePawn& Vehicle, FTrack& Track, ABharatCharacter* Offender, FName OffenceId)
{
	const double Now = GetWorld()->GetTimeSeconds();
	const FString CharacterId = BharatGameplay::GetCharacterId(Offender);
	const double* Until = FinedUntil.Find(CooldownKey(CharacterId, OffenceId));
	if ((Until && Now < *Until) || !FBharatTrafficLawRules::AppliesTo(FBharatTrafficLawRules::FindFines(this), OffenceId, Vehicle.GetVehicleClass()))
	{
		return;
	}
	ABharatTrafficCamera* Camera = FindCamera(Vehicle);
	bool bNpc = false;
	APawn* Officer = FindPoliceWitness(Vehicle, bNpc);
	if (!Camera && !Officer)
	{
		return;
	}
	const bool bFirstTime = !GetSeenOffences(&Vehicle).Contains(OffenceId);
	Track.Seen.RemoveAll([Now, OffenceId](const FBharatSeenOffence& Entry) { return Now - Entry.At > SeenSeconds || Entry.OffenceId == OffenceId; });
	Track.Seen.Add({OffenceId, Now, Offender});

	if (Officer && bFirstTime && OffenceId != BharatOffences::NoParking)
	{
		// Only what the police themselves saw goes on the FIR meter. A camera sends a fine and nothing else.
		if (UBharatLawSubsystem* Law = GetWorld()->GetSubsystem<UBharatLawSubsystem>())
		{
			Law->ReportCrime(Offender, TEXT("traffic_offence"), Vehicle.GetActorLocation(), nullptr);
		}
	}
	if (Camera)
	{
		Camera->Flash();
		IssueChallan(Offender, OffenceId, Camera, BharatChallanEvidence::Camera);
	}
	else if (bNpc)
	{
		IssueChallan(Offender, OffenceId, Officer, BharatChallanEvidence::Witness);
		if (ABharatTrafficLawOfficer* TrafficOfficer = Cast<ABharatTrafficLawOfficer>(Officer))
		{
			TrafficOfficer->FlagDown(&Vehicle);
		}
	}
	// Otherwise a police player saw it and writes the challan (FineSeenOffence).
}

// ------------------------------------------------------------------------------------------------- challans

void UBharatTrafficLawSubsystem::IssueChallan(ABharatCharacter* Offender, FName OffenceId, AActor* IssuedBy, FName EvidenceKind)
{
	const FString CharacterId = BharatGameplay::GetCharacterId(Offender);
	const UDataTable* Fines = FBharatTrafficLawRules::FindFines(this);
	const double Now = GetWorld()->GetTimeSeconds();
	if (CharacterId.IsEmpty() || (Fines && !Fines->GetRowMap().Contains(OffenceId)))
	{
		UE_LOG(LogBharatTrafficLaw, Verbose, TEXT("No challan: '%s' for %s"), *OffenceId.ToString(), *GetNameSafe(Offender));
		return;
	}
	const FString Key = CooldownKey(CharacterId, OffenceId);
	const double* Until = FinedUntil.Find(Key);
	if (Until && Now < *Until)
	{
		return;
	}
	FinedUntil.Add(Key, Now + FBharatWorldStatics::GetSettings(this).ChallanCooldownS);

	const ABharatVehiclePawn* Vehicle = Cast<ABharatVehiclePawn>(Offender->GetCurrentVehicle());
	if (!Vehicle)
	{
		for (const TPair<TWeakObjectPtr<ABharatVehiclePawn>, FTrack>& Pair : Tracks)
		{
			if (Pair.Key.IsValid() && Pair.Value.LastDriver == Offender)
			{
				Vehicle = Pair.Key.Get();
			}
		}
	}
	const UGameInstance* GameInstance = GetWorld()->GetGameInstance();
	const UBharatServerBackendSubsystem* Backend = GameInstance ? GameInstance->GetSubsystem<UBharatServerBackendSubsystem>() : nullptr;

	FString Issuer = TEXT("npc_police");
	if (Cast<ABharatTrafficCamera>(IssuedBy))
	{
		Issuer = TEXT("camera");
	}
	else if (const FString OfficerId = BharatGameplay::GetCharacterId(IssuedBy); !OfficerId.IsEmpty())
	{
		Issuer = OfficerId;
	}
	const TSharedRef<FJsonObject> Evidence = MakeShared<FJsonObject>();
	Evidence->SetStringField(TEXT("kind"), EvidenceKind.IsNone() ? TEXT("police_witness") : EvidenceKind.ToString());
	// Unique per event: the backend uses it to refuse a second challan for the same moment.
	const FString EventRef = FString::Printf(TEXT("%s:%s:%lld"), Backend ? *Backend->GetServerId() : TEXT("local"), *GetNameSafe(IssuedBy), BharatGameplay::NowUnix(this)).Left(200);
	Evidence->SetStringField(TEXT("ref"), EventRef);
	const FVector At = Vehicle ? Vehicle->GetActorLocation() : Offender->GetActorLocation();
	const TSharedRef<FJsonObject> Place = MakeShared<FJsonObject>();
	Place->SetNumberField(TEXT("x"), FMath::RoundToDouble(At.X));
	Place->SetNumberField(TEXT("y"), FMath::RoundToDouble(At.Y));
	Place->SetNumberField(TEXT("z"), FMath::RoundToDouble(At.Z));

	const TSharedRef<FJsonObject> Payload = BharatGameplay::CharacterPayload(CharacterId);
	Payload->SetStringField(TEXT("offence_id"), OffenceId.ToString());
	if (Vehicle && !Vehicle->GetOwnedVehicleId().IsEmpty())
	{
		Payload->SetStringField(TEXT("vehicle_id"), Vehicle->GetOwnedVehicleId());
	}
	Payload->SetStringField(TEXT("issued_by"), Issuer);
	Payload->SetObjectField(TEXT("evidence"), Evidence);
	Payload->SetObjectField(TEXT("location"), Place);

	const TWeakObjectPtr<ABharatCharacter> WeakOffender = Offender;
	const TWeakObjectPtr<APawn> WeakOfficer = Cast<APawn>(IssuedBy);
	// Unique per challan and short enough for the bonus record (80 characters).
	const FString BonusRef = FString::Printf(TEXT("%s:%s:%lld"), *CharacterId, *OffenceId.ToString(), BharatGameplay::NowUnix(this));
	BharatGameplay::CallServerRpc(this, TEXT("srv_challan_issue"), Payload, FBharatRpcComplete::CreateWeakLambda(this, [this, WeakOffender, WeakOfficer, OffenceId, Key, BonusRef](const FBharatRpcResult& Result)
	{
		if (!Result.bOk || !Result.Payload.IsValid())
		{
			UE_LOG(LogBharatTrafficLaw, Warning, TEXT("Challan '%s' not recorded: %s"), *OffenceId.ToString(), *Result.Reason);
			// Not recorded, so not fined: the next sighting may try again.
			FinedUntil.Remove(Key);
			return;
		}
		ABharatCharacter* Character = WeakOffender.Get();
		const TSharedPtr<FJsonObject> Challan = BharatBackendJson::GetObject(*Result.Payload, TEXT("challan"));
		const int64 Amount = Challan ? BharatBackendJson::GetInt64(*Challan, TEXT("amount")) : 0;
		OnChallanIssued.Broadcast(Character, OffenceId, Amount);
		UBharatJobSubsystem* Jobs = GetWorld()->GetSubsystem<UBharatJobSubsystem>();
		if (Jobs && WeakOfficer.IsValid() && BharatGameplay::IsPlayerPawn(WeakOfficer.Get()))
		{
			Jobs->ReportPoliceBonus(WeakOfficer.Get(), TEXT("challan_issued"), BonusRef);
		}
		if (!Character)
		{
			return;
		}
		FNumberFormattingOptions Indian;
		Indian.SetUseGrouping(true);
		PushChallanNote(Character, LOCTEXT("Challan", "E-challan"),
			FText::Format(LOCTEXT("ChallanBody", "{0}: fine of \u20B9{1}. Pay it in the Kaagaz app."), FBharatTrafficLawRules::OffenceName(FBharatTrafficLawRules::FindFines(this), OffenceId), FText::AsNumber(Amount, &Indian)),
			EBharatNotificationSeverity::Warning);

		const TSharedPtr<FJsonObject> Licence = BharatBackendJson::GetObject(*Result.Payload, TEXT("licence"));
		ABharatPlayerState* State = BharatGameplay::GetBharatPlayerState(Character);
		if (Licence && State && BharatBackendJson::GetString(*Licence, TEXT("status")) == TEXT("suspended") && !State->GetProfile().bLicenceSuspended)
		{
			FBharatPlayerProfile Profile = State->GetProfile();
			Profile.bLicenceSuspended = true;
			State->SetProfile(Profile);
			PushChallanNote(Character, LOCTEXT("SuspendedTitle", "Licence suspended"), LOCTEXT("SuspendedBody", "Too many serious offences. Do not drive until the suspension ends."), EBharatNotificationSeverity::Urgent);
		}
		if (const ABharatVehiclePawn* Driven = Cast<ABharatVehiclePawn>(Character->GetCurrentVehicle()))
		{
			Driven->GetDocuments()->Invalidate();
		}
	}));
}

void UBharatTrafficLawSubsystem::CheckDocuments(APawn* Officer, ABharatVehiclePawn* Vehicle)
{
	ABharatCharacter* Driver = IsValid(Vehicle) ? Vehicle->GetDriver() : nullptr;
	const FBharatVehicleRow* Row = Driver ? Vehicle->GetRow() : nullptr;
	if (!Row || !IsValid(Officer) || !BharatGameplay::IsPlayerPawn(Driver))
	{
		return;
	}
	const TWeakObjectPtr<APawn> WeakOfficer = Officer;
	const TWeakObjectPtr<ABharatCharacter> WeakDriver = Driver;
	const TWeakObjectPtr<ABharatVehiclePawn> WeakVehicle = Vehicle;
	const EBharatLicenceClass Required = FBharatVehicleStatics::LicenceFromId(Row->Licence);
	Vehicle->GetDocuments()->RequestDocuments(Driver, FBharatDocumentsReady::CreateWeakLambda(this, [this, WeakOfficer, WeakDriver, WeakVehicle, Required](const FBharatVehicleDocuments& Papers)
	{
		ABharatCharacter* CheckedDriver = WeakDriver.Get();
		const ABharatVehiclePawn* Checked = WeakVehicle.Get();
		if (!CheckedDriver || !Checked || Checked->GetDriver() != CheckedDriver)
		{
			return;
		}
		const ABharatPlayerState* DriverState = BharatGameplay::GetBharatPlayerState(CheckedDriver);
		const FText DriverName = DriverState ? DriverState->GetPublicName() : FText::GetEmpty();
		for (const AActor* Reader : {static_cast<const AActor*>(WeakOfficer.Get()), static_cast<const AActor*>(CheckedDriver)})
		{
			const ABharatPlayerState* State = Reader ? BharatGameplay::GetBharatPlayerState(Reader) : nullptr;
			const APlayerController* Controller = State ? State->GetPlayerController() : nullptr;
			if (UBharatVehicleInteractionComponent* Screen = Controller ? Controller->FindComponentByClass<UBharatVehicleInteractionComponent>() : nullptr)
			{
				Screen->ShowDocuments(Papers, DriverName);
			}
		}
		const UDataTable* Fines = FBharatTrafficLawRules::FindFines(this);
		for (const FName& Offence : FBharatTrafficLawRules::EvaluateDocuments(Papers, Required, Checked->HasLPlate(), Checked->GetPassengers().Num(), !Checked->GetOwnedVehicleId().IsEmpty()))
		{
			if (FBharatTrafficLawRules::AppliesTo(Fines, Offence, Checked->GetVehicleClass()))
			{
				IssueChallan(CheckedDriver, Offence, WeakOfficer.Get(), BharatChallanEvidence::DocumentCheck);
			}
		}
	}));
}

TArray<FName> UBharatTrafficLawSubsystem::GetSeenOffences(const ABharatVehiclePawn* Vehicle) const
{
	TArray<FName> Out;
	const double Now = GetWorld()->GetTimeSeconds();
	for (const TPair<TWeakObjectPtr<ABharatVehiclePawn>, FTrack>& Pair : Tracks)
	{
		if (Pair.Key.Get() == Vehicle)
		{
			for (const FBharatSeenOffence& Entry : Pair.Value.Seen)
			{
				if (Now - Entry.At <= SeenSeconds)
				{
					Out.AddUnique(Entry.OffenceId);
				}
			}
		}
	}
	return Out;
}

bool UBharatTrafficLawSubsystem::FineSeenOffence(ABharatCharacter* Officer, ABharatVehiclePawn* Vehicle, FName OffenceId)
{
	const UBharatFactionComponent* Faction = UBharatFactionComponent::Get(Officer);
	if (!Faction || !Faction->IsPoliceOnDuty() || !IsValid(Vehicle) || FVector::DistSquared(Officer->GetActorLocation(), Vehicle->GetActorLocation()) > FMath::Square(1500.0))
	{
		return false;
	}
	const FTrack* Track = Tracks.Find(Vehicle);
	const double Now = GetWorld()->GetTimeSeconds();
	const FBharatSeenOffence* Entry = Track ? Track->Seen.FindByPredicate([OffenceId, Now](const FBharatSeenOffence& Seen) { return Seen.OffenceId == OffenceId && Now - Seen.At <= SeenSeconds; }) : nullptr;
	ABharatCharacter* Offender = Entry ? Entry->Offender.Get() : nullptr;
	if (!Offender || Offender == Officer)
	{
		return false;
	}
	IssueChallan(Offender, OffenceId, Officer, BharatChallanEvidence::Witness);
	return true;
}

#if BHARAT_WITH_DEBUG_COMMANDS
static FAutoConsoleCommandWithWorldAndArgs GBharatChallanCommand(
	TEXT("Bharat.TrafficLaw.Challan"),
	TEXT("Server: Bharat.TrafficLaw.Challan <offence>: issues a challan to the first player. Without an offence, lists what is seen on nearby vehicles."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		UBharatTrafficLawSubsystem* TrafficLaw = World ? World->GetSubsystem<UBharatTrafficLawSubsystem>() : nullptr;
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		if (!TrafficLaw || !PC)
		{
			UE_LOG(LogBharatTrafficLaw, Warning, TEXT("Run on the server with a player"));
			return;
		}
		if (Args.Num() > 0)
		{
			TrafficLaw->IssueChallan(BharatGameplay::GetCharacterFrom(PC->GetPawn()), FName(*Args[0]), nullptr, BharatChallanEvidence::Witness);
			return;
		}
		for (TActorIterator<ABharatVehiclePawn> It(World); It; ++It)
		{
			for (const FName& Offence : TrafficLaw->GetSeenOffences(*It))
			{
				UE_LOG(LogBharatTrafficLaw, Display, TEXT("%s: %s"), *It->GetName(), *Offence.ToString());
			}
		}
	}));
#endif

#undef LOCTEXT_NAMESPACE
