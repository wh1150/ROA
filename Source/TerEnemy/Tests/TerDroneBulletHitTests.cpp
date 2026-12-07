#if WITH_DEV_AUTOMATION_TESTS

#include "Character/TerStrafeDrone.h"
#include "Combat/Component/TerPlayerCombatComponent.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDroneBulletHitBudgetTest, "Ter.Drone.BulletHitBudget",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDroneBulletHitBudgetTest::RunTest(const FString& Parameters)
{
	FTerDamageResolution Guard;
	Guard.DefenseResult = ETerDamageDefenseResult::Guarded;
	Guard.HealthDamage = 1.0f; // Guard chip damage must not end the attack.
	FTerDamageResolution Parry;
	Parry.DefenseResult = ETerDamageDefenseResult::PerfectGuard;
	FTerDamageResolution Hit;
	Hit.RegenerativeArmorDamage = 2.0f;
	FTerDamageResolution Dodge;
	Dodge.DefenseResult = ETerDamageDefenseResult::Dodged;
	auto Contact = [](ATerStrafeDrone::FPlayerBulletHitState& State, const FTerDamageResolution& Resolution)
	{
		if (!State.CanHit()) return false;
		++State.ContactCount;
		State.RecordResolution(Resolution);
		return true;
	};
	ATerStrafeDrone::FPlayerBulletHitState State;
	for (int32 Index = 0; Index < 5; ++Index)
	{
		TestTrue(TEXT("First five guards resolve"), Contact(State, Guard));
	}
	TestFalse(TEXT("Sixth guard is ignored"), Contact(State, Guard));
	State = {};
	TestTrue(TEXT("First parry resolves"), Contact(State, Parry));
	TestTrue(TEXT("Guard between parries resolves"), Contact(State, Guard));
	TestTrue(TEXT("Second parry resolves"), Contact(State, Parry));
	TestTrue(TEXT("Third parry resolves"), Contact(State, Parry));
	TestFalse(TEXT("Three cumulative parries suppress later hits"), Contact(State, Hit));
	State = {};
	for (int32 Index = 0; Index < 4; ++Index) Contact(State, Guard);
	TestTrue(TEXT("The fifth contact can start a perfect guard sequence"), Contact(State, Parry));
	TestTrue(TEXT("A late first parry still reserves a second parry"), Contact(State, Parry));
	TestTrue(TEXT("A late first parry still reserves a third parry"), Contact(State, Parry));
	TestFalse(TEXT("Three parries still close the extended budget"), Contact(State, Hit));
	State = {};
	Contact(State, Guard);
	Contact(State, Parry);
	TestTrue(TEXT("Unguarded shield hit during a defense sequence resolves"), Contact(State, Hit));
	TestFalse(TEXT("Guard after being hit cannot reopen the attack"), Contact(State, Guard));
	TestFalse(TEXT("Parry after being hit cannot reopen the attack"), Contact(State, Parry));
	State = {};
	Contact(State, Hit);
	TestFalse(TEXT("First unguarded hit suppresses subsequent damage"), Contact(State, Hit));
	State = {};
	Contact(State, Dodge);
	TestTrue(TEXT("Dodging does not latch an actual hit"), State.CanHit());
	Contact(State, FTerDamageResolution());
	TestTrue(TEXT("No applied damage does not latch an actual hit"), State.CanHit());
	State = {};
	TestTrue(TEXT("A new attack restores its budget"), State.CanHit());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDroneBulletPushTest, "Ter.Drone.BulletPush",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDroneBulletPushTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ACharacter* Character = World->SpawnActor<ACharacter>();
	UTerPlayerCombatComponent* Combat = NewObject<UTerPlayerCombatComponent>(Character);
	Combat->RegisterComponent();
	UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
	FTerGameplayEffectContext Context;
	FTerCombatHitData Data;
	Data.SetAttackDirection(FVector(1.0f, 0.0f, -1.0f));
	FTerDamageResolution Resolution;
	Resolution.RegenerativeArmorDamage = 2.0f;
	for (FName HitId : { FName(TEXT("DroneMinigun")), FName(TEXT("DroneAimedBurst")) })
	{
		Data.SetHitId(HitId);
		for (ETerDamageDefenseResult Defense : { ETerDamageDefenseResult::Guarded, ETerDamageDefenseResult::PerfectGuard,
			ETerDamageDefenseResult::Dodged })
		{
			Resolution.DefenseResult = Defense;
			Combat->ApplyChargeHitFeedback(Context, Data, Resolution);
			TestFalse(TEXT("Defense produces no drone knockback"), Movement->GetRootMotionSource(TEXT("ChargePush")).IsValid());
		}
		Resolution.DefenseResult = ETerDamageDefenseResult::None;
		Combat->ApplyChargeHitFeedback(Context, Data, Resolution);
		TSharedPtr<FRootMotionSource> Source = Movement->GetRootMotionSource(TEXT("ChargePush"));
		if (TestTrue(TEXT("Unguarded drone hit creates knockback without a character attacker"), Source.IsValid()))
		{
			const auto Push = StaticCastSharedPtr<FRootMotionSource_ConstantForce>(Source);
			TestTrue(TEXT("Push is strong and horizontal"), Push->Force.Equals(FVector(900.0f, 0.0f, 0.0f)));
			TestEqual(TEXT("Push lasts a quarter second"), Push->Duration, 0.25f);
		}
		Combat->StopChargePush();
		// RemoveRootMotionSource marks removal; the isolated world does not tick movement cleanup.
		Movement->CurrentRootMotion.Clear();
		Resolution.bKilled = true;
		Combat->ApplyChargeHitFeedback(Context, Data, Resolution);
		TestFalse(TEXT("Death does not launch the corpse"), Movement->GetRootMotionSource(TEXT("ChargePush")).IsValid());
		Resolution.bKilled = false;
	}
	Combat->StopChargePush();
	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerSilkTrapSpiderMeleePushTest, "Ter.SilkTrap.SpiderMeleePush",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerSilkTrapSpiderMeleePushTest::RunTest(const FString& Parameters)
{
	// A melee spider hit staggers Elly back; guarding, dodging or dying does not.
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ACharacter* Character = World->SpawnActor<ACharacter>();
	UTerPlayerCombatComponent* Combat = NewObject<UTerPlayerCombatComponent>(Character);
	Combat->RegisterComponent();
	UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
	FTerGameplayEffectContext Context;
	FTerCombatHitData Data;
	Data.SetHitId(TEXT("SilkTrapSpiderMelee"));
	Data.SetAttackDirection(FVector(0.0f, 1.0f, 0.2f));
	FTerDamageResolution Resolution;
	Resolution.HealthDamage = 7.0f;
	for (ETerDamageDefenseResult Defense : { ETerDamageDefenseResult::Guarded, ETerDamageDefenseResult::PerfectGuard,
		ETerDamageDefenseResult::Dodged })
	{
		Resolution.DefenseResult = Defense;
		Combat->ApplyChargeHitFeedback(Context, Data, Resolution);
		TestFalse(TEXT("A defended spider hit does not push"), Movement->GetRootMotionSource(TEXT("ChargePush")).IsValid());
	}
	Resolution.DefenseResult = ETerDamageDefenseResult::None;
	Combat->ApplyChargeHitFeedback(Context, Data, Resolution);
	TSharedPtr<FRootMotionSource> Source = Movement->GetRootMotionSource(TEXT("ChargePush"));
	if (TestTrue(TEXT("An unguarded spider hit pushes Elly back"), Source.IsValid()))
	{
		const auto Push = StaticCastSharedPtr<FRootMotionSource_ConstantForce>(Source);
		TestTrue(TEXT("The spider push is horizontal along the attack"), Push->Force.Equals(FVector(0.0f, 700.0f, 0.0f)));
		TestEqual(TEXT("The spider push lasts a quarter second"), Push->Duration, 0.25f);
	}
	Combat->StopChargePush();
	Movement->CurrentRootMotion.Clear();
	Resolution.bKilled = true;
	Combat->ApplyChargeHitFeedback(Context, Data, Resolution);
	TestFalse(TEXT("A killing spider hit does not launch the corpse"), Movement->GetRootMotionSource(TEXT("ChargePush")).IsValid());
	Combat->StopChargePush();
	World->DestroyWorld(false);
	return true;
}

#endif
