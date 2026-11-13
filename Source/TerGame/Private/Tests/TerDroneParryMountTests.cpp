#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "Combat/Component/TerPlayerCombatComponent.h"
#include "Engine/TargetPoint.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Player/Combat/Abilities/TerGameplayAbility_Guard.h"
#include "UObject/Package.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDroneParryMountTest, "Ter.Drone.ParryMountRecovery",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDroneParryMountTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT
	{
		UPackage* Package = World->GetPackage();
		World->DestroyWorld(false);
		Package->SetDirtyFlag(false);
	};
	ATargetPoint* Owner = World->SpawnActor<ATargetPoint>();
	UTerPlayerAbilitySystemComponent* ASC = NewObject<UTerPlayerAbilitySystemComponent>(Owner);
	ASC->RegisterComponent();
	ASC->InitAbilityActorInfo(Owner, Owner);
	UTerPlayerCombatComponent* Combat = NewObject<UTerPlayerCombatComponent>(Owner);
	Combat->RegisterComponent();
	Combat->InitializeWithAbilitySystem(ASC);
	UTerGameplayAbility_Guard* Guard = NewObject<UTerGameplayAbility_Guard>(Owner);
	Guard->SetCurrentActorInfo(FGameplayAbilitySpecHandle(), ASC->AbilityActorInfo.Get());
	Guard->ActiveCombat = Combat;
	Guard->bReleasing = true;
	TestFalse(TEXT("Ordinary guard recovery cannot bypass interaction restrictions"), Guard->CanCancelIntoRide());
	Guard->HandleCombatReaction(ETerCombatReaction::PerfectGuard, FVector::ForwardVector);
	TestTrue(TEXT("Successful parry recovery can be cancelled into a ride"), Guard->CanCancelIntoRide());
	Guard->bReleasing = false;
	TestFalse(TEXT("A finished parry does not grant a permanent mount cancel while idling in guard"), Guard->CanCancelIntoRide());
	Guard->bReleasing = true;
	Guard->HeavyKnockbackPhase = UTerGameplayAbility_Guard::EHeavyKnockbackPhase::Knockback;
	TestFalse(TEXT("Heavy guard knockback is not a parry cancel window"), Guard->CanCancelIntoRide());
	Guard->HeavyKnockbackPhase = UTerGameplayAbility_Guard::EHeavyKnockbackPhase::None;
	Guard->HandleCombatReaction(ETerCombatReaction::GuardHit, FVector::ForwardVector);
	TestFalse(TEXT("A normal guarded hit clears the previous parry permission"), Guard->CanCancelIntoRide());
	Guard->HandleCombatReaction(ETerCombatReaction::PerfectGuard, FVector::ForwardVector);
	Guard->HandleCombatReaction(ETerCombatReaction::PoiseBroken, FVector::ForwardVector);
	TestFalse(TEXT("Damage reactions clear the parry permission"), Guard->CanCancelIntoRide());
	return true;
}

#endif
