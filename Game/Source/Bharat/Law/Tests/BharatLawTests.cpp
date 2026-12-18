// Copyright [Working title]. All rights reserved.

#include "Law/Tests/BharatLawTestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/BoxComponent.h"
#include "Law/BharatArrestComponent.h"
#include "Law/BharatHeistSubsystem.h"
#include "Law/BharatLawSubsystem.h"
#include "Law/BharatLawTypes.h"
#include "Law/BharatSafeZoneVolume.h"
#include "Law/BharatWantedComponent.h"

using namespace BharatLawTest;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatWantedLevelsTest, "Bharat.Law.WantedLevels", Flags)
bool FBharatWantedLevelsTest::RunTest(const FString&)
{
	FTestWorld Test;
	ABharatCharacter* Suspect = Test.SpawnCharacter(FVector::ZeroVector);
	UBharatWantedComponent* Wanted = FTestWorld::Give<UBharatWantedComponent>(Suspect);
	const UBharatLawSubsystem* Law = Test.World->GetSubsystem<UBharatLawSubsystem>();

	TestEqual(TEXT("Starts clean"), Law->GetFirLevel(Suspect), 0);
	Wanted->ApplyCrime(TEXT("minor_theft"), 1);
	TestEqual(TEXT("A small crime is level 1"), Law->GetFirLevel(Suspect), 1);
	Wanted->ApplyCrime(TEXT("armed_robbery_shop"), 3);
	TestEqual(TEXT("A robbery is level 3"), Law->GetFirLevel(Suspect), 3);
	Wanted->ApplyCrime(TEXT("minor_theft"), 1);
	TestEqual(TEXT("A smaller crime never lowers the level"), Law->GetFirLevel(Suspect), 3);
	Wanted->ApplyCrime(TEXT("heist"), 5);
	TestEqual(TEXT("The level-4 cap holds until a server event raises it"), Law->GetFirLevel(Suspect), 4);
	TestEqual(TEXT("Every crime is a charge"), Wanted->GetActiveCharges().Num(), 4);
	Wanted->ClearWanted();
	TestEqual(TEXT("Clearing resets the level"), Law->GetFirLevel(Suspect), 0);
	TestEqual(TEXT("And the charges"), Wanted->GetActiveCharges().Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatFirTableTest, "Bharat.Law.FirTableConversion", Flags)
bool FBharatFirTableTest::RunTest(const FString&)
{
	FBharatFirLevelRow Row;
	Row.Level = 3;
	Row.NpcUnits = 3;
	const bharat::rules::FFirLevelTable Table = BharatLaw::ToFirTable({&Row});
	const bharat::rules::FFirLevelRule* Rule = bharat::rules::FindFirLevel(Table, 3);
	if (!TestTrue(TEXT("The level is found"), Rule != nullptr))
	{
		return false;
	}
	TestEqual(TEXT("NPC units"), Rule->NpcUnits, 3);
	TestTrue(TEXT("An unknown level has no rule"), bharat::rules::FindFirLevel(Table, 9) == nullptr);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatSafeZoneTest, "Bharat.Law.SafeZonesAndDamagePolicy", Flags)
bool FBharatSafeZoneTest::RunTest(const FString&)
{
	FTestWorld Test;
	UBharatLawSubsystem* Law = Test.World->GetSubsystem<UBharatLawSubsystem>();
	ABharatCharacter* Attacker = Test.SpawnCharacter(FVector(5000.0, 0.0, 0.0));
	ABharatCharacter* Victim = Test.SpawnCharacter(FVector(5200.0, 0.0, 0.0));
	TestTrue(TEXT("In the open a hit counts"), Law->CanPlayerHarm(Attacker, Victim));

	ABharatSafeZoneVolume* Zone = Test.World->SpawnActor<ABharatSafeZoneVolume>(FVector::ZeroVector, FRotator::ZeroRotator);
	Zone->GetBox()->SetBoxExtent(FVector(1000.0, 1000.0, 1000.0));
	TestTrue(TEXT("The centre is safe"), Law->IsInSafeZone(FVector::ZeroVector));
	TestFalse(TEXT("The street outside is not"), Law->IsInSafeZone(FVector(5000.0, 0.0, 0.0)));

	Victim->SetActorLocation(FVector::ZeroVector);
	TestFalse(TEXT("Nobody is hurt inside"), Law->CanPlayerHarm(Attacker, Victim));
	TestFalse(TEXT("And nobody shoots out"), Law->CanPlayerHarm(Victim, Attacker));
	Victim->SetActorLocation(FVector(5200.0, 0.0, 0.0));

	FBharatDamageEvent Hit;
	Hit.Damage = 10.f;
	const float Before = Victim->GetHealth();
	Victim->SetCanBeDamaged(false);
	TestFalse(TEXT("CanBeDamaged off refuses the hit"), Law->DealDamage(Attacker, Victim, Hit));
	TestEqual(TEXT("And leaves the health alone"), Victim->GetHealth(), Before);
	Victim->SetCanBeDamaged(true);
	TestTrue(TEXT("Otherwise the hit lands"), Law->DealDamage(Attacker, Victim, Hit));
	TestTrue(TEXT("And costs health"), Victim->GetHealth() < Before);
	TestFalse(TEXT("No victim, no harm"), Law->CanPlayerHarm(Attacker, nullptr));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatArrestFlowTest, "Bharat.Law.ArrestFlow", Flags)
bool FBharatArrestFlowTest::RunTest(const FString&)
{
	FTestWorld Test;
	ABharatCharacter* Officer = Test.SpawnCharacter(FVector::ZeroVector);
	ABharatCharacter* Suspect = Test.SpawnCharacter(FVector(120.0, 0.0, 0.0));
	UBharatArrestComponent* Police = FTestWorld::Give<UBharatArrestComponent>(Officer);
	const UBharatArrestComponent* Arrested = FTestWorld::Give<UBharatArrestComponent>(Suspect);
	UBharatWantedComponent* Wanted = FTestWorld::Give<UBharatWantedComponent>(Suspect);

	TestTrue(TEXT("A civilian cannot arrest"), Police->CanArrest(Suspect) == EBharatArrestBlock::NotPolice);
	Police->SetNpcPolice(true);
	TestTrue(TEXT("No FIR, no arrest"), Police->CanArrest(Suspect) == EBharatArrestBlock::NotWanted);
	Wanted->ApplyCrime(TEXT("assault"), 2);
	Suspect->SetActorLocation(FVector(2000.0, 0.0, 0.0));
	TestTrue(TEXT("Too far away"), Police->AuthorityStartCuff(Suspect) == EBharatArrestBlock::OutOfRange);
	Suspect->SetActorLocation(FVector(120.0, 0.0, 0.0));
	TestTrue(TEXT("Booking needs cuffs"), Police->AuthorityBook(Suspect) == EBharatArrestBlock::NotCuffed);
	TestTrue(TEXT("Cuffing starts"), Police->AuthorityStartCuff(Suspect) == EBharatArrestBlock::None);
	TestFalse(TEXT("But takes a moment"), Arrested->IsCuffed());
	TestTrue(TEXT("One arrest at a time"), Police->AuthorityStartCuff(Suspect) == EBharatArrestBlock::Busy);
	Test.Tick(3.5f);
	TestTrue(TEXT("Cuffed"), Arrested->IsCuffed());
	TestTrue(TEXT("Booking needs a lock-up"), Police->AuthorityBook(Suspect) == EBharatArrestBlock::NotAtLockup);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatHeistPlanTest, "Bharat.Heist.NeedsContentAndCrew", Flags)
bool FBharatHeistPlanTest::RunTest(const FString&)
{
	FTestWorld Test;
	UBharatHeistSubsystem* Heists = Test.World->GetSubsystem<UBharatHeistSubsystem>();
	ABharatCharacter* Leader = Test.SpawnCharacter(FVector::ZeroVector);
	// Without the Heists table there is nothing to plan, and nothing may start or crash.
	Heists->PlanHeist(Leader, TEXT("heist_jeweller"));
	Heists->StartHeist(Leader);
	Heists->RemoveMember(Leader);
	TestFalse(TEXT("No heist runs"), Heists->IsHeistRunning(TEXT("heist_jeweller")));
	TestTrue(TEXT("The vault takes time"), Heists->GetStageSeconds(TEXT("vault")) > 0.f);
	TestEqual(TEXT("The getaway has no hold timer"), Heists->GetStageSeconds(TEXT("getaway")), 0.f);
	return true;
}

#endif
