// Copyright Bharat project. All rights reserved.

#include "Character/BharatAppearance.h"
#include "Character/BharatCharacter.h"
#include "Character/BharatCharacterMovementComponent.h"
#include "Character/BharatCharacterSettings.h"
#include "Character/BharatInjuryComponent.h"
#include "Character/BharatNeedsComponent.h"
#include "Character/BharatProgressionComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Net/BharatPlayerState.h"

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
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("BharatCharacterTest"));
			FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
			Context.SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			World->SetBegunPlay(true);
			FActorSpawnParameters Parameters;
			Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Character = World->SpawnActor<ABharatCharacter>(FVector::ZeroVector, FRotator::ZeroRotator, Parameters);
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
		ABharatCharacter* Character = nullptr;
	};

	FBharatDamageEvent MakeHit(EBharatBodyPart Part, float Damage, float Bleed, float Fracture)
	{
		FBharatDamageEvent Event;
		Event.BodyPart = Part;
		Event.Damage = Damage;
		Event.BleedChance = Bleed;
		Event.FractureChance = Fracture;
		return Event;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatNeedsComponentTest, "Bharat.Needs.DrainEffectsAndSave", CharacterTestFlags)
bool FBharatNeedsComponentTest::RunTest(const FString&)
{
	FCharacterTestWorld Test;
	UBharatNeedsComponent* Needs = Test.Character->GetNeeds();
	Needs->AdvanceNeeds(3600.0);
	TestTrue(TEXT("Hunger is half after one of its two hours"), FMath::IsNearlyEqual(Needs->GetNeed(EBharatNeed::Hunger), 50.f, 1.f));
	TestTrue(TEXT("Energy drops slower than hunger"), Needs->GetNeed(EBharatNeed::Energy) > Needs->GetNeed(EBharatNeed::Hunger));
	TestTrue(TEXT("Thirst drops faster than hunger"), Needs->GetNeed(EBharatNeed::Thirst) < Needs->GetNeed(EBharatNeed::Hunger));

	const TSharedRef<FJsonObject> Saved = Needs->SaveState();
	Needs->SetNeed(EBharatNeed::Hygiene, 0.f);
	TestTrue(TEXT("NPCs react to an unwashed character"), Needs->DoNpcsReact());
	TestTrue(TEXT("And the job counter refuses"), Needs->IsRefusedForWork());
	Needs->AddToNeeds(0.f, 0.f, 0.f, 100.f);
	TestFalse(TEXT("A wash fixes it"), Needs->DoNpcsReact());

	Needs->SetNeed(EBharatNeed::Hunger, 100.f);
	Needs->LoadState(*Saved);
	TestTrue(TEXT("Saved hunger comes back"), FMath::IsNearlyEqual(Needs->GetNeed(EBharatNeed::Hunger), 50.f, 1.f));

	Needs->StartSleeping();
	const float Before = Needs->GetNeed(EBharatNeed::Energy);
	Needs->AdvanceNeeds(60.0);
	TestTrue(TEXT("Sleep restores energy"), Needs->GetNeed(EBharatNeed::Energy) > Before);
	Test.Character->ApplyBodyDamage(MakeHit(EBharatBodyPart::Torso, 1.f, 0.f, 0.f));
	TestFalse(TEXT("A hit wakes the sleeper"), Needs->IsSleeping());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatInjuryComponentTest, "Bharat.Injury.HitsBleedingAndFractures", CharacterTestFlags)
bool FBharatInjuryComponentTest::RunTest(const FString&)
{
	FCharacterTestWorld Test;
	ABharatCharacter& Character = *Test.Character;
	UBharatInjuryComponent* Injuries = Character.GetInjuries();
	TestEqual(TEXT("Full health at the start"), Character.GetHealth(), Character.GetMaxHealth());

	Character.ApplyBodyDamage(MakeHit(EBharatBodyPart::LeftLeg, 20.f, 1.f, 1.f));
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

	Character.ApplyBodyDamage(MakeHit(EBharatBodyPart::Torso, -50.f, 0.f, 0.f));
	TestEqual(TEXT("Negative damage is refused"), Character.GetHealth(), Stopped);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatDownedTest, "Bharat.Injury.DownedReviveAndHospital", CharacterTestFlags)
