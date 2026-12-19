// See DabdabaClientSettings.h.

#include "UI/DabdabaClientSettings.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Social/DabdabaChatSubsystem.h"
#include "UI/DabdabaText.h"

namespace
{
	const TCHAR* const PrefsSlot = TEXT("DabdabaClientSettings");
}

UDabdabaClientSettings* UDabdabaClientSettings::Get(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	const UGameInstance* Game = World ? World->GetGameInstance() : nullptr;
	return Game ? Game->GetSubsystem<UDabdabaClientSettings>() : nullptr;
}

bool UDabdabaClientSettings::ShouldCreateSubsystem(UObject* Outer) const
{
	return !IsRunningDedicatedServer() && Super::ShouldCreateSubsystem(Outer);
}

void UDabdabaClientSettings::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Collection.InitializeDependency(UDabdabaChatSubsystem::StaticClass());
	if (UGameplayStatics::DoesSaveGameExist(PrefsSlot, 0))
	{
		if (const UDabdabaClientSettingsSave* Save = Cast<UDabdabaClientSettingsSave>(UGameplayStatics::LoadGameFromSlot(PrefsSlot, 0)))
		{
			Prefs = Sanitize(Save->Prefs);
		}
	}
	Apply();
}

FDabdabaClientPrefs UDabdabaClientSettings::Sanitize(const FDabdabaClientPrefs& In)
{
	FDabdabaClientPrefs Out = In;
	if (!DabdabaText::Languages().Contains(Out.Language))
	{
		Out.Language = TEXT("en");
	}
	Out.TextScaleStep = FMath::Clamp(Out.TextScaleStep, 0, 2);
	Out.ScreenShake = FMath::IsFinite(Out.ScreenShake) ? FMath::Clamp(Out.ScreenShake, 0.f, 1.f) : 1.f;
	Out.ControlScale = FMath::IsFinite(Out.ControlScale) ? FMath::Clamp(Out.ControlScale, 0.8f, 1.4f) : 1.f;
	for (TPair<FName, FVector2D>& Offset : Out.ControlOffsets)
	{
		Offset.Value.X = FMath::Clamp(Offset.Value.X, -400.0, 400.0);
		Offset.Value.Y = FMath::Clamp(Offset.Value.Y, -200.0, 200.0);
	}
	return Out;
}

void UDabdabaClientSettings::SetPrefs(const FDabdabaClientPrefs& NewPrefs)
{
	Prefs = Sanitize(NewPrefs);
	UDabdabaClientSettingsSave* Save = NewObject<UDabdabaClientSettingsSave>();
	Save->Prefs = Prefs;
	if (!UGameplayStatics::SaveGameToSlot(Save, PrefsSlot, 0))
	{
		UE_LOG(LogDabdabaUI, Warning, TEXT("The settings could not be saved"));
	}
	Apply();
	OnPrefsChanged.Broadcast();
}

void UDabdabaClientSettings::Apply() const
{
	DabdabaText::SetLanguage(Prefs.Language);
	UDabdabaUIStyle::SetTextScaleStep(Prefs.TextScaleStep);
	UDabdabaUIStyle::SetColourBlindMode(Prefs.ColourBlind);
	if (UDabdabaChatSubsystem* Chat = GetGameInstance()->GetSubsystem<UDabdabaChatSubsystem>())
	{
		Chat->SetMaskProfanity(Prefs.bMaskProfanity);
	}
}

void UDabdabaClientSettings::Buzz(APlayerController* Controller, float Strength, float Seconds) const
{
	if (Prefs.bHaptics && Controller && Controller->IsLocalController())
	{
		Controller->PlayDynamicForceFeedback(FMath::Clamp(Strength, 0.f, 1.f), Seconds, true, true, true, true);
	}
}
