#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Boss/TerBossAIController.h"
#include "Boss/Crunch/TerCrunchBossCharacter.h"
#include "Boss/Ability/TerBossAttackAbility.h"
#include "Boss/TerBossPatternSelectorComponent.h"
#include "Boss/TerBossGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Kismet2/KismetEditorUtilities.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBossFacingTest, "Ter.Boss.AttackFacing",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// 실제 몽타주 종료 콜백은 엔진 프레임을 나눠 검증한다.
class FWaitForBossFacingMontage : public IAutomationLatentCommand
{
public:
	FWaitForBossFacingMontage(FAutomationTestBase* InTest, UWorld* InWorld, ACrunchBossCharacter* InBoss,
		ABossAIController* InController, FGameplayAbilitySpecHandle InHandle, bool bInOriginalOrient)
		: Test(InTest), World(InWorld), Boss(InBoss), Controller(InController), Handle(InHandle), bOriginalOrient(bInOriginalOrient) {}
	virtual bool Update() override
	{
		World->Tick(LEVELTICK_All, 0.02f);
		const FGameplayAbilitySpec* Spec = Boss->GetAbilitySystemComponent()->FindAbilitySpecFromHandle(Handle);
		if (++Frames < 300 && Spec && Spec->IsActive()) { return false; }
		Test->TestTrue(TEXT("Reposition completes on montage end"), Spec && !Spec->IsActive());
		Test->TestFalse(TEXT("Montage completion is not cancellation"), Boss->WasLastPatternCancelled());
		Test->TestFalse(TEXT("Completion clears tracking"), Boss->IsTrackingAttackTarget());
		Test->TestFalse(TEXT("Completion clears owned attacking tag"),
			Boss->GetAbilitySystemComponent()->HasMatchingGameplayTag(BossGameplayTags::State_Attacking));
		Test->TestEqual(TEXT("Completed pattern restores movement rotation"), Boss->GetCharacterMovement()->bOrientRotationToMovement, bOriginalOrient);
		Test->TestNull(TEXT("Reposition cooldown prevents immediate repeat"),
			Boss->PatternSelector->SelectPattern(200.0f, EBossPatternPurpose::Reposition));
		Boss->PatternSelector->Patterns.Reset();
		Controller->ClearPendingPattern();
		Controller->DecideNextAction(true);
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
	// 에셋/런타임 테스트 클래스를 추가하지 않고 실제 GA의 임시 BP로 각 패턴을 구분한다.
	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/ParagonCrunch/Characters/Heroes/Crunch/Meshes/Crunch.Crunch"));
	UAnimSequence* Original = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/ParagonCrunch/Characters/Heroes/Crunch/Animations/Ability_Combo_01.Ability_Combo_01"));
	if (!TestNotNull(TEXT("Crunch mesh exists"), Mesh) || !TestNotNull(TEXT("Crunch sequence exists"), Original)) { return false; }
	UAnimSequence* Sequence = DuplicateObject<UAnimSequence>(Original, GetTransientPackage());
	Sequence->bEnableRootMotion = false;
	Sequence->Notifies.Reset();
	UAnimMontage* Montage = UAnimMontage::CreateSlotAnimationAsDynamicMontage(Sequence, TEXT("DefaultSlot"), 0.0f, 0.0f);
	const auto CreatePatternAbility = [Montage](const TCHAR* Name) -> UClass*
	{
		UBlueprint* Blueprint = FKismetEditorUtilities::CreateBlueprint(UBossAttackAbility::StaticClass(), GetTransientPackage(),
			MakeUniqueObjectName(GetTransientPackage(), UBlueprint::StaticClass(), Name), BPTYPE_Normal);
		if (!Blueprint || !Blueprint->GeneratedClass) { return nullptr; }
		UBossAttackAbility* Defaults = Cast<UBossAttackAbility>(Blueprint->GeneratedClass->GetDefaultObject());
		Defaults->AttackMontage = Montage;
		Defaults->bTrackDuringWindup = false;
		Defaults->FacingPolicy = EBossAttackFacingPolicy::PreAlign;
		FKismetEditorUtilities::CompileBlueprint(Blueprint);
		return Blueprint->GeneratedClass;
	};
	UClass* MeleeClass = CreatePatternAbility(TEXT("BossFacingMelee"));
	UClass* SprintClass = CreatePatternAbility(TEXT("BossFacingSprint"));
	UClass* RepositionClass = CreatePatternAbility(TEXT("BossFacingReposition"));
	UClass* HeavyClass = CreatePatternAbility(TEXT("BossFacingHeavy"));
	if (!TestNotNull(TEXT("Melee GA class exists"), MeleeClass)
		|| !TestNotNull(TEXT("Sprint GA class exists"), SprintClass)
		|| !TestNotNull(TEXT("Reposition GA class exists"), RepositionClass)
		|| !TestNotNull(TEXT("Heavy GA class exists"), HeavyClass)) { return false; }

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
	Boss->GetMesh()->SetSkeletalMesh(Mesh);
	Boss->GetMesh()->SetAnimInstanceClass(UAnimInstance::StaticClass());
	Boss->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Boss->GetAbilitySystemComponent()->InitAbilityActorInfo(Boss, Boss);
	Boss->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
	UBossPatternData* Melee = NewObject<UBossPatternData>(Boss);
	Melee->AbilityClass = MeleeClass;
	Melee->bUseHardRange = true;
	Melee->HardMaxDistance = 650.0f;
	Boss->PatternSelector->Patterns.Add(Melee);
	Boss->GetAbilitySystemComponent()->GiveAbility(FGameplayAbilitySpec(Melee->AbilityClass, 1));
	Controller->TargetActor = Target;
	Controller->Tick(0.0f);
	TestTrue(TEXT("Front target permits attack"), Controller->GetDesiredAction() == EBossAction::Attack);
	for (int32 Index = 0; Index < 10; ++Index) { Controller->DecideNextAction(true); }
	TestEqual(TEXT("Preparation keeps the reserved pattern"), Controller->PendingPattern.Get(), Melee);
	TestTrue(TEXT("Reservation does not consume cooldown"), Boss->PatternSelector->IsPatternCooldownReady(Melee));
	TestFalse(TEXT("Reservation does not activate GA"), Boss->IsPatternActive());
	Melee->StartFacingTolerance = 45.0f;
	Target->SetActorLocation(FRotator(0, 30, 0).Vector() * 200.0f);
	Controller->DecideNextAction(true);
	TestTrue(TEXT("Pattern facing tolerance overrides common tolerance"), Controller->GetDesiredAction() == EBossAction::Attack);
	Melee->StartFacingTolerance = -1.0f;

	Target->SetActorLocation(FVector(-200, 0, 0));
	Controller->DecideNextAction(true);
	TestTrue(TEXT("Rear target requires turn"), Controller->GetDesiredAction() == EBossAction::TurnToTarget);
	UBossAttackAbility* MeleeDefaults = MeleeClass->GetDefaultObject<UBossAttackAbility>();
	MeleeDefaults->FacingPolicy = EBossAttackFacingPolicy::WindupWindows;
	Controller->DecideNextAction(true);
	TestTrue(TEXT("Windup windows start the reserved attack without chasing rear alignment"), Controller->GetDesiredAction() == EBossAction::Attack);
	TestEqual(TEXT("Changing facing policy keeps the reservation"), Controller->PendingPattern.Get(), Melee);
	MeleeDefaults->PreparationMontage = Montage;
	Controller->DecideNextAction(true);
	TestTrue(TEXT("Preparation still requires initial alignment with windup windows"), Controller->GetDesiredAction() == EBossAction::TurnToTarget);
	MeleeDefaults->PreparationMontage = nullptr;
	MeleeDefaults->FacingPolicy = EBossAttackFacingPolicy::PreAlign;
	Controller->DecideNextAction(true);
	Controller->TurnTowardsTarget(0.25f);
	TestTrue(TEXT("Turn is gradual"), FMath::IsNearlyEqual(FMath::Abs(Boss->GetActorRotation().Yaw), 45.0f, 0.1f));
	TestTrue(TEXT("Partial turn does not permit attack"), Controller->GetDesiredAction() == EBossAction::TurnToTarget);
	Controller->TurnTowardsTarget(1.0f);
	TestTrue(TEXT("Aligned rear target permits attack"), Controller->GetDesiredAction() == EBossAction::Attack);

	Target->SetActorLocation(FVector(1000, 0, 0));
	Controller->DecideNextAction(true);
	TestNull(TEXT("Out-of-range reservation is cleared"), Controller->PendingPattern.Get());
	TestTrue(TEXT("Failed preparation briefly waits"), Controller->GetDesiredAction() == EBossAction::Inactive);
	Controller->ClearPendingPattern();
	Controller->DecideNextAction(true);
	TestTrue(TEXT("Distance takes priority over facing"), Controller->GetDesiredAction() == EBossAction::Approach);
	TestTrue(TEXT("Unreserved approach reaches actual melee range"), Controller->GetSpacingDistance(40.0f) < Melee->IdealMaxDistance);
	TestFalse(TEXT("Positive base utility cannot select distant melee"), Boss->PatternSelector->IsPatternAvailable(Melee, 1000.0f));
	const FRotator Rotation = Boss->GetActorRotation();
	Controller->TurnTowardsTarget(1.0f);
	TestTrue(TEXT("Turn does not override approach"), Boss->GetActorRotation().Equals(Rotation));

	UBossPatternData* Sprint = NewObject<UBossPatternData>(Boss);
	Sprint->AbilityClass = SprintClass;
	Sprint->CooldownTime = 10.0f;
	Sprint->bUseHardRange = true;
	Sprint->HardMinDistance = 1000.0f;
	Sprint->HardMaxDistance = 2000.0f;
	Sprint->IdealMinDistance = 1000.0f;
	Sprint->IdealMaxDistance = 2000.0f;
	Boss->PatternSelector->Patterns.Add(Sprint);
	Boss->GetAbilitySystemComponent()->GiveAbility(FGameplayAbilitySpec(Sprint->AbilityClass, 1));
	Boss->SetActorRotation(FRotator::ZeroRotator);
	Controller->ClearPendingPattern();
	Controller->DecideNextAction(true);
	TestTrue(TEXT("Available ranged attack takes priority over approach"), Controller->GetDesiredAction() == EBossAction::Attack);
	TestEqual(TEXT("Select uses the same eligibility as evaluation"), Boss->PatternSelector->SelectPattern(1000.0f), Sprint);
	FGameplayAbilitySpecHandle SprintHandle;
	TestTrue(TEXT("Sprint montage activates through existing pattern API"), Boss->ActivatePattern(Sprint, SprintHandle));
	Target->SetActorLocation(FVector(-3000, 0, 0));
	Controller->DecideNextAction(true);
	TestTrue(TEXT("Active attack is not replaced by target movement"), Controller->GetDesiredAction() == EBossAction::Attack);
	TestEqual(TEXT("Active attack keeps its reservation"), Controller->PendingPattern.Get(), Sprint);
	Boss->GetAbilitySystemComponent()->CancelAbilityHandle(SprintHandle);
	TestFalse(TEXT("Cancelled sprint retains DA cooldown"),
		Boss->PatternSelector->IsPatternAvailable(Sprint, 1000.0f));
	TestTrue(TEXT("Sprint cancellation is recorded"), Boss->WasLastPatternCancelled());
	Target->SetActorLocation(FVector(1000, 0, 0));
	Controller->ClearPendingPattern();
	Controller->DecideNextAction(true);
	TestTrue(TEXT("Cooldown returns ranged target to approach"), Controller->GetDesiredAction() == EBossAction::Approach);

	UBossPatternData* Reposition = NewObject<UBossPatternData>(Boss);
	Reposition->Purpose = EBossPatternPurpose::Reposition;
	Reposition->AbilityClass = RepositionClass;
	Reposition->CooldownTime = 10.0f;
	Reposition->bUseHardRange = true;
	Reposition->HardMaxDistance = 650.0f;
	Boss->PatternSelector->Patterns.Add(Reposition);
	Boss->GetAbilitySystemComponent()->GiveAbility(FGameplayAbilitySpec(Reposition->AbilityClass, 1));
	Target->SetActorLocation(FVector(-200, 0, 0));
	Controller->ClearPendingPattern();
	Controller->DecideNextAction(true);
	TestTrue(TEXT("Rear movement does not immediately force reposition"), Controller->GetDesiredAction() == EBossAction::TurnToTarget);
	Controller->RearTargetHoldTime = 0.0f;
	Controller->ClearPendingPattern();
	Controller->DecideNextAction(true);
	TestTrue(TEXT("Close rear target prefers reposition over turn"), Controller->GetDesiredAction() == EBossAction::Reposition);
	TestEqual(TEXT("Reposition is excluded from random attacks"), Boss->PatternSelector->SelectPattern(200.0f), Melee);
	TestEqual(TEXT("Reposition request selects only reposition candidates"),
		Boss->PatternSelector->SelectPattern(200.0f, EBossPatternPurpose::Reposition), Reposition);

	// 4개 평타가 1개 헤비보다 개수만으로 우세해지지 않는지 실제 선택 분포를 확인한다.
	const auto SavedPatterns = Boss->PatternSelector->Patterns;
	Boss->PatternSelector->Patterns.Reset();
	for (int32 Index = 0; Index < 4; ++Index)
	{
		UBossPatternData* Basic = NewObject<UBossPatternData>(Boss);
		Basic->AbilityClass = Melee->AbilityClass;
		Basic->CategoryTag = BossGameplayTags::Category_Basic;
		Boss->PatternSelector->Patterns.Add(Basic);
	}
	UBossPatternData* Heavy = NewObject<UBossPatternData>(Boss);
	Heavy->AbilityClass = HeavyClass;
	Heavy->CategoryTag = BossGameplayTags::Category_Heavy;
	Boss->GetAbilitySystemComponent()->GiveAbility(FGameplayAbilitySpec(Heavy->AbilityClass, 1));
	Boss->PatternSelector->Patterns.Add(Heavy);
	int32 HeavyCount = 0;
	for (int32 Index = 0; Index < 2000; ++Index)
	{
		HeavyCount += Boss->PatternSelector->SelectPattern(200.0f) == Heavy ? 1 : 0;
	}
	TestTrue(TEXT("Category normalization prevents 4-to-1 count bias"), HeavyCount > 800 && HeavyCount < 1200);
	Boss->PatternSelector->Patterns.Remove(Heavy);
	for (UBossPatternData* Basic : Boss->PatternSelector->Patterns)
	{
		Basic->BaseUtility = 0.1f;
		Basic->DistanceUtility = 0.0f;
	}
	Boss->PatternSelector->RecordPattern(Boss->PatternSelector->Patterns[0]);
	TestTrue(TEXT("Repeat penalty cannot permanently eliminate every low-weight candidate"),
		Boss->PatternSelector->IsPatternAvailable(Boss->PatternSelector->Patterns[0], 200.0f));
	Boss->PatternSelector->Patterns = SavedPatterns;

	Boss->SetActorRotation(FRotator::ZeroRotator);
	Boss->ConfigureAttackTracking(180.0f, 60.0f);
	Boss->SetAttackTracking(true);
	Boss->TrackAttackTarget(180.0f, 0.0f, 180.0f, 0.25f);
	TestTrue(TEXT("Tracking obeys turn speed"), FMath::IsNearlyEqual(Boss->GetActorRotation().Yaw, 45.0f));
	Boss->TrackAttackTarget(180.0f, 0.0f, 180.0f, 1.0f);
	Boss->SetAttackTracking(true);
	Boss->TrackAttackTarget(0.0f, 0.0f, 180.0f, 1.0f);
	TestTrue(TEXT("Tracking has a total angle budget"), FMath::IsNearlyEqual(Boss->GetActorRotation().Yaw, 60.0f));
	Boss->SetAttackTracking(false);
	Boss->TrackAttackTarget(180.0f, 0.0f, 180.0f, 1.0f);
	TestTrue(TEXT("Committed attack no longer turns"), FMath::IsNearlyEqual(Boss->GetActorRotation().Yaw, 60.0f));
	Boss->SetAttackTracking(true);
	Boss->TrackAttackTarget(0.0f, 0.0f, 180.0f, 0.25f);
	TestTrue(TEXT("Next tracking window receives a fresh budget"), FMath::IsNearlyEqual(Boss->GetActorRotation().Yaw, 15.0f));
	Boss->SetAttackTracking(false);
	Boss->SetActorRotation(FRotator::ZeroRotator);
	const bool bOriginalOrient = Boss->GetCharacterMovement()->bOrientRotationToMovement;
	FGameplayAbilitySpecHandle RepositionHandle;
	if (!TestTrue(TEXT("Reposition activates through same pattern API"), Boss->ActivatePattern(Reposition, RepositionHandle)))
	{
		World->EndPlay(EEndPlayReason::Quit);
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
		return false;
	}
	FGameplayEventData RecoveryEvent;
	RecoveryEvent.EventTag = BossGameplayTags::Event_Recovery;
	Boss->GetAbilitySystemComponent()->HandleGameplayEvent(RecoveryEvent.EventTag, &RecoveryEvent);
	TestTrue(TEXT("Reposition recovery remains in the montage GA"), Boss->IsPatternActive());
	ADD_LATENT_AUTOMATION_COMMAND(FWaitForBossFacingMontage(this, World, Boss, Controller, RepositionHandle, bOriginalOrient));
	return true;
}

#endif
