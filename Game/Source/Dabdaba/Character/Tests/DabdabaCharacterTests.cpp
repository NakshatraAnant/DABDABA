// Copyright Dabdaba project. All rights reserved.

#include "Character/DabdabaAppearance.h"
#include "Character/DabdabaCharacter.h"
#include "Character/DabdabaCharacterMovementComponent.h"
#include "Character/DabdabaCharacterSettings.h"
#include "Character/DabdabaInjuryComponent.h"
#include "Character/DabdabaNeedsComponent.h"
#include "Character/DabdabaProgressionComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Net/DabdabaPlayerState.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags CharacterTestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ServerContext | EAutomationTestFlags::EngineFilter;

	/** A small game world with one authoritative character and no game mode, backend or content: rules defaults apply. */
	class FCharacterTestWorld
	{
	public:
		FCharacterTestWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("DabdabaCharacterTest"));
			FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
			Context.SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			World->SetBegunPlay(true);
			FActorSpawnParameters Parameters;
			Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Character = World->SpawnActor<ADabdabaCharacter>(FVector::ZeroVector, FRotator::ZeroRotator, Parameters);
		}

		~FCharacterTestWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}

		void Tick(float Seconds)
		{
			constexpr float Frame = 0.25f;
			for (float Time = 0.f; Time < Seconds; Time += Frame)
			{
				World->Tick(LEVELTICK_All, Frame);
				// The timer manager runs once per engine frame number.
				++GFrameCounter;
			}
		}

		UWorld* World = nullptr;
		ADabdabaCharacter* Character = nullptr;
	};

	FDabdabaDamageEvent MakeHit(EDabdabaBodyPart Part, float Damage, float Bleed, float Fracture)
	{
		FDabdabaDamageEvent Event;
		Event.BodyPart = Part;
		Event.Damage = Damage;
		Event.BleedChance = Bleed;
		Event.FractureChance = Fracture;
		return Event;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaNeedsComponentTest, "Dabdaba.Needs.DrainEffectsAndSave", CharacterTestFlags)
bool FDabdabaNeedsComponentTest::RunTest(const FString&)
{
	FCharacterTestWorld Test;
	UDabdabaNeedsComponent* Needs = Test.Character->GetNeeds();
	Needs->AdvanceNeeds(3600.0);
	TestTrue(TEXT("Hunger is half after one of its two hours"), FMath::IsNearlyEqual(Needs->GetNeed(EDabdabaNeed::Hunger), 50.f, 1.f));
	TestTrue(TEXT("Energy drops slower than hunger"), Needs->GetNeed(EDabdabaNeed::Energy) > Needs->GetNeed(EDabdabaNeed::Hunger));
	TestTrue(TEXT("Thirst drops faster than hunger"), Needs->GetNeed(EDabdabaNeed::Thirst) < Needs->GetNeed(EDabdabaNeed::Hunger));

	const TSharedRef<FJsonObject> Saved = Needs->SaveState();
	Needs->SetNeed(EDabdabaNeed::Hygiene, 0.f);
	TestTrue(TEXT("NPCs react to an unwashed character"), Needs->DoNpcsReact());
	TestTrue(TEXT("And the job counter refuses"), Needs->IsRefusedForWork());
	Needs->AddToNeeds(0.f, 0.f, 0.f, 100.f);
	TestFalse(TEXT("A wash fixes it"), Needs->DoNpcsReact());

	Needs->SetNeed(EDabdabaNeed::Hunger, 100.f);
	Needs->LoadState(*Saved);
	TestTrue(TEXT("Saved hunger comes back"), FMath::IsNearlyEqual(Needs->GetNeed(EDabdabaNeed::Hunger), 50.f, 1.f));

	Needs->StartSleeping();
	const float Before = Needs->GetNeed(EDabdabaNeed::Energy);
	Needs->AdvanceNeeds(60.0);
	TestTrue(TEXT("Sleep restores energy"), Needs->GetNeed(EDabdabaNeed::Energy) > Before);
	Test.Character->ApplyBodyDamage(MakeHit(EDabdabaBodyPart::Torso, 1.f, 0.f, 0.f));
	TestFalse(TEXT("A hit wakes the sleeper"), Needs->IsSleeping());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaInjuryComponentTest, "Dabdaba.Injury.HitsBleedingAndFractures", CharacterTestFlags)