bool FBharatDownedTest::RunTest(const FString&)
{
	FCharacterTestWorld Test;
	ABharatCharacter& Character = *Test.Character;
	UBharatInjuryComponent* Injuries = Character.GetInjuries();

	Character.ApplyBodyDamage(MakeHit(EBharatBodyPart::Torso, 500.f, 0.f, 0.f));
	TestTrue(TEXT("Zero health collapses"), Character.IsDowned());
	TestTrue(TEXT("The window is five minutes"), Injuries->GetDownedSecondsLeft() >= 298 && Injuries->GetDownedSecondsLeft() <= 300);
	TestFalse(TEXT("Giving up is not possible at once"), Injuries->CanChooseHospital());
	TestEqual(TEXT("A collapsed character cannot move"), Character.GetBharatMovement()->GetMaxSpeed(), 0.f);
	TestTrue(TEXT("Leaving now means waking in hospital"), Injuries->NeedsHospitalOnJoin());

	Injuries->Revive();
	TestFalse(TEXT("A medic brings them back"), Character.IsDowned());
	TestTrue(TEXT("With some health"), Character.GetHealth() > 0.f && Character.GetHealth() < Character.GetMaxHealth());

	Character.ApplyBodyDamage(MakeHit(EBharatBodyPart::Torso, 500.f, 1.f, 0.f));
	TestTrue(TEXT("Down again"), Character.IsDowned());
	Injuries->ServerCallAmbulance_Implementation();
	TestTrue(TEXT("The ambulance is on its way"), Injuries->IsAmbulanceOnTheWay());
	Test.Tick(80.f);
	TestFalse(TEXT("It brings the patient to hospital"), Character.IsDowned());
	TestFalse(TEXT("Without memory loss"), Injuries->IsMemoryLossActive());
	TestFalse(TEXT("The wound is treated"), Injuries->IsBleeding());
	TestEqual(TEXT("Health is restored"), Character.GetHealth(), Character.GetMaxHealth());

	Character.ApplyBodyDamage(MakeHit(EBharatBodyPart::Torso, 500.f, 0.f, 0.f));
	Test.Tick(305.f);
	TestFalse(TEXT("Nobody came: the patient wakes after the window"), Character.IsDowned());
	TestTrue(TEXT("With memory loss"), Injuries->IsMemoryLossActive());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatProtectedCharacterTest, "Bharat.Injury.ProtectedCharactersTakeNoDamage", CharacterTestFlags)
bool FBharatProtectedCharacterTest::RunTest(const FString&)
{
	FCharacterTestWorld Test;
	ABharatCharacter& Character = *Test.Character;
	Character.SetCanBeDamaged(false);
	Character.ApplyBodyDamage(MakeHit(EBharatBodyPart::Head, 500.f, 1.f, 1.f));
	Character.GetInjuries()->ApplyBodyDamage(MakeHit(EBharatBodyPart::LeftLeg, 50.f, 1.f, 1.f));
	Character.GetInjuries()->ApplyCrashInjuries(120.f, false);
	Character.GetInjuries()->ApplyHealthLoss(50.f);
	TestEqual(TEXT("A protected character keeps full health"), Character.GetHealth(), Character.GetMaxHealth());
	TestFalse(TEXT("Does not bleed"), Character.GetInjuries()->IsBleeding());
	TestFalse(TEXT("Breaks nothing"), Character.GetInjuries()->HasFracturedLeg());
	TestFalse(TEXT("And does not collapse"), Character.IsDowned());

	Character.SetCanBeDamaged(true);
	Character.ApplyBodyDamage(MakeHit(EBharatBodyPart::Torso, 20.f, 0.f, 0.f));
	TestTrue(TEXT("Without protection the same call hurts"), Character.GetHealth() < Character.GetMaxHealth());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatCrashInjuryTest, "Bharat.Injury.CrashBeltHelps", CharacterTestFlags)
