// Copyright DABDABA. All rights reserved.

#include "Story/DabdabaStoryDirector.h"

#include "Character/DabdabaCharacter.h"
#include "Components/PrimitiveComponent.h"
#include "Core/DabdabaContentSubsystem.h"
#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Law/DabdabaGameplayHelpers.h"
#include "Misc/PackageName.h"
#include "Net/DabdabaGameMode.h"
#include "Net/DabdabaPlayerController.h"
#include "Net/DabdabaPlayerState.h"
#include "Sound/SoundBase.h"
#include "Story/DabdabaStoryActors.h"
#include "Story/DabdabaStoryComponent.h"
#include "Story/DabdabaStoryTypes.h"
#include "Vehicles/DabdabaVehiclePawn.h"

namespace DabdabaStoryDirectorPrivate
{
	constexpr float PrivateLayerSeconds = 0.25f;

	/** A recording, or null while it has not been made. Asking for the package first avoids a warning for every line. */
	USoundBase* LoadSound(const FString& AssetPath)
	{
		return !AssetPath.IsEmpty() && FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(AssetPath)) ? LoadObject<USoundBase>(nullptr, *AssetPath) : nullptr;
	}
}

namespace DirectorPrivate = DabdabaStoryDirectorPrivate;

UDabdabaStoryDirector* UDabdabaStoryDirector::Get(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	return World ? World->GetSubsystem<UDabdabaStoryDirector>() : nullptr;
}

bool UDabdabaStoryDirector::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && Super::ShouldCreateSubsystem(Outer);
}

TStatId UDabdabaStoryDirector::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UDabdabaStoryDirector, STATGROUP_Tickables);
}

void UDabdabaStoryDirector::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	// Only a city server runs the story of the present. Chapters of the past have their own game mode.
	if (ADabdabaGameMode* GameMode = InWorld.GetAuthGameMode<ADabdabaGameMode>())
	{
		GameMode->OnPlayerReady.AddUObject(this, &UDabdabaStoryDirector::HandlePlayerReady);
	}
}

void UDabdabaStoryDirector::HandlePlayerReady(ADabdabaCharacter* Character, const TSharedPtr<FJsonObject>& Session)
{
	const AController* Controller = Character ? Character->GetOwningController() : nullptr;
	UDabdabaStoryComponent* Story = Controller ? Controller->FindComponentByClass<UDabdabaStoryComponent>() : nullptr;
	if (!Story)
	{
		return;
	}
	// The session says at once whether the city is open, so nobody appears for a moment before the story has loaded.
	const TSharedPtr<FJsonObject>* Flags = nullptr;
	bool bOnline = true;
	if (Session.IsValid() && Session->TryGetObjectField(TEXT("flags"), Flags))
	{
		(*Flags)->TryGetBoolField(TEXT("online_city"), bOnline);
	}
	if (ADabdabaPlayerState* State = Character->GetDabdabaPlayerState())
	{
		State->SetInPrologue(!bOnline);
	}
	Story->BeginStory(DabdabaGameplay::GetCharacterId(Character));
}

// ---- The graph -----------------------------------------------------------------------------------------------------

void UDabdabaStoryDirector::EnsureLoaded() const
{
	const UDabdabaContentSubsystem* Content = bLoaded ? nullptr : DabdabaGameplay::GetContent(this);
	if (!Content)
	{
		return;
	}
	bLoaded = true;
	for (const FDabdabaStoryMissionRow* Row : Content->GetAllRows<FDabdabaStoryMissionRow>(DabdabaStoryTables::Campaign))
	{
		// A designer's asset replaces the generated definition; the backend still checks the steps of the table.
		const FString Package = FString::Printf(TEXT("/Game/Story/Missions/DA_%s"), *Row->Id);
		UDabdabaStoryMissionDefinition* Mission = FPackageName::DoesPackageExist(Package)
			? LoadObject<UDabdabaStoryMissionDefinition>(nullptr, *FString::Printf(TEXT("%s.DA_%s"), *Package, *Row->Id)) : nullptr;
		if (!Mission)
		{
			TArray<FString> Problems;
			Mission = NewObject<UDabdabaStoryMissionDefinition>(const_cast<UDabdabaStoryDirector*>(this));
			Mission->InitFromRow(*Row, Problems);
			for (const FString& Problem : Problems)
			{
				UE_LOG(LogDabdabaStory, Error, TEXT("Campaign: %s"), *Problem);
			}
		}
		Missions.Add(Mission);
	}
	Missions.Sort([](const UDabdabaStoryMissionDefinition& A, const UDabdabaStoryMissionDefinition& B) { return A.Number < B.Number; });
	for (const UDabdabaStoryMissionDefinition* Mission : Missions)
	{
		Rules.push_back(Mission->ToRules());
	}
	for (const std::string& Problem : dabdaba::rules::story::ValidateGraph(Rules))
	{
		UE_LOG(LogDabdabaStory, Error, TEXT("Campaign graph: %s"), UTF8_TO_TCHAR(Problem.c_str()));
	}
}