bool FDabdabaInjuryComponentTest::RunTest(const FString&)
{
	FCharacterTestWorld Test;
	ADabdabaCharacter& Character = *Test.Character;
	UDabdabaInjuryComponent* Injuries = Character.GetInjuries();
	TestEqual(TEXT("Full health at the start"), Character.GetHealth(), Character.GetMaxHealth());

	Character.ApplyBodyDamage(MakeHit(EDabdabaBodyPart::LeftLeg, 20.f, 1.f, 1.f));
	TestTrue(TEXT("Health drops by the damage"), FMath::IsNearlyEqual(Character.GetHealth(), Character.GetMaxHealth() - 20.f, 0.5f));
	TestTrue(TEXT("The wound bleeds"), Injuries->IsBleeding());
	TestTrue(TEXT("The leg is broken"), Injuries->HasFracturedLeg());
	TestTrue(TEXT("A broken leg blocks sprinting"), Injuries->BlocksSprint());
	TestTrue(TEXT("And riding"), Injuries->BlocksTwoWheeler());
	TestTrue(TEXT("And slows walking"), Injuries->GetSpeedMultiplier() < 0.6f);

	const float Before = Character.GetHealth();
	Test.Tick(10.f);
	TestTrue(TEXT("Bleeding costs health over time"), Character.GetHealth() < Before);
	Injuries->StopAllBleeding();
	const float Stopped = Character.GetHealth();
	Test.Tick(10.f);
	TestEqual(TEXT("A first-aid kit stops it"), Character.GetHealth(), Stopped);
	TestTrue(TEXT("But the fracture stays"), Injuries->HasFracturedLeg());

	const TSharedRef<FJsonObject> Saved = Injuries->SaveState();
	FCharacterTestWorld Other;
	Other.Character->GetInjuries()->LoadState(*Saved);
	TestTrue(TEXT("The fracture survives saving"), Other.Character->GetInjuries()->HasFracturedLeg());
	TestFalse(TEXT("A walking patient does not wake in hospital"), Other.Character->GetInjuries()->NeedsHospitalOnJoin());

	Character.ApplyBodyDamage(MakeHit(EDabdabaBodyPart::Torso, -50.f, 0.f, 0.f));
	TestEqual(TEXT("Negative damage is refused"), Character.GetHealth(), Stopped);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaDownedTest, "Dabdaba.Injury.DownedReviveAndHospital", CharacterTestFlags)
bool FDabdabaDownedTest::RunTest(const FString&)
{
	FCharacterTestWorld Test;
	ADabdabaCharacter& Character = *Test.Character;
	UDabdabaInjuryComponent* Injuries = Character.GetInjuries();

	Character.ApplyBodyDamage(MakeHit(EDabdabaBodyPart::Torso, 500.f, 0.f, 0.f));
	TestTrue(TEXT("Zero health collapses"), Character.IsDowned());
	TestTrue(TEXT("The window is five minutes"), Injuries->GetDownedSecondsLeft() >= 298 && Injuries->GetDownedSecondsLeft() <= 300);
	TestFalse(TEXT("Giving up is not possible at once"), Injuries->CanChooseHospital());
	TestEqual(TEXT("A collapsed character cannot move"), Character.GetDabdabaMovement()->GetMaxSpeed(), 0.f);
	TestTrue(TEXT("Leaving now means waking in hospital"), Injuries->NeedsHospitalOnJoin());

	Injuries->Revive();
	TestFalse(TEXT("A medic brings them back"), Character.IsDowned());
	TestTrue(TEXT("With some health"), Character.GetHealth() > 0.f && Character.GetHealth() < Character.GetMaxHealth());

	Character.ApplyBodyDamage(MakeHit(EDabdabaBodyPart::Torso, 500.f, 1.f, 0.f));
	TestTrue(TEXT("Down again"), Character.IsDowned());
	Injuries->ServerCallAmbulance_Implementation();
	TestTrue(TEXT("The ambulance is on its way"), Injuries->IsAmbulanceOnTheWay());
	Test.Tick(80.f);
	TestFalse(TEXT("It brings the patient to hospital"), Character.IsDowned());
	TestFalse(TEXT("Without memory loss"), Injuries->IsMemoryLossActive());
	TestFalse(TEXT("The wound is treated"), Injuries->IsBleeding());
	TestEqual(TEXT("Health is restored"), Character.GetHealth(), Character.GetMaxHealth());

	Character.ApplyBodyDamage(MakeHit(EDabdabaBodyPart::Torso, 500.f, 0.f, 0.f));
	Test.Tick(305.f);
	TestFalse(TEXT("Nobody came: the patient wakes after the window"), Character.IsDowned());
	TestTrue(TEXT("With memory loss"), Injuries->IsMemoryLossActive());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaProtectedCharacterTest, "Dabdaba.Injury.ProtectedCharactersTakeNoDamage", CharacterTestFlags)
