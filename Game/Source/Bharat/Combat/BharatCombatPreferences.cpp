// Copyright [Working title]. All rights reserved.

#include "Combat/BharatCombatPreferences.h"

#include "Kismet/GameplayStatics.h"

const TCHAR* UBharatCombatPreferences::SlotName = TEXT("BharatCombatPrefs");

void UBharatCombatPreferences::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (UGameplayStatics::DoesSaveGameExist(SlotName, 0))
	{
		if (const UBharatCombatPrefsSave* Save = Cast<UBharatCombatPrefsSave>(UGameplayStatics::LoadGameFromSlot(SlotName, 0)))
		{
			Prefs = Sanitize(Save->Prefs);
		}
	}
}

FBharatCombatPrefs UBharatCombatPreferences::Sanitize(const FBharatCombatPrefs& In)
{
	FBharatCombatPrefs Out = In;
	Out.AimAssistStrength = FMath::Clamp(In.AimAssistStrength, 0.f, 1.f);
	Out.GyroSensitivity = FMath::Clamp(In.GyroSensitivity, 0.1f, 3.f);
	Out.LookSensitivity = FMath::Clamp(In.LookSensitivity, 0.1f, 3.f);
	return Out;
}

void UBharatCombatPreferences::SetPrefs(const FBharatCombatPrefs& NewPrefs)
{
	Prefs = Sanitize(NewPrefs);
	if (UBharatCombatPrefsSave* Save = Cast<UBharatCombatPrefsSave>(UGameplayStatics::CreateSaveGameObject(UBharatCombatPrefsSave::StaticClass())))
	{
		Save->Prefs = Prefs;
		UGameplayStatics::AsyncSaveGameToSlot(Save, SlotName, 0);
	}
	OnPrefsChanged.Broadcast(Prefs);
}
