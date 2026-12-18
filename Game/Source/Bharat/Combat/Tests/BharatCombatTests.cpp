// Copyright [Working title]. All rights reserved.

#include "Law/Tests/BharatLawTestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Combat/BharatCombatComponent.h"
#include "Combat/BharatLagCompensationComponent.h"
#include "Components/BoxComponent.h"
#include "Law/BharatSafeZoneVolume.h"

using BharatLawTest::FTestWorld;

namespace
{
	bharat::rules::FFirearmStats MakeTestPistol()
	{
		bharat::rules::FFirearmStats Stats;
		Stats.Damage = 20.0;
		Stats.EffectiveRangeM = 50.0;
		Stats.MaxRangeM = 100.0;
		Stats.FalloffStartM = 25.0;
		return Stats;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatHitApplyTest, "Bharat.Combat.HitsRespectProtection", BharatLawTest::Flags)
bool FBharatHitApplyTest::RunTest(const FString&)
{
	FTestWorld Test;
	ABharatCharacter* Shooter = Test.SpawnCharacter(FVector(5000.0, 0.0, 0.0));
	ABharatCharacter* Target = Test.SpawnCharacter(FVector(6000.0, 0.0, 0.0));
	const bharat::rules::FFirearmStats Pistol = MakeTestPistol();
	const auto Shoot = [&]()
	{
		UBharatCombatComponent::ApplyFirearmHit(Shooter, Target, TEXT("pistol_service"), Pistol, 10.0, bharat::rules::EBodyRegion::Torso, false, 1.0, Target->GetActorLocation());
	};

	const float Full = Target->GetHealth();
	ABharatSafeZoneVolume* Zone = Test.World->SpawnActor<ABharatSafeZoneVolume>(Target->GetActorLocation(), FRotator::ZeroRotator);
	Zone->GetBox()->SetBoxExtent(FVector(300.0, 300.0, 300.0));
	Shoot();
	TestEqual(TEXT("A bullet into a safe zone does nothing"), Target->GetHealth(), Full);
	Zone->Destroy();

	Target->SetCanBeDamaged(false);
	Shoot();
	TestEqual(TEXT("Nor into an actor that cannot be damaged"), Target->GetHealth(), Full);
	Target->SetCanBeDamaged(true);
	Shoot();
	TestTrue(TEXT("Otherwise it hurts"), Target->GetHealth() < Full);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatShotValidationTest, "Bharat.Combat.ShotsWithoutAWeaponAreRefused", BharatLawTest::Flags)
bool FBharatShotValidationTest::RunTest(const FString&)
{
	FTestWorld Test;
	ABharatCharacter* Shooter = Test.SpawnCharacter(FVector::ZeroVector);
	UBharatCombatComponent* Combat = FTestWorld::Give<UBharatCombatComponent>(Shooter);
	TestFalse(TEXT("A weapon the player does not own cannot be drawn"), Combat->AuthorityDraw(TEXT("carbine_police")));
	TestFalse(TEXT("Nothing is drawn"), Combat->HasFirearmDrawn());
	const bharat::rules::EShotVerdict Verdict = Combat->AuthorityFire(FVector::ZeroVector, FVector::ForwardVector, 0.0, false);
	TestTrue(TEXT("A forged fire request is refused"), Verdict != bharat::rules::EShotVerdict::Accepted);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatRewindTest, "Bharat.Combat.LagCompensationRewinds", BharatLawTest::Flags)
bool FBharatRewindTest::RunTest(const FString&)
{
	FTestWorld Test;
	ABharatCharacter* Runner = Test.SpawnCharacter(FVector::ZeroVector);
	UBharatLagCompensationComponent* History = FTestWorld::Give<UBharatLagCompensationComponent>(Runner);
	History->RecordSample(100.0, FVector::ZeroVector, 0.f);
	History->RecordSample(100.2, FVector(100.0, 0.0, 0.0), 0.f);
	FVector Center;
	float Yaw = 0.f;
	TestTrue(TEXT("There is history"), History->GetRewoundCapsuleCenter(100.1, Center, Yaw));
	TestTrue(TEXT("Halfway in time is halfway in space"), FMath::IsNearlyEqual(Center.X, 50.0, 1.0));
	return true;
}

#endif
