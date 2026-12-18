// See BharatClientSettings.h.

#include "UI/BharatClientSettings.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Social/BharatChatSubsystem.h"
#include "UI/BharatText.h"

namespace
{
	const TCHAR* const PrefsSlot = TEXT("BharatClientSettings");
}

UBharatClientSettings* UBharatClientSettings::Get(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	const UGameInstance* Game = World ? World->GetGameInstance() : nullptr;
	return Game ? Game->GetSubsystem<UBharatClientSettings>() : nullptr;
}

bool UBharatClientSettings::ShouldCreateSubsystem(UObject* Outer) const
{
	return !IsRunningDedicatedServer() && Super::ShouldCreateSubsystem(Outer);
}

void UBharatClientSettings::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Collection.InitializeDependency(UBharatChatSubsystem::StaticClass());
	if (UGameplayStatics::DoesSaveGameExist(PrefsSlot, 0))
	{
		if (const UBharatClientSettingsSave* Save = Cast<UBharatClientSettingsSave>(UGameplayStatics::LoadGameFromSlot(PrefsSlot, 0)))
		{
			Prefs = Sanitize(Save->Prefs);
		}
	}
	Apply();
}

FBharatClientPrefs UBharatClientSettings::Sanitize(const FBharatClientPrefs& In)
{
	FBharatClientPrefs Out = In;
	if (!BharatText::Languages().Contains(Out.Language))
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

void UBharatClientSettings::SetPrefs(const FBharatClientPrefs& NewPrefs)
{
	Prefs = Sanitize(NewPrefs);
	UBharatClientSettingsSave* Save = NewObject<UBharatClientSettingsSave>();
	Save->Prefs = Prefs;
	if (!UGameplayStatics::SaveGameToSlot(Save, PrefsSlot, 0))
	{
		UE_LOG(LogBharatUI, Warning, TEXT("The settings could not be saved"));
	}
	Apply();
	OnPrefsChanged.Broadcast();
}

void UBharatClientSettings::Apply() const
{
	BharatText::SetLanguage(Prefs.Language);
	UBharatUIStyle::SetTextScaleStep(Prefs.TextScaleStep);
	UBharatUIStyle::SetColourBlindMode(Prefs.ColourBlind);
	if (UBharatChatSubsystem* Chat = GetGameInstance()->GetSubsystem<UBharatChatSubsystem>())
	{
		Chat->SetMaskProfanity(Prefs.bMaskProfanity);
	}
}

void UBharatClientSettings::Buzz(APlayerController* Controller, float Strength, float Seconds) const
{
	if (Prefs.bHaptics && Controller && Controller->IsLocalController())
	{
		Controller->PlayDynamicForceFeedback(FMath::Clamp(Strength, 0.f, 1.f), Seconds, true, true, true, true);
	}
}
