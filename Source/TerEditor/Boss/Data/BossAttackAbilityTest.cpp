#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Boss/BossAttackAbility.h"
#include "Boss/BossAIController.h"
#include "Boss/BossGameplayTags.h"
#include "Boss/BossPatternSelectorComponent.h"
#include "Boss/Crunch/CrunchBossCharacter.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet2/KismetEditorUtilities.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBossAttackAbilityTest, "Ter.Boss.MontageExecution",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

class FWaitForBossMontage : public IAutomationLatentCommand
{
public:
	FWaitForBossMontage(FAutomationTestBase* InTest, UWorld* InWorld, ACrunchBossCharacter* InBoss)
		: Test(InTest), World(InWorld), Boss(InBoss) {}
	virtual bool Update() override
	{
		World->Tick(LEVELTICK_All, 0.02f);
		if (Boss->IsPatternActive() && ++Frames < 300) { return false; }
		Test->TestFalse(TEXT("Montage completion ends the whole pattern"), Boss->IsPatternActive());
		Test->TestFalse(TEXT("Normal completion is not cancellation"), Boss->WasLastPatternCancelled());
		Test->TestFalse(TEXT("Completion clears tracking"), Boss->IsTrackingAttackTarget());
		World->EndPlay(EEndPlayReason::Quit);
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
		return true;
	}
private:
	FAutomationTestBase* Test;
	UWorld* World;
	ACrunchBossCharacter* Boss;
	int32 Frames = 0;
};