const TArray<TObjectPtr<UDabdabaStoryMissionDefinition>>& UDabdabaStoryDirector::GetMissions() const
{
	EnsureLoaded();
	return Missions;
}

const std::vector<dabdaba::rules::story::FStoryMission>& UDabdabaStoryDirector::GetRules() const
{
	EnsureLoaded();
	return Rules;
}

const UDabdabaStoryMissionDefinition* UDabdabaStoryDirector::GetMission(FName MissionId) const
{
	for (const UDabdabaStoryMissionDefinition* Mission : GetMissions())
	{
		if (Mission->MissionId == MissionId)
		{
			return Mission;
		}
	}
	return nullptr;
}

const UDabdabaStoryMissionDefinition* UDabdabaStoryDirector::FindNext(const TArray<FName>& Done, bool bChapter) const
{
	std::set<std::string> DoneIds;
	for (const FName Id : Done)
	{
		DoneIds.insert(TCHAR_TO_UTF8(*Id.ToString()));
	}
	// A chapter and a mission of the present can be open together, so each kind has its own "next".
	std::vector<dabdaba::rules::story::FStoryMission> OfKind;
	for (const dabdaba::rules::story::FStoryMission& Mission : GetRules())
	{
		if (Mission.bHistory == bChapter)
		{
			OfKind.push_back(Mission);
		}
	}
	const dabdaba::rules::story::FStoryMission* Next = dabdaba::rules::story::NextMission(OfKind, DoneIds);
	return Next ? GetMission(FName(UTF8_TO_TCHAR(Next->Id.c_str()))) : nullptr;
}

TArray<UDabdabaStoryDirector::FLine> UDabdabaStoryDirector::GetScene(FName MissionId, FName Scene) const
{
	TArray<const FDabdabaStoryLineRow*> Rows;
	if (const UDabdabaContentSubsystem* Content = DabdabaGameplay::GetContent(this))
	{
		for (const FDabdabaStoryLineRow* Row : Content->GetAllRows<FDabdabaStoryLineRow>(DabdabaStoryTables::Lines))
		{
			if (Row->Mission == MissionId.ToString() && Row->Scene == Scene.ToString())
			{
				Rows.Add(Row);
			}
		}
	}
	Rows.Sort([](const FDabdabaStoryLineRow& A, const FDabdabaStoryLineRow& B) { return A.Order < B.Order; });
	TArray<FLine> Lines;
	for (const FDabdabaStoryLineRow* Row : Rows)
	{
		Lines.Add({FName(*Row->Id), FName(*Row->Speaker)});
	}
	return Lines;
}

// ---- The level -----------------------------------------------------------------------------------------------------

void UDabdabaStoryDirector::RegisterPoint(ADabdabaStoryPoint* Point)
{
	Points.AddUnique(Point);
}

void UDabdabaStoryDirector::UnregisterPoint(ADabdabaStoryPoint* Point)
{
	Points.Remove(Point);
}

void UDabdabaStoryDirector::RegisterGuard(ADabdabaStoryGuard* Guard)
{
	Guards.AddUnique(Guard);
}

void UDabdabaStoryDirector::UnregisterGuard(ADabdabaStoryGuard* Guard)
{
	Guards.Remove(Guard);
}

ADabdabaStoryPoint* UDabdabaStoryDirector::FindPoint(FName PointId, int32 Index) const
{
	for (const TWeakObjectPtr<ADabdabaStoryPoint>& Point : Points)
	{
		if (Point.IsValid() && Point->PointId == PointId && Point->Index == Index)
		{
			return Point.Get();
		}
	}
	return nullptr;
}

TArray<ADabdabaStoryPoint*> UDabdabaStoryDirector::FindPoints(FName PointId) const
{
	TArray<ADabdabaStoryPoint*> Found;
	for (const TWeakObjectPtr<ADabdabaStoryPoint>& Point : Points)
	{
		if (Point.IsValid() && (Point->PointId == PointId || (!Point->EventId.IsNone() && Point->EventId == PointId)))
		{
			Found.Add(Point.Get());
		}
	}
	Found.Sort([](const ADabdabaStoryPoint& A, const ADabdabaStoryPoint& B) { return A.Index < B.Index; });
	return Found;
}