bool FDabdabaProtectedCharacterTest::RunTest(const FString&)
{
	FCharacterTestWorld Test;
	ADabdabaCharacter& Character = *Test.Character;
	Character.SetCanBeDamaged(false);
	Character.ApplyBodyDamage(MakeHit(EDabdabaBodyPart::Head, 500.f, 1.f, 1.f));
	Character.GetInjuries()->ApplyBodyDamage(MakeHit(EDabdabaBodyPart::LeftLeg, 50.f, 1.f, 1.f));
	Character.GetInjuries()->ApplyCrashInjuries(120.f, false);
	Character.GetInjuries()->ApplyHealthLoss(50.f);
	TestEqual(TEXT("A protected character keeps full health"), Character.GetHealth(), Character.GetMaxHealth());
	TestFalse(TEXT("Does not bleed"), Character.GetInjuries()->IsBleeding());
	TestFalse(TEXT("Breaks nothing"), Character.GetInjuries()->HasFracturedLeg());
	TestFalse(TEXT("And does not collapse"), Character.IsDowned());

	Character.SetCanBeDamaged(true);
	Character.ApplyBodyDamage(MakeHit(EDabdabaBodyPart::Torso, 20.f, 0.f, 0.f));
	TestTrue(TEXT("Without protection the same call hurts"), Character.GetHealth() < Character.GetMaxHealth());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaCrashInjuryTest, "Dabdaba.Injury.CrashBeltHelps", CharacterTestFlags)
bool FDabdabaCrashInjuryTest::RunTest(const FString&)
{
	FCharacterTestWorld Open;
	Open.Character->GetInjuries()->SetRandomSeed(7);
	Open.Character->GetInjuries()->ApplyCrashInjuries(60.f, false);
	FCharacterTestWorld Enclosed;
	Enclosed.Character->GetInjuries()->SetRandomSeed(7);
	Enclosed.Character->GetInjuries()->ApplyCrashInjuries(60.f, true);
	TestTrue(TEXT("A scooter crash hurts more than a car crash at the same speed"), Open.Character->GetHealth() < Enclosed.Character->GetHealth());
	const float Before = Enclosed.Character->GetHealth();
	Enclosed.Character->GetInjuries()->ApplyCrashInjuries(5.f, true);
	TestEqual(TEXT("A parking bump does nothing"), Enclosed.Character->GetHealth(), Before);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaProgressionComponentTest, "Dabdaba.Progression.XpSkillsReputation", CharacterTestFlags)