bool FBossAttackAbilityTest::RunTest(const FString& Parameters)
{
	// 프로젝트 에셋을 수정하지 않고 임시 GA/몽타주로 실제 GAS Task 경로를 실행한다.
	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/ParagonCrunch/Characters/Heroes/Crunch/Meshes/Crunch.Crunch"));
	UAnimSequence* Original = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/ParagonCrunch/Characters/Heroes/Crunch/Animations/Ability_Combo_01.Ability_Combo_01"));
	if (!TestNotNull(TEXT("Crunch mesh exists"), Mesh) || !TestNotNull(TEXT("Crunch sequence exists"), Original)) { return false; }
	UAnimSequence* Sequence = DuplicateObject<UAnimSequence>(Original, GetTransientPackage());
	Sequence->bEnableRootMotion = false;
	Sequence->Notifies.Reset();
	UAnimMontage* Montage = UAnimMontage::CreateSlotAnimationAsDynamicMontage(Sequence, TEXT("DefaultSlot"), 0.0f, 0.0f);
	UBlueprint* Blueprint = FKismetEditorUtilities::CreateBlueprint(UBossAttackAbility::StaticClass(), GetTransientPackage(),
		MakeUniqueObjectName(GetTransientPackage(), UBlueprint::StaticClass(), TEXT("BossAttackTest")), BPTYPE_Normal);
	UBossAttackAbility* Defaults = Cast<UBossAttackAbility>(Blueprint->GeneratedClass->GetDefaultObject());
	Defaults->AttackMontage = Montage;
	Defaults->MovementSpeed = 300.0f;
	FKismetEditorUtilities::CompileBlueprint(Blueprint);
	Defaults = Cast<UBossAttackAbility>(Blueprint->GeneratedClass->GetDefaultObject());

	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();
	ACrunchBossCharacter* Boss = World->SpawnActor<ACrunchBossCharacter>();
	ABossAIController* AI = World->SpawnActor<ABossAIController>();
	ACrunchBossCharacter* Target = World->SpawnActor<ACrunchBossCharacter>(FVector(200, 0, 0), FRotator::ZeroRotator);
	AI->Possess(Boss);
	if (!Boss->HasActorBegunPlay()) { Boss->DispatchBeginPlay(); }
	Boss->GetMesh()->SetSkeletalMesh(Mesh);
	Boss->GetMesh()->SetAnimInstanceClass(UAnimInstance::StaticClass());
	Boss->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Boss->GetAbilitySystemComponent()->InitAbilityActorInfo(Boss, Boss);
	UCharacterMovementComponent* Movement = Boss->GetCharacterMovement();
	Movement->SetMovementMode(MOVE_Flying);
	const bool bOriginalOrient = Movement->bOrientRotationToMovement;
	UBossPatternData* Pattern = NewObject<UBossPatternData>(Boss);
	Pattern->AbilityClass = Blueprint->GeneratedClass;
	Pattern->bUseHardRange = true;
	Pattern->HardMaxDistance = 650.0f;
	Pattern->StartFacingTolerance = 45.0f;
	Boss->PatternSelector->Patterns.Add(Pattern);
	UAbilitySystemComponent* ASC = Boss->GetAbilitySystemComponent();
	const FGameplayAbilitySpecHandle Granted = ASC->GiveAbility(FGameplayAbilitySpec(Pattern->AbilityClass, 1, INDEX_NONE, Pattern));
	AI->TargetActor = Target;
	AI->DecideNextAction(true);
	const FGameplayAbilitySpec* GrantedSpec = ASC->FindAbilitySpecFromHandle(Granted);
	const UBossAttackAbility* GrantedAbility = GrantedSpec ? Cast<UBossAttackAbility>(GrantedSpec->GetPrimaryInstance()) : nullptr;
	AddInfo(FString::Printf(TEXT("Montage setup: default=%s instance=%s primary=%s anim=%s distance=%.1f angle=%.1f canActivate=%d"),
		*GetNameSafe(Defaults->AttackMontage), *GetNameSafe(GrantedAbility ? GrantedAbility->AttackMontage.Get() : nullptr),
		*GetNameSafe(GrantedAbility),
		*GetNameSafe(ASC->AbilityActorInfo->GetAnimInstance()), AI->DistanceToTarget, AI->AngleToTarget,
		GrantedSpec && GrantedSpec->Ability->CanActivateAbility(Granted, ASC->AbilityActorInfo.Get())));
	FGameplayAbilitySpecHandle Handle;
	if (!TestTrue(TEXT("Real montage GA activates"), Boss->ActivatePattern(Pattern, Handle)))
	{
		World->EndPlay(EEndPlayReason::Quit);
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
		return false;
	}
	UBossAttackAbility* Ability = Cast<UBossAttackAbility>(ASC->FindAbilitySpecFromHandle(Handle)->GetPrimaryInstance());
	TestTrue(TEXT("Montage starts in windup"), Ability->AttackPhase == EBossAttackPhase::Windup);
	const auto Send = [ASC](FGameplayTag Tag)
	{
		FGameplayEventData Event;
		Event.EventTag = Tag;
		ASC->HandleGameplayEvent(Tag, &Event);
	};
	Send(BossGameplayTags::Event_Commit);
	TestFalse(TEXT("Commit ends tracking"), Boss->IsTrackingAttackTarget());
	Send(BossGameplayTags::Event_Tracking_Begin);
	TestTrue(TEXT("A later combo window can track again"), Boss->IsTrackingAttackTarget());
	Send(BossGameplayTags::Event_Movement_Begin);
	Movement->TickComponent(0.1f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Movement window drives CharacterMovement"), Movement->Velocity.X > 250.0f);
	Send(BossGameplayTags::Event_AttackWindow_Begin);
	TestTrue(TEXT("Hit window sets active phase"), Ability->AttackPhase == EBossAttackPhase::Active);
	Send(BossGameplayTags::Event_Recovery);
	Send(BossGameplayTags::Event_Tracking_Begin);
	Send(BossGameplayTags::Event_Movement_Begin);
	Movement->TickComponent(0.1f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Recovery is still part of active GA"), Boss->IsPatternActive() && Ability->AttackPhase == EBossAttackPhase::Recovery);
	TestFalse(TEXT("Recovery cannot reopen tracking"), Boss->IsTrackingAttackTarget());
	TestFalse(TEXT("Recovery clears movement source"), Movement->HasRootMotionSources());
	TestTrue(TEXT("Recovery stops numerical movement"), Movement->Velocity.Size2D() < 1.0f);
	ASC->CancelAbilityHandle(Handle);
	TestEqual(TEXT("Cancellation restores rotation policy"), Movement->bOrientRotationToMovement, bOriginalOrient);
	TestFalse(TEXT("Cancellation clears owned attacking tag"), ASC->HasMatchingGameplayTag(BossGameplayTags::State_Attacking));

	Ability->AttackMontage = nullptr;
	Pattern->CooldownTime = 5.0f;
	TestFalse(TEXT("Missing montage is a start failure"), Boss->ActivatePattern(Pattern, Handle));
	TestTrue(TEXT("Start failure does not consume DA cooldown"), Boss->PatternSelector->IsPatternCooldownReady(Pattern));
	Ability->AttackMontage = Montage;
	Pattern->CooldownTime = 0.0f;
	Boss->SetActorLocation(FVector::ZeroVector);
	Boss->SetActorRotation(FRotator::ZeroRotator);
	Target->SetActorLocation(FVector(-200, 0, 0));
	TestFalse(TEXT("Execution rechecks current target angle"), Boss->ActivatePattern(Pattern, Handle));

	Target->SetActorLocation(FVector(200, 0, 0));
	Pattern->HardMinDistance = 500.0f;
	Ability->PreparationMontage = Montage;
	Ability->PreparationMovementSpeed = 200.0f;
	// Selector에서 준비 가능 여부를 읽는 CDO에도 동일한 준비 설정을 지정한다.
	Defaults->PreparationMontage = Montage;
	TestTrue(TEXT("Preparation permits a too-close candidate"), Boss->PatternSelector->IsPatternAvailable(Pattern, 200.0f));
	TestTrue(TEXT("Too-close pattern starts its preparation"), Boss->ActivatePattern(Pattern, Handle));
	TestTrue(TEXT("Preparation owns a separate montage phase"), Ability->AttackPhase == EBossAttackPhase::Preparation);
	Send(BossGameplayTags::Event_Movement_Begin);
	Movement->TickComponent(0.1f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Preparation can step backward"), Movement->Velocity.X < -150.0f);
	ASC->CancelAbilityHandle(Handle);
	Movement->TickComponent(0.1f, LEVELTICK_All, nullptr);
	TestFalse(TEXT("Cancellation removes preparation movement"), Movement->HasRootMotionSources());

	Pattern->HardMinDistance = 0.0f;
	Ability->PreparationMontage = nullptr;
	Defaults->PreparationMontage = nullptr;
	Target->SetActorLocation(Boss->GetActorLocation() + FVector(200, 0, 0));
	TestTrue(TEXT("Final montage starts"), Boss->ActivatePattern(Pattern, Handle));
	Send(BossGameplayTags::Event_Recovery);
	ADD_LATENT_AUTOMATION_COMMAND(FWaitForBossMontage(this, World, Boss));
	return true;
}

#endif