TArray<ADabdabaStoryGuard*> UDabdabaStoryDirector::FindGuards(FName PointId) const
{
	TArray<ADabdabaStoryGuard*> Found;
	for (const TWeakObjectPtr<ADabdabaStoryGuard>& Guard : Guards)
	{
		if (Guard.IsValid() && Guard->GuardedPoints.Contains(PointId))
		{
			Found.Add(Guard.Get());
		}
	}
	return Found;
}

// ---- The private layer ---------------------------------------------------------------------------------------------

bool UDabdabaStoryDirector::AreApart(const ADabdabaPlayerState* A, const ADabdabaPlayerState* B)
{
	return A && B && A != B && (A->IsInPrologue() || B->IsInPrologue());
}

void UDabdabaStoryDirector::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UntilRefresh -= DeltaTime;
	if (UntilRefresh <= 0.f)
	{
		UntilRefresh = DirectorPrivate::PrivateLayerSeconds;
		RefreshPrivateLayer();
	}
}

void UDabdabaStoryDirector::RefreshPrivateLayer()
{
	UWorld* World = GetWorld();
	const APlayerController* Local = World->GetNetMode() == NM_DedicatedServer ? nullptr : World->GetFirstPlayerController();
	const ADabdabaPlayerState* Viewer = Local ? Local->GetPlayerState<ADabdabaPlayerState>() : nullptr;
	for (TActorIterator<ADabdabaCharacter> It(World); It; ++It)
	{
		// The people of the city have no player state and are there for everybody.
		if (const ADabdabaPlayerState* State = It->GetDabdabaPlayerState())
		{
			SetApart(*It, AreApart(Viewer, State), State->IsInPrologue());
		}
	}
	for (TActorIterator<ADabdabaVehiclePawn> It(World); It; ++It)
	{
		const ADabdabaCharacter* Driver = It->GetDriver();
		const ADabdabaPlayerState* State = Driver ? Driver->GetDabdabaPlayerState() : nullptr;
		SetApart(*It, AreApart(Viewer, State), State && State->IsInPrologue());
	}
	for (auto It = Hidden.CreateIterator(); It; ++It)
	{
		if (!It->IsValid())
		{
			It.RemoveCurrent();
		}
	}
	for (auto It = Ghosts.CreateIterator(); It; ++It)
	{
		if (!It->Key.IsValid())
		{
			It.RemoveCurrent();
		}
	}
}

void UDabdabaStoryDirector::SetApart(AActor* Actor, bool bHide, bool bNoPushing)
{
	if (bHide && !Hidden.Contains(Actor))
	{
		Hidden.Add(Actor);
		Actor->SetActorHiddenInGame(true);
	}
	else if (!bHide && Hidden.Remove(Actor) > 0)
	{
		Actor->SetActorHiddenInGame(false);
	}
	UPrimitiveComponent* Body = Cast<UPrimitiveComponent>(Actor->GetRootComponent());
	if (!Body)
	{
		return;
	}
	// One side ignoring the other is enough for both to pass through. The world itself still blocks.
	const FBlocking* Before = Ghosts.Find(Actor);
	if (bNoPushing && !Before)
	{
		Ghosts.Add(Actor, {Body->GetCollisionResponseToChannel(ECC_Pawn), Body->GetCollisionResponseToChannel(ECC_Vehicle)});
		Body->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		Body->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Ignore);
	}
	else if (!bNoPushing && Before)
	{
		Body->SetCollisionResponseToChannel(ECC_Pawn, Before->Pawns);
		Body->SetCollisionResponseToChannel(ECC_Vehicle, Before->Vehicles);
		Ghosts.Remove(Actor);
	}
}

// ---- Sound ---------------------------------------------------------------------------------------------------------

void UDabdabaStoryDirector::PlayLullaby(FName LullabyId)
{
	const UDabdabaContentSubsystem* Content = DabdabaGameplay::GetContent(this);
	const FDabdabaLullabyRow* Row = Content ? Content->FindRow<FDabdabaLullabyRow>(DabdabaStoryTables::Lullabies, LullabyId) : nullptr;
	if (USoundBase* Sound = Row ? DirectorPrivate::LoadSound(Row->Sound) : nullptr)
	{
		UGameplayStatics::PlaySound2D(this, Sound);
	}
	else
	{
		UE_LOG(LogDabdabaStory, Verbose, TEXT("No recording yet of the lullaby %s"), *LullabyId.ToString());
	}
}

float UDabdabaStoryDirector::PlayVoice(const FString& AssetPath)
{
	USoundBase* Sound = DirectorPrivate::LoadSound(AssetPath);
	if (!Sound)
	{
		return 0.f;
	}
	UGameplayStatics::PlaySound2D(this, Sound);
	return Sound->GetDuration();
}