bool FDabdabaProgressionComponentTest::RunTest(const FString&)
{
	FCharacterTestWorld Test;
	ADabdabaPlayerState* PlayerState = Test.World->SpawnActor<ADabdabaPlayerState>();
	UDabdabaProgressionComponent* Progression = PlayerState->GetProgression();
	Progression->Initialise(0, 0, 0);
	Progression->AddXp(249);
	TestEqual(TEXT("249 XP is still level 1"), Progression->GetLevel(), 1);
	Progression->AddXp(1);
	TestEqual(TEXT("250 XP reaches level 2"), Progression->GetLevel(), 2);
	TestEqual(TEXT("The profile follows"), PlayerState->GetProfile().Level, 2);
	const int64 Before = Progression->GetTotalXp();
	Progression->AddXp(100, 500.f);
	TestEqual(TEXT("Bonuses are capped at 10%"), Progression->GetTotalXp(), Before + 110);
	Progression->AddXp(-1000);
	TestEqual(TEXT("XP never goes down"), Progression->GetTotalXp(), Before + 110);

	Progression->AddReputation(EDabdabaReputationAxis::Civic, 500);
	Progression->AddReputation(EDabdabaReputationAxis::Street, -500);
	TestEqual(TEXT("Civic stops at 100"), Progression->GetReputation(EDabdabaReputationAxis::Civic), 100);
	TestEqual(TEXT("Street stops at -100"), Progression->GetReputation(EDabdabaReputationAxis::Street), -100);

	for (int32 Index = 0; Index < 5000; ++Index)
	{
		Progression->AddSkillXp(EDabdabaSkill::Driving, 1000.f);
	}
	TestTrue(TEXT("A perk never exceeds 10%"), Progression->GetPerkPercent(EDabdabaSkill::Driving) <= 10.f);
	const TSharedRef<FJsonObject> Saved = Progression->SaveSkills();
	ADabdabaPlayerState* Second = Test.World->SpawnActor<ADabdabaPlayerState>();
	Second->GetProgression()->LoadSkills(*Saved);
	TestTrue(TEXT("Skills survive saving"), FMath::IsNearlyEqual(Second->GetProgression()->GetSkill(EDabdabaSkill::Driving), Progression->GetSkill(EDabdabaSkill::Driving), 0.01f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaStaminaTest, "Dabdaba.Character.Stamina", CharacterTestFlags)
bool FDabdabaStaminaTest::RunTest(const FString&)
{
	const UDabdabaCharacterSettings* Settings = GetDefault<UDabdabaCharacterSettings>();
	bool bExhausted = false;
	float Stamina = Settings->MaxStamina;
	float Seconds = 0.f;
	while (!bExhausted && Seconds < 600.f)
	{
		Stamina = UDabdabaCharacterMovementComponent::StepStamina(Stamina, Settings->MaxStamina, true, 1.f, 0.f, 0.1f, bExhausted);
		Seconds += 0.1f;
	}
	TestTrue(TEXT("Sprint lasts max / drain seconds"), FMath::IsNearlyEqual(Seconds, Settings->MaxStamina / Settings->SprintDrainPerSecond, 0.3f));
	Stamina = UDabdabaCharacterMovementComponent::StepStamina(Stamina, Settings->MaxStamina, false, 1.f, 0.f, 0.5f, bExhausted);
	TestTrue(TEXT("A short breath is not enough"), bExhausted);
	Stamina = UDabdabaCharacterMovementComponent::StepStamina(Stamina, Settings->MaxStamina, false, 1.f, 0.f, 5.f, bExhausted);
	TestFalse(TEXT("Rest is"), bExhausted);
	bool bOther = false;
	const float Trained = UDabdabaCharacterMovementComponent::StepStamina(50.f, 100.f, true, 1.f, 10.f, 1.f, bOther);
	const float Untrained = UDabdabaCharacterMovementComponent::StepStamina(50.f, 100.f, true, 1.f, 0.f, 1.f, bOther);
	TestTrue(TEXT("Fitness makes sprinting cheaper"), Trained > Untrained);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaAppearanceJsonTest, "Dabdaba.Character.AppearanceJson", CharacterTestFlags)
bool FDabdabaAppearanceJsonTest::RunTest(const FString&)
{
	FDabdabaAppearance In;
	In.FacePreset = 23;
	In.SkinTone = 11;
	In.BodyType = 3;
	In.HeightCm = 182.f;
	In.WeightKg = 74.f;
	In.Hair = TEXT("hair_test");
	In.Tattoos = {TEXT("tattoo_a"), TEXT("tattoo_b")};
	In.FaceSliders = {0.5f, -0.25f};
	In.SetClothing(EDabdabaClothingSlot::Top, TEXT("cloth_kurta"));
	const FDabdabaAppearance Out = UDabdabaAppearanceLibrary::FromJson(*UDabdabaAppearanceLibrary::ToJson(In));
	TestTrue(TEXT("The appearance survives JSON"), In == Out);
	TestEqual(TEXT("Clothing is in its slot"), Out.GetClothing(EDabdabaClothingSlot::Top), FName(TEXT("cloth_kurta")));

	const TSharedRef<FJsonObject> Junk = MakeShared<FJsonObject>();
	Junk->SetStringField(TEXT("hair"), FString::ChrN(5000, TEXT('x')));
	Junk->SetNumberField(TEXT("face_preset"), -4.0);
	const FDabdabaAppearance Safe = UDabdabaAppearanceLibrary::FromJson(*Junk);
	TestTrue(TEXT("An oversized id is dropped"), Safe.Hair.IsNone());
	TestEqual(TEXT("A negative preset becomes the first"), Safe.FacePreset, 0);
	TestEqual(TEXT("There are always eight slots"), Safe.Clothing.Num(), 8);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
