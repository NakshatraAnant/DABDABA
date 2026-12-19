// Copyright DABDABA. All rights reserved.

#include "Law/Tests/DabdabaLawTestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Combat/DabdabaCombatComponent.h"
#include "Combat/DabdabaLagCompensationComponent.h"
#include "Components/BoxComponent.h"
#include "Law/DabdabaSafeZoneVolume.h"

using DabdabaLawTest::FTestWorld;

namespace
{
	dabdaba::rules::FFirearmStats MakeTestPistol()
	{
		dabdaba::rules::FFirearmStats Stats;
		Stats.Damage = 20.0;
		Stats.EffectiveRangeM = 50.0;
		Stats.MaxRangeM = 100.0;
		Stats.FalloffStartM = 25.0;
		return Stats;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaHitApplyTest, "Dabdaba.Combat.HitsRespectProtection", DabdabaLawTest::Flags)
bool FDabdabaHitApplyTest::RunTest(const FString&)
{
	FTestWorld Test;
	ADabdabaCharacter* Shooter = Test.SpawnCharacter(FVector(5000.0, 0.0, 0.0));
	ADabdabaCharacter* Target = Test.SpawnCharacter(FVector(6000.0, 0.0, 0.0));
	const dabdaba::rules::FFirearmStats Pistol = MakeTestPistol();
	const auto Shoot = [&]()
	{
		UDabdabaCombatComponent::ApplyFirearmHit(Shooter, Target, TEXT("pistol_service"), Pistol, 10.0, dabdaba::rules::EBodyRegion::Torso, false, 1.0, Target->GetActorLocation());
	};

	const float Full = Target->GetHealth();
	ADabdabaSafeZoneVolume* Zone = Test.World->SpawnActor<ADabdabaSafeZoneVolume>(Target->GetActorLocation(), FRotator::ZeroRotator);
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaShotValidationTest, "Dabdaba.Combat.ShotsWithoutAWeaponAreRefused", DabdabaLawTest::Flags)
bool FDabdabaShotValidationTest::RunTest(const FString&)
{
	FTestWorld Test;
	ADabdabaCharacter* Shooter = Test.SpawnCharacter(FVector::ZeroVector);
	UDabdabaCombatComponent* Combat = FTestWorld::Give<UDabdabaCombatComponent>(Shooter);
	TestFalse(TEXT("A weapon the player does not own cannot be drawn"), Combat->AuthorityDraw(TEXT("carbine_police")));
	TestFalse(TEXT("Nothing is drawn"), Combat->HasFirearmDrawn());
	const dabdaba::rules::EShotVerdict Verdict = Combat->AuthorityFire(FVector::ZeroVector, FVector::ForwardVector, 0.0, false);
	TestTrue(TEXT("A forged fire request is refused"), Verdict != dabdaba::rules::EShotVerdict::Accepted);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaRewindTest, "Dabdaba.Combat.LagCompensationRewinds", DabdabaLawTest::Flags)
bool FDabdabaRewindTest::RunTest(const FString&)
{
	FTestWorld Test;
	ADabdabaCharacter* Runner = Test.SpawnCharacter(FVector::ZeroVector);
	UDabdabaLagCompensationComponent* History = FTestWorld::Give<UDabdabaLagCompensationComponent>(Runner);
	History->RecordSample(100.0, FVector::ZeroVector, 0.f);
	History->RecordSample(100.2, FVector(100.0, 0.0, 0.0), 0.f);
	FVector Center;
	float Yaw = 0.f;
	TestTrue(TEXT("There is history"), History->GetRewoundCapsuleCenter(100.1, Center, Yaw));
	TestTrue(TEXT("Halfway in time is halfway in space"), FMath::IsNearlyEqual(Center.X, 50.0, 1.0));
	return true;
}

#endif
