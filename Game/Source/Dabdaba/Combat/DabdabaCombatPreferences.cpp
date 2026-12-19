// Copyright DABDABA. All rights reserved.

#include "Combat/DabdabaCombatPreferences.h"

#include "Kismet/GameplayStatics.h"

const TCHAR* UDabdabaCombatPreferences::SlotName = TEXT("DabdabaCombatPrefs");

void UDabdabaCombatPreferences::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (UGameplayStatics::DoesSaveGameExist(SlotName, 0))
	{
		if (const UDabdabaCombatPrefsSave* Save = Cast<UDabdabaCombatPrefsSave>(UGameplayStatics::LoadGameFromSlot(SlotName, 0)))
		{
			Prefs = Sanitize(Save->Prefs);
		}
	}
}

FDabdabaCombatPrefs UDabdabaCombatPreferences::Sanitize(const FDabdabaCombatPrefs& In)
{
	FDabdabaCombatPrefs Out = In;
	Out.AimAssistStrength = FMath::Clamp(In.AimAssistStrength, 0.f, 1.f);
	Out.GyroSensitivity = FMath::Clamp(In.GyroSensitivity, 0.1f, 3.f);
	Out.LookSensitivity = FMath::Clamp(In.LookSensitivity, 0.1f, 3.f);
	return Out;
}

void UDabdabaCombatPreferences::SetPrefs(const FDabdabaCombatPrefs& NewPrefs)
{
	Prefs = Sanitize(NewPrefs);
	if (UDabdabaCombatPrefsSave* Save = Cast<UDabdabaCombatPrefsSave>(UGameplayStatics::CreateSaveGameObject(UDabdabaCombatPrefsSave::StaticClass())))
	{
		Save->Prefs = Prefs;
		UGameplayStatics::AsyncSaveGameToSlot(Save, SlotName, 0);
	}
	OnPrefsChanged.Broadcast(Prefs);
}