bool FBharatCrashInjuryTest::RunTest(const FString&)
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatProgressionComponentTest, "Bharat.Progression.XpSkillsReputation", CharacterTestFlags)
bool FBharatProgressionComponentTest::RunTest(const FString&)
{
	FCharacterTestWorld Test;
	ABharatPlayerState* PlayerState = Test.World->SpawnActor<ABharatPlayerState>();
	UBharatProgressionComponent* Progression = PlayerState->GetProgression();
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

	Progression->AddReputation(EBharatReputationAxis::Civic, 500);
	Progression->AddReputation(EBharatReputationAxis::Street, -500);
	TestEqual(TEXT("Civic stops at 100"), Progression->GetReputation(EBharatReputationAxis::Civic), 100);
	TestEqual(TEXT("Street stops at -100"), Progression->GetReputation(EBharatReputationAxis::Street), -100);

	for (int32 Index = 0; Index < 5000; ++Index)
	{
		Progression->AddSkillXp(EBharatSkill::Driving, 1000.f);
	}
	TestTrue(TEXT("A perk never exceeds 10%"), Progression->GetPerkPercent(EBharatSkill::Driving) <= 10.f);
	const TSharedRef<FJsonObject> Saved = Progression->SaveSkills();
	ABharatPlayerState* Second = Test.World->SpawnActor<ABharatPlayerState>();
	Second->GetProgression()->LoadSkills(*Saved);
	TestTrue(TEXT("Skills survive saving"), FMath::IsNearlyEqual(Second->GetProgression()->GetSkill(EBharatSkill::Driving), Progression->GetSkill(EBharatSkill::Driving), 0.01f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatStaminaTest, "Bharat.Character.Stamina", CharacterTestFlags)
bool FBharatStaminaTest::RunTest(const FString&)
{
	const UBharatCharacterSettings* Settings = GetDefault<UBharatCharacterSettings>();
	bool bExhausted = false;
	float Stamina = Settings->MaxStamina;
	float Seconds = 0.f;
	while (!bExhausted && Seconds < 600.f)
	{
		Stamina = UBharatCharacterMovementComponent::StepStamina(Stamina, Settings->MaxStamina, true, 1.f, 0.f, 0.1f, bExhausted);
		Seconds += 0.1f;
	}
	TestTrue(TEXT("Sprint lasts max / drain seconds"), FMath::IsNearlyEqual(Seconds, Settings->MaxStamina / Settings->SprintDrainPerSecond, 0.3f));
	Stamina = UBharatCharacterMovementComponent::StepStamina(Stamina, Settings->MaxStamina, false, 1.f, 0.f, 0.5f, bExhausted);
	TestTrue(TEXT("A short breath is not enough"), bExhausted);
	Stamina = UBharatCharacterMovementComponent::StepStamina(Stamina, Settings->MaxStamina, false, 1.f, 0.f, 5.f, bExhausted);
	TestFalse(TEXT("Rest is"), bExhausted);
	bool bOther = false;
	const float Trained = UBharatCharacterMovementComponent::StepStamina(50.f, 100.f, true, 1.f, 10.f, 1.f, bOther);
	const float Untrained = UBharatCharacterMovementComponent::StepStamina(50.f, 100.f, true, 1.f, 0.f, 1.f, bOther);
	TestTrue(TEXT("Fitness makes sprinting cheaper"), Trained > Untrained);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatAppearanceJsonTest, "Bharat.Character.AppearanceJson", CharacterTestFlags)
bool FBharatAppearanceJsonTest::RunTest(const FString&)
{
	FBharatAppearance In;
	In.FacePreset = 23;
	In.SkinTone = 11;
	In.BodyType = 3;
	In.HeightCm = 182.f;
	In.WeightKg = 74.f;
	In.Hair = TEXT("hair_test");
	In.Tattoos = {TEXT("tattoo_a"), TEXT("tattoo_b")};
	In.FaceSliders = {0.5f, -0.25f};
	In.SetClothing(EBharatClothingSlot::Top, TEXT("cloth_kurta"));
	const FBharatAppearance Out = UBharatAppearanceLibrary::FromJson(*UBharatAppearanceLibrary::ToJson(In));
	TestTrue(TEXT("The appearance survives JSON"), In == Out);
	TestEqual(TEXT("Clothing is in its slot"), Out.GetClothing(EBharatClothingSlot::Top), FName(TEXT("cloth_kurta")));

	const TSharedRef<FJsonObject> Junk = MakeShared<FJsonObject>();
	Junk->SetStringField(TEXT("hair"), FString::ChrN(5000, TEXT('x')));
	Junk->SetNumberField(TEXT("face_preset"), -4.0);
	const FBharatAppearance Safe = UBharatAppearanceLibrary::FromJson(*Junk);
	TestTrue(TEXT("An oversized id is dropped"), Safe.Hair.IsNone());
	TestEqual(TEXT("A negative preset becomes the first"), Safe.FacePreset, 0);
	TestEqual(TEXT("There are always eight slots"), Safe.Clothing.Num(), 8);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
