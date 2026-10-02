#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Boss/BossAIController.h"
#include "Boss/Crunch/CrunchBossCharacter.h"
#include "Boss/BossDebugPatternAbility.h"
#include "Boss/BossPatternSelectorComponent.h"
#include "AbilitySystemComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBossFacingTest, "Ter.Boss.AttackFacing",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// TimerManager는 엔진 프레임당 한 번만 Tick한다. 실제 프레임을 나눠 완료를 검증한다.
class FWaitForBossDebugPattern : public IAutomationLatentCommand
{
public:
	FWaitForBossDebugPattern(FAutomationTestBase* InTest, UWorld* InWorld, ACrunchBossCharacter* InBoss,
		ABossAIController* InController, FGameplayAbilitySpecHandle InHandle, bool bInOriginalOrient)
		: Test(InTest), World(InWorld), Boss(InBoss), Controller(InController), Handle(InHandle), bOriginalOrient(bInOriginalOrient) {}
	virtual bool Update() override
	{
		World->Tick(LEVELTICK_All, 0.02f);
		if (++Frames < 100) { return false; }
		const FGameplayAbilitySpec* Spec = Boss->GetAbilitySystemComponent()->FindAbilitySpecFromHandle(Handle);
		Test->TestTrue(TEXT("Reposition completes its own recovery without montage"), Spec && !Spec->IsActive());
		Test->TestEqual(TEXT("Completed pattern restores movement rotation"), Boss->GetCharacterMovement()->bOrientRotationToMovement, bOriginalOrient);
		Test->TestFalse(TEXT("Reposition cooldown prevents immediate repeat"),
			Boss->PatternSelector->HasAvailablePattern(200.0f, EBossPatternPurpose::Reposition));
		Boss->PatternSelector->Patterns.Reset();
		Controller->Tick(0.0f);
		Test->TestTrue(TEXT("No close attack candidate waits instead of failing repeatedly"), Controller->GetDesiredAction() == EBossAction::Inactive);
		Controller->TargetActor = nullptr;
		Controller->Tick(0.0f);
		Test->TestTrue(TEXT("Missing target is inactive"), Controller->GetDesiredAction() == EBossAction::Inactive);
		World->EndPlay(EEndPlayReason::Quit);
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
		return true;
	}
private:
	FAutomationTestBase* Test;
	UWorld* World;
	ACrunchBossCharacter* Boss;
	ABossAIController* Controller;
	FGameplayAbilitySpecHandle Handle;
	bool bOriginalOrient;
	int32 Frames = 0;
};

