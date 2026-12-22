// Copyright DABDABA. All rights reserved.

#include "Law/DabdabaTrafficLawSubsystem.h"

#include "Animation/DabdabaActionAnimComponent.h"
#include "Backend/DabdabaBackendJson.h"
#include "Backend/DabdabaServerBackendSubsystem.h"
#include "Character/DabdabaCharacter.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Jobs/DabdabaJobSubsystem.h"
#include "Law/DabdabaFactionComponent.h"
#include "Law/DabdabaGameplayHelpers.h"
#include "Law/DabdabaLawSubsystem.h"
#include "Law/DabdabaTrafficCamera.h"
#include "Law/DabdabaTrafficLawOfficer.h"
#include "Net/DabdabaPlayerState.h"
#include "Phone/DabdabaPhoneComponent.h"
#include "Phone/DabdabaPhoneTypes.h"
#include "Vehicles/DabdabaVehicleInteractionComponent.h"
#include "Vehicles/DabdabaVehiclePawn.h"
#include "World/DabdabaRoadGraphSubsystem.h"
#include "World/DabdabaWorldTypes.h"
#include "World/DabdabaZoneSubsystem.h"

#define LOCTEXT_NAMESPACE "DabdabaTrafficLaw"

namespace
{
	constexpr double SeenSeconds = 120.0;
	/** A stop line this far ahead starts to matter. */
	constexpr double SignalWatchM = 45.0;

	void PushChallanNote(const ADabdabaCharacter* To, const FText& Title, const FText& Body, EDabdabaNotificationSeverity Severity)
	{
		const ADabdabaPlayerState* State = DabdabaGameplay::GetDabdabaPlayerState(To);
		if (APlayerController* Controller = State ? State->GetPlayerController() : nullptr)
		{
			FDabdabaPhoneNotification Note;
			Note.App = DabdabaPhoneApps::Kaagaz;
			Note.Title = Title;
			Note.Body = Body;
			Note.Severity = Severity;
			UDabdabaPhoneComponent::PushNotification(Controller, Note);
		}
	}
}

bool UDabdabaTrafficLawSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return Super::ShouldCreateSubsystem(Outer) && World && World->IsGameWorld() && World->GetNetMode() != NM_Client;
}

TStatId UDabdabaTrafficLawSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UDabdabaTrafficLawSubsystem, STATGROUP_Tickables);
}

void UDabdabaTrafficLawSubsystem::RegisterCamera(ADabdabaTrafficCamera* Camera)
{
	Cameras.AddUnique(Camera);
}

void UDabdabaTrafficLawSubsystem::UnregisterCamera(ADabdabaTrafficCamera* Camera)
{
	Cameras.Remove(Camera);
}

void UDabdabaTrafficLawSubsystem::RegisterNoParkingZone(ADabdabaTrafficLawNoParkingZone* Zone)
{
	NoParkingZones.AddUnique(Zone);
}

void UDabdabaTrafficLawSubsystem::UnregisterNoParkingZone(ADabdabaTrafficLawNoParkingZone* Zone)
{
	NoParkingZones.Remove(Zone);
}

void UDabdabaTrafficLawSubsystem::ReportPhoneUse(ADabdabaCharacter* Character, bool bInUse)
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

float UDabdabaTrafficLawSubsystem::GetSpeedLimitKmh(const FVector& Location) const
{
	if (UDabdabaRoadGraphSubsystem* Roads = GetWorld()->GetSubsystem<UDabdabaRoadGraphSubsystem>())
	{
		const FDabdabaLaneHit Lane = Roads->FindNearestLane(Location, 1000.f);
		if (Lane.IsValid() && Lane.Lane->SpeedLimitKmh > 0.f)
		{
			return Lane.Lane->SpeedLimitKmh;
		}
	}
	if (const UDabdabaZoneSubsystem* Zones = GetWorld()->GetSubsystem<UDabdabaZoneSubsystem>())
	{
		return Zones->GetSpeedLimitKmh(Zones->GetZoneAt(Location));
	}
	return FDabdabaWorldStatics::GetSettings(this).DefaultCitySpeedKmh;
}

// ------------------------------------------------------------------------------------------------- watching