bool FBossFacingTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();
	ACrunchBossCharacter* Boss = World->SpawnActor<ACrunchBossCharacter>();
	ABossAIController* Controller = World->SpawnActor<ABossAIController>();
	AActor* Target = World->SpawnActor<ACrunchBossCharacter>(FVector(200, 0, 0), FRotator::ZeroRotator);
	Controller->Possess(Boss);
	// GameMode 없는 임시 월드에서도 GAS 종료 콜백을 등록한다.
	if (!Boss->HasActorBegunPlay())
	{
		Boss->DispatchBeginPlay();
	}
	UBossPatternData* Melee = NewObject<UBossPatternData>(Boss);
	Melee->AbilityClass = UBossDebugMeleeAbility::StaticClass();
	Melee->bUseHardRange = true;
	Melee->HardMaxDistance = 650.0f;
	Boss->PatternSelector->Patterns.Add(Melee);
	Boss->GetAbilitySystemComponent()->GiveAbility(FGameplayAbilitySpec(Melee->AbilityClass, 1));
	Controller->TargetActor = Target;
	Controller->Tick(0.0f);
	TestTrue(TEXT("Front target permits attack"), Controller->GetDesiredAction() == EBossAction::Attack);

	Target->SetActorLocation(FVector(-200, 0, 0));
	Controller->Tick(0.0f);
	TestTrue(TEXT("Rear target requires turn"), Controller->GetDesiredAction() == EBossAction::TurnToTarget);
	Controller->TurnTowardsTarget(0.25f);
	TestTrue(TEXT("Turn is gradual"), FMath::IsNearlyEqual(FMath::Abs(Boss->GetActorRotation().Yaw), 45.0f, 0.1f));
	TestTrue(TEXT("Partial turn does not permit attack"), Controller->GetDesiredAction() == EBossAction::TurnToTarget);
	Controller->TurnTowardsTarget(1.0f);
	TestTrue(TEXT("Aligned rear target permits attack"), Controller->GetDesiredAction() == EBossAction::Attack);

	Target->SetActorLocation(FVector(1000, 0, 0));
	Controller->Tick(0.0f);
	TestTrue(TEXT("Distance takes priority over facing"), Controller->GetDesiredAction() == EBossAction::Approach);
	const FRotator Rotation = Boss->GetActorRotation();
	Controller->TurnTowardsTarget(1.0f);
	TestTrue(TEXT("Turn does not override approach"), Boss->GetActorRotation().Equals(Rotation));

	UBossPatternData* Sprint = NewObject<UBossPatternData>(Boss);
	Sprint->AbilityClass = UBossDebugSprintAbility::StaticClass();
	Sprint->bUseHardRange = true;
	Sprint->HardMinDistance = 1000.0f;
	Sprint->HardMaxDistance = 2000.0f;
	Boss->PatternSelector->Patterns.Add(Sprint);
	Boss->GetAbilitySystemComponent()->GiveAbility(FGameplayAbilitySpec(Sprint->AbilityClass, 1));
	Boss->SetActorRotation(FRotator::ZeroRotator);
	Controller->Tick(0.0f);
	TestTrue(TEXT("Available ranged attack takes priority over approach"), Controller->GetDesiredAction() == EBossAction::Attack);
	TestEqual(TEXT("Select uses the same eligibility as evaluation"), Boss->PatternSelector->SelectPattern(1000.0f), Sprint);
	FGameplayAbilitySpecHandle SprintHandle;
	TestTrue(TEXT("Debug sprint activates through existing pattern API"), Boss->ActivatePattern(Sprint, SprintHandle));
	Boss->GetAbilitySystemComponent()->CancelAbilityHandle(SprintHandle);
	TestFalse(TEXT("Cancelled sprint remains on cooldown when queried through CDO"),
		Boss->PatternSelector->HasAvailablePattern(1000.0f, EBossPatternPurpose::Attack));
	Controller->Tick(0.0f);
	TestTrue(TEXT("Cooldown returns ranged target to approach"), Controller->GetDesiredAction() == EBossAction::Approach);

	UBossPatternData* Reposition = NewObject<UBossPatternData>(Boss);
	Reposition->Purpose = EBossPatternPurpose::Reposition;
	Reposition->AbilityClass = UBossDebugRepositionAbility::StaticClass();
	Reposition->bUseHardRange = true;
	Reposition->HardMaxDistance = 650.0f;
	Boss->PatternSelector->Patterns.Add(Reposition);
	Boss->GetAbilitySystemComponent()->GiveAbility(FGameplayAbilitySpec(Reposition->AbilityClass, 1));
	Target->SetActorLocation(FVector(-200, 0, 0));
	Controller->Tick(0.0f);
	TestTrue(TEXT("Close rear target prefers reposition over turn"), Controller->GetDesiredAction() == EBossAction::Reposition);
	TestEqual(TEXT("Reposition is excluded from random attacks"), Boss->PatternSelector->SelectPattern(200.0f), Melee);
	TestEqual(TEXT("Reposition request selects only reposition candidates"),
		Boss->PatternSelector->SelectPattern(200.0f, EBossPatternPurpose::Reposition), Reposition);
	const bool bOriginalOrient = Boss->GetCharacterMovement()->bOrientRotationToMovement;
	FGameplayAbilitySpecHandle RepositionHandle;
	TestTrue(TEXT("Reposition activates through same pattern API"), Boss->ActivatePattern(Reposition, RepositionHandle));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitForBossDebugPattern(this, World, Boss, Controller, RepositionHandle, bOriginalOrient));
	return true;
}

#endif