void UDabdabaTrafficLawSubsystem::Tick(float DeltaTime)
{
	Accumulated += DeltaTime;
	const float Step = 1.f / FMath::Max(1.f, FDabdabaWorldStatics::GetSettings(this).LawTickHz);
	if (Accumulated < Step)
	{
		return;
	}
	const float Seconds = Accumulated;
	Accumulated = 0.f;
	const UDabdabaLawSubsystem* Law = GetWorld()->GetSubsystem<UDabdabaLawSubsystem>();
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
	for (TActorIterator<ADabdabaVehiclePawn> It(GetWorld()); It; ++It)
	{
		FTrack& Track = Tracks.FindOrAdd(*It);
		ADabdabaCharacter* Driver = It->GetDriver();
		if (IsValid(Driver) && DabdabaGameplay::IsPlayerPawn(Driver))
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

bool UDabdabaTrafficLawSubsystem::UpdateSignal(const ADabdabaVehiclePawn& Vehicle, FTrack& Track)
{
	UDabdabaRoadGraphSubsystem* Roads = GetWorld()->GetSubsystem<UDabdabaRoadGraphSubsystem>();
	if (!Roads)
	{
		return false;
	}
	const FDabdabaTrafficSettingsRow& Settings = FDabdabaWorldStatics::GetSettings(this);
	const FVector Heading = Vehicle.GetActorForwardVector().GetSafeNormal2D();
	// The front of the vehicle is what crosses a stop line.
	const FVector Front = Vehicle.GetActorLocation() + Heading * 150.0;
	const double SpeedMs = FVector::DotProduct(Vehicle.GetVelocity(), Heading) / 100.0;

	if (Track.bApproaching)
	{
		const double Before = Track.SignedDistanceM;
		Track.SignedDistanceM = FVector::DotProduct(Track.StopLine - Front, Track.StopDirection) / 100.0;
		const double Sideways = FMath::Abs(FVector::CrossProduct(Track.StopDirection, Track.StopLine - Front).Z) / 100.0;
		const FDabdabaRoadTile& Tile = Roads->GetTile(Track.SignalTile);
		if (!Tile.Signals.IsValidIndex(Track.SignalIndex) || Sideways > 12.0 || Track.SignedDistanceM > SignalWatchM * 1.5)
		{
			Track.bApproaching = false;
			return false;
		}
		const dabdaba::rules::FSignalState Light = Roads->GetSignalState(Tile.Signals[Track.SignalIndex], Track.SignalGroup, Roads->GetServerSecondsPrecise());
		const bool bJumped = SpeedMs > 0.5 && dabdaba::rules::IsSignalJump(Before, Track.SignedDistanceM, Light.Light, SpeedMs, Settings.AmberComfortDecelMs2);
		if (Track.SignedDistanceM <= 0.0)
		{
			Track.bApproaching = false;
		}
		return bJumped;
	}

	const FDabdabaLaneHit Lane = Roads->FindNearestLane(Front, 600.f);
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

void UDabdabaTrafficLawSubsystem::Watch(ADabdabaVehiclePawn& Vehicle, FTrack& Track, float Seconds)
{
	ADabdabaCharacter* Driver = Vehicle.GetDriver();
	const FDabdabaVehicleRow* Row = Vehicle.GetRow();
	if (!Row)
	{
		return;
	}
	const FDabdabaTrafficSettingsRow& Settings = FDabdabaWorldStatics::GetSettings(this);
	const FVector Location = Vehicle.GetActorLocation();

	FDabdabaTrafficObservation Seen;
	Seen.Class = Vehicle.GetVehicleClass();
	Seen.SpeedKmh = Vehicle.GetSpeedKmh();
	Seen.LimitKmh = GetSpeedLimitKmh(Location);
	Seen.ToleranceKmh = Settings.SpeedToleranceKmh;
	Seen.OverspeedMinSeconds = Settings.OverspeedMinSeconds;
	Track.SecondsOver = dabdaba::rules::IsOverSpeed(Seen.SpeedKmh, Seen.LimitKmh, Seen.ToleranceKmh) ? Track.SecondsOver + Seconds : 0.f;
	Seen.SecondsOverLimit = Track.SecondsOver;
	Seen.Occupants = Vehicle.GetOccupantCount();
	Seen.bHelmetRequired = Row->bHelmetRequired;
	Seen.bDriverHelmet = Driver->IsWearingHelmet();
	for (const ADabdabaCharacter* Passenger : Vehicle.GetPassengers())
	{
		Seen.bPillionsHelmet &= Passenger->IsWearingHelmet();
	}
	Seen.bSeatbeltFitted = Row->bSeatbelt;
	Seen.bDriverSeatbelt = Driver->IsWearingSeatbelt();
	Seen.bPhoneInUse = PhoneUsers.Contains(Driver);
	Seen.bJumpedSignal = UpdateSignal(Vehicle, Track);

	if (UDabdabaRoadGraphSubsystem* Roads = GetWorld()->GetSubsystem<UDabdabaRoadGraphSubsystem>())
	{
		const FDabdabaLaneHit Lane = Roads->FindNearestLane(Location, 500.f);
		const FVector Heading = Vehicle.GetVelocity().GetSafeNormal2D();
		const bool bAgainst = Lane.IsValid() && Lane.Lane->bOneWay && dabdaba::rules::IsWrongWay(Heading.X, Heading.Y, Lane.Direction.X, Lane.Direction.Y, Seen.SpeedKmh);
		Track.WrongWayM = bAgainst ? Track.WrongWayM + Seen.SpeedKmh / 3.6f * Seconds : 0.f;
		Seen.bWrongWay = Track.WrongWayM >= Settings.WrongWayMinDistanceM;
	}

	for (const FName& Offence : FDabdabaTrafficLawRules::Evaluate(Seen))
	{
		HandleOffence(Vehicle, Track, Driver, Offence);
	}
}

void UDabdabaTrafficLawSubsystem::WatchParked(ADabdabaVehiclePawn& Vehicle, FTrack& Track, float Seconds)
{
	ADabdabaCharacter* Owner = Track.LastDriver.Get();
	if (!IsValid(Owner) || Track.bParkingFined || Vehicle.GetSpeedKmh() > 1.f || !IsNoParking(Vehicle.GetActorLocation()))
	{
		Track.ParkedSeconds = 0.f;
		return;
	}
	Track.ParkedSeconds += Seconds;
	if (Track.ParkedSeconds >= FDabdabaWorldStatics::GetSettings(this).NoParkingMinS)
	{
		bool bNpc = false;
		if (FindCamera(Vehicle) || FindPoliceWitness(Vehicle, bNpc))
		{
			Track.bParkingFined = true;
			HandleOffence(Vehicle, Track, Owner, DabdabaOffences::NoParking);
		}
	}
}

bool UDabdabaTrafficLawSubsystem::IsNoParking(const FVector& Location) const
{
	for (const TWeakObjectPtr<ADabdabaTrafficLawNoParkingZone>& Zone : NoParkingZones)
	{
		if (Zone.IsValid() && Zone->EncompassesPoint(Location))
		{
			return true;
		}
	}
	UDabdabaRoadGraphSubsystem* Roads = GetWorld()->GetSubsystem<UDabdabaRoadGraphSubsystem>();
	return Roads && Roads->IsNoParking(Location);
}

ADabdabaTrafficCamera* UDabdabaTrafficLawSubsystem::FindCamera(const ADabdabaVehiclePawn& Vehicle) const
{
	for (const TWeakObjectPtr<ADabdabaTrafficCamera>& Camera : Cameras)
	{
		if (Camera.IsValid() && Camera->CanSee(Vehicle))
		{
			return Camera.Get();
		}
	}
	return nullptr;
}

APawn* UDabdabaTrafficLawSubsystem::FindPoliceWitness(const ADabdabaVehiclePawn& Vehicle, bool& bOutNpc) const
{
	const UDabdabaLawSubsystem* Law = GetWorld()->GetSubsystem<UDabdabaLawSubsystem>();
	if (!Law)
	{
		return nullptr;
	}
	const double Range = FDabdabaWorldStatics::GetSettings(this).PoliceWitnessRangeM * 100.0;
	const FVector Target = Vehicle.GetActorLocation() + FVector(0.0, 0.0, 100.0);
	APawn* PlayerOfficer = nullptr;
	for (APawn* Officer : Law->GetAllPolicePawns())
	{
		if (!IsValid(Officer) || Officer == Vehicle.GetDriver() || FVector::DistSquared(Officer->GetActorLocation(), Target) > Range * Range
			|| !DabdabaGameplay::HasLineOfSight(GetWorld(), DabdabaGameplay::EyeLocation(Officer), Target, Officer, &Vehicle))
		{
			continue;
		}
		if (!DabdabaGameplay::IsPlayerPawn(Officer))
		{
			bOutNpc = true;
			return Officer;
		}
		PlayerOfficer = Officer;
	}
	bOutNpc = false;
	return PlayerOfficer;
}

void UDabdabaTrafficLawSubsystem::HandleOffence(ADabdabaVehiclePawn& Vehicle, FTrack& Track, ADabdabaCharacter* Offender, FName OffenceId)
{
	const double Now = GetWorld()->GetTimeSeconds();
	const FString CharacterId = DabdabaGameplay::GetCharacterId(Offender);
	const double* Until = FinedUntil.Find(CooldownKey(CharacterId, OffenceId));
	if ((Until && Now < *Until) || !FDabdabaTrafficLawRules::AppliesTo(FDabdabaTrafficLawRules::FindFines(this), OffenceId, Vehicle.GetVehicleClass()))
	{
		return;
	}
	ADabdabaTrafficCamera* Camera = FindCamera(Vehicle);
	bool bNpc = false;
	APawn* Officer = FindPoliceWitness(Vehicle, bNpc);
	if (!Camera && !Officer)
	{
		return;
	}
	const bool bFirstTime = !GetSeenOffences(&Vehicle).Contains(OffenceId);
	Track.Seen.RemoveAll([Now, OffenceId](const FDabdabaSeenOffence& Entry) { return Now - Entry.At > SeenSeconds || Entry.OffenceId == OffenceId; });
	Track.Seen.Add({OffenceId, Now, Offender});

	if (Officer && bFirstTime && OffenceId != DabdabaOffences::NoParking)
	{
		// Only what the police themselves saw goes on the FIR meter. A camera sends a fine and nothing else.
		if (UDabdabaLawSubsystem* Law = GetWorld()->GetSubsystem<UDabdabaLawSubsystem>())
		{
			Law->ReportCrime(Offender, TEXT("traffic_offence"), Vehicle.GetActorLocation(), nullptr);
		}
	}
	if (Camera)
	{
		Camera->Flash();
		IssueChallan(Offender, OffenceId, Camera, DabdabaChallanEvidence::Camera);
	}
	else if (bNpc)
	{
		IssueChallan(Offender, OffenceId, Officer, DabdabaChallanEvidence::Witness);
		if (ADabdabaTrafficLawOfficer* TrafficOfficer = Cast<ADabdabaTrafficLawOfficer>(Officer))
		{
			TrafficOfficer->FlagDown(&Vehicle);
		}
	}
	// Otherwise a police player saw it and writes the challan (FineSeenOffence).
}

// ------------------------------------------------------------------------------------------------- challans

void UDabdabaTrafficLawSubsystem::IssueChallan(ADabdabaCharacter* Offender, FName OffenceId, AActor* IssuedBy, FName EvidenceKind)
{
	const FString CharacterId = DabdabaGameplay::GetCharacterId(Offender);
	const UDataTable* Fines = FDabdabaTrafficLawRules::FindFines(this);
	const double Now = GetWorld()->GetTimeSeconds();
	if (CharacterId.IsEmpty() || (Fines && !Fines->GetRowMap().Contains(OffenceId)))
	{
		UE_LOG(LogDabdabaTrafficLaw, Verbose, TEXT("No challan: '%s' for %s"), *OffenceId.ToString(), *GetNameSafe(Offender));
		return;
	}
	const ADabdabaPlayerState* StoryState = DabdabaGameplay::GetDabdabaPlayerState(Offender);
	if (StoryState && StoryState->IsInPrologue())
	{
		return; // Pinto's driving lesson comes before the licence
	}
	const FString Key = CooldownKey(CharacterId, OffenceId);
	const double* Until = FinedUntil.Find(Key);
	if (Until && Now < *Until)
	{
		return;
	}
	FinedUntil.Add(Key, Now + FDabdabaWorldStatics::GetSettings(this).ChallanCooldownS);
	// A constable writing it by hand is seen doing so; cameras need no clip.
	if (UDabdabaActionAnimComponent* Actions = IssuedBy ? IssuedBy->FindComponentByClass<UDabdabaActionAnimComponent>() : nullptr)
	{
		Actions->PlayFromServer(TEXT("job_police_write_challan"));
	}

	const ADabdabaVehiclePawn* Vehicle = Cast<ADabdabaVehiclePawn>(Offender->GetCurrentVehicle());
	if (!Vehicle)
	{
		for (const TPair<TWeakObjectPtr<ADabdabaVehiclePawn>, FTrack>& Pair : Tracks)
		{
			if (Pair.Key.IsValid() && Pair.Value.LastDriver == Offender)
			{
				Vehicle = Pair.Key.Get();
			}
		}
	}
	const UGameInstance* GameInstance = GetWorld()->GetGameInstance();
	const UDabdabaServerBackendSubsystem* Backend = GameInstance ? GameInstance->GetSubsystem<UDabdabaServerBackendSubsystem>() : nullptr;

	FString Issuer = TEXT("npc_police");
	if (Cast<ADabdabaTrafficCamera>(IssuedBy))
	{
		Issuer = TEXT("camera");
	}
	else if (const FString OfficerId = DabdabaGameplay::GetCharacterId(IssuedBy); !OfficerId.IsEmpty())
	{
		Issuer = OfficerId;
	}
	const TSharedRef<FJsonObject> Evidence = MakeShared<FJsonObject>();
	Evidence->SetStringField(TEXT("kind"), EvidenceKind.IsNone() ? TEXT("police_witness") : EvidenceKind.ToString());
	// Unique per event: the backend uses it to refuse a second challan for the same moment.
	const FString EventRef = FString::Printf(TEXT("%s:%s:%lld"), Backend ? *Backend->GetServerId() : TEXT("local"), *GetNameSafe(IssuedBy), DabdabaGameplay::NowUnix(this)).Left(200);
	Evidence->SetStringField(TEXT("ref"), EventRef);
	const FVector At = Vehicle ? Vehicle->GetActorLocation() : Offender->GetActorLocation();
	const TSharedRef<FJsonObject> Place = MakeShared<FJsonObject>();
	Place->SetNumberField(TEXT("x"), FMath::RoundToDouble(At.X));
	Place->SetNumberField(TEXT("y"), FMath::RoundToDouble(At.Y));
	Place->SetNumberField(TEXT("z"), FMath::RoundToDouble(At.Z));

	const TSharedRef<FJsonObject> Payload = DabdabaGameplay::CharacterPayload(CharacterId);
	Payload->SetStringField(TEXT("offence_id"), OffenceId.ToString());
	if (Vehicle && !Vehicle->GetOwnedVehicleId().IsEmpty())
	{
		Payload->SetStringField(TEXT("vehicle_id"), Vehicle->GetOwnedVehicleId());
	}
	Payload->SetStringField(TEXT("issued_by"), Issuer);
	Payload->SetObjectField(TEXT("evidence"), Evidence);
	Payload->SetObjectField(TEXT("location"), Place);

	const TWeakObjectPtr<ADabdabaCharacter> WeakOffender = Offender;
	const TWeakObjectPtr<APawn> WeakOfficer = Cast<APawn>(IssuedBy);
	// Unique per challan and short enough for the bonus record (80 characters).
	const FString BonusRef = FString::Printf(TEXT("%s:%s:%lld"), *CharacterId, *OffenceId.ToString(), DabdabaGameplay::NowUnix(this));
	DabdabaGameplay::CallServerRpc(this, TEXT("srv_challan_issue"), Payload, FDabdabaRpcComplete::CreateWeakLambda(this, [this, WeakOffender, WeakOfficer, OffenceId, Key, BonusRef](const FDabdabaRpcResult& Result)
	{
		if (!Result.bOk || !Result.Payload.IsValid())
		{
			UE_LOG(LogDabdabaTrafficLaw, Warning, TEXT("Challan '%s' not recorded: %s"), *OffenceId.ToString(), *Result.Reason);
			// Not recorded, so not fined: the next sighting may try again.
			FinedUntil.Remove(Key);
			return;
		}
		ADabdabaCharacter* Character = WeakOffender.Get();
		const TSharedPtr<FJsonObject> Challan = DabdabaBackendJson::GetObject(*Result.Payload, TEXT("challan"));
		const int64 Amount = Challan ? DabdabaBackendJson::GetInt64(*Challan, TEXT("amount")) : 0;
		OnChallanIssued.Broadcast(Character, OffenceId, Amount);
		UDabdabaJobSubsystem* Jobs = GetWorld()->GetSubsystem<UDabdabaJobSubsystem>();
		if (Jobs && WeakOfficer.IsValid() && DabdabaGameplay::IsPlayerPawn(WeakOfficer.Get()))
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
			FText::Format(LOCTEXT("ChallanBody", "{0}: fine of \u20B9{1}. Pay it in the Kaagaz app."), FDabdabaTrafficLawRules::OffenceName(FDabdabaTrafficLawRules::FindFines(this), OffenceId), FText::AsNumber(Amount, &Indian)),
			EDabdabaNotificationSeverity::Warning);

		const TSharedPtr<FJsonObject> Licence = DabdabaBackendJson::GetObject(*Result.Payload, TEXT("licence"));
		ADabdabaPlayerState* State = DabdabaGameplay::GetDabdabaPlayerState(Character);
		if (Licence && State && DabdabaBackendJson::GetString(*Licence, TEXT("status")) == TEXT("suspended") && !State->GetProfile().bLicenceSuspended)
		{
			FDabdabaPlayerProfile Profile = State->GetProfile();
			Profile.bLicenceSuspended = true;
			State->SetProfile(Profile);
			PushChallanNote(Character, LOCTEXT("SuspendedTitle", "Licence suspended"), LOCTEXT("SuspendedBody", "Too many serious offences. Do not drive until the suspension ends."), EDabdabaNotificationSeverity::Urgent);
		}
		if (const ADabdabaVehiclePawn* Driven = Cast<ADabdabaVehiclePawn>(Character->GetCurrentVehicle()))
		{
			Driven->GetDocuments()->Invalidate();
		}
	}));
}

void UDabdabaTrafficLawSubsystem::CheckDocuments(APawn* Officer, ADabdabaVehiclePawn* Vehicle)
{
	ADabdabaCharacter* Driver = IsValid(Vehicle) ? Vehicle->GetDriver() : nullptr;
	const FDabdabaVehicleRow* Row = Driver ? Vehicle->GetRow() : nullptr;
	if (!Row || !IsValid(Officer) || !DabdabaGameplay::IsPlayerPawn(Driver))
	{
		return;
	}
	const TWeakObjectPtr<APawn> WeakOfficer = Officer;
	const TWeakObjectPtr<ADabdabaCharacter> WeakDriver = Driver;
	const TWeakObjectPtr<ADabdabaVehiclePawn> WeakVehicle = Vehicle;
	const EDabdabaLicenceClass Required = FDabdabaVehicleStatics::LicenceFromId(Row->Licence);
	Vehicle->GetDocuments()->RequestDocuments(Driver, FDabdabaDocumentsReady::CreateWeakLambda(this, [this, WeakOfficer, WeakDriver, WeakVehicle, Required](const FDabdabaVehicleDocuments& Papers)
	{
		ADabdabaCharacter* CheckedDriver = WeakDriver.Get();
		const ADabdabaVehiclePawn* Checked = WeakVehicle.Get();
		if (!CheckedDriver || !Checked || Checked->GetDriver() != CheckedDriver)
		{
			return;
		}
		const ADabdabaPlayerState* DriverState = DabdabaGameplay::GetDabdabaPlayerState(CheckedDriver);
		const FText DriverName = DriverState ? DriverState->GetPublicName() : FText::GetEmpty();
		for (const AActor* Reader : {static_cast<const AActor*>(WeakOfficer.Get()), static_cast<const AActor*>(CheckedDriver)})
		{
			const ADabdabaPlayerState* State = Reader ? DabdabaGameplay::GetDabdabaPlayerState(Reader) : nullptr;
			const APlayerController* Controller = State ? State->GetPlayerController() : nullptr;
			if (UDabdabaVehicleInteractionComponent* Screen = Controller ? Controller->FindComponentByClass<UDabdabaVehicleInteractionComponent>() : nullptr)
			{
				Screen->ShowDocuments(Papers, DriverName);
			}
		}
		const UDataTable* Fines = FDabdabaTrafficLawRules::FindFines(this);
		for (const FName& Offence : FDabdabaTrafficLawRules::EvaluateDocuments(Papers, Required, Checked->HasLPlate(), Checked->GetPassengers().Num(), !Checked->GetOwnedVehicleId().IsEmpty()))
		{
			if (FDabdabaTrafficLawRules::AppliesTo(Fines, Offence, Checked->GetVehicleClass()))
			{
				IssueChallan(CheckedDriver, Offence, WeakOfficer.Get(), DabdabaChallanEvidence::DocumentCheck);
			}
		}
	}));
}

TArray<FName> UDabdabaTrafficLawSubsystem::GetSeenOffences(const ADabdabaVehiclePawn* Vehicle) const
{
	TArray<FName> Out;
	const double Now = GetWorld()->GetTimeSeconds();
	for (const TPair<TWeakObjectPtr<ADabdabaVehiclePawn>, FTrack>& Pair : Tracks)
	{
		if (Pair.Key.Get() == Vehicle)
		{
			for (const FDabdabaSeenOffence& Entry : Pair.Value.Seen)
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

bool UDabdabaTrafficLawSubsystem::FineSeenOffence(ADabdabaCharacter* Officer, ADabdabaVehiclePawn* Vehicle, FName OffenceId)
{
	const UDabdabaFactionComponent* Faction = UDabdabaFactionComponent::Get(Officer);
	if (!Faction || !Faction->IsPoliceOnDuty() || !IsValid(Vehicle) || FVector::DistSquared(Officer->GetActorLocation(), Vehicle->GetActorLocation()) > FMath::Square(1500.0))
	{
		return false;
	}
	const FTrack* Track = Tracks.Find(Vehicle);
	const double Now = GetWorld()->GetTimeSeconds();
	const FDabdabaSeenOffence* Entry = Track ? Track->Seen.FindByPredicate([OffenceId, Now](const FDabdabaSeenOffence& Seen) { return Seen.OffenceId == OffenceId && Now - Seen.At <= SeenSeconds; }) : nullptr;
	ADabdabaCharacter* Offender = Entry ? Entry->Offender.Get() : nullptr;
	if (!Offender || Offender == Officer)
	{
		return false;
	}
	IssueChallan(Offender, OffenceId, Officer, DabdabaChallanEvidence::Witness);
	return true;
}

#if DABDABA_WITH_DEBUG_COMMANDS
static FAutoConsoleCommandWithWorldAndArgs GDabdabaChallanCommand(
	TEXT("Dabdaba.TrafficLaw.Challan"),
	TEXT("Server: Dabdaba.TrafficLaw.Challan <offence>: issues a challan to the first player. Without an offence, lists what is seen on nearby vehicles."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		UDabdabaTrafficLawSubsystem* TrafficLaw = World ? World->GetSubsystem<UDabdabaTrafficLawSubsystem>() : nullptr;
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		if (!TrafficLaw || !PC)
		{
			UE_LOG(LogDabdabaTrafficLaw, Warning, TEXT("Run on the server with a player"));
			return;
		}
		if (Args.Num() > 0)
		{
			TrafficLaw->IssueChallan(DabdabaGameplay::GetCharacterFrom(PC->GetPawn()), FName(*Args[0]), nullptr, DabdabaChallanEvidence::Witness);
			return;
		}
		for (TActorIterator<ADabdabaVehiclePawn> It(World); It; ++It)
		{
			for (const FName& Offence : TrafficLaw->GetSeenOffences(*It))
			{
				UE_LOG(LogDabdabaTrafficLaw, Display, TEXT("%s: %s"), *It->GetName(), *Offence.ToString());
			}
		}
	}));
#endif

#undef LOCTEXT_NAMESPACE
