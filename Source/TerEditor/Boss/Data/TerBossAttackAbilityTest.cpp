#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Boss/Ability/TerBossAttackAbility.h"
#include "Boss/Ability/TerBossDashAttackAbility.h"
#include "Boss/Ability/TerBossJumpAttackAbility.h"
#include "Boss/TerBossAIController.h"
#include "Boss/TerBossGameplayTags.h"
#include "Boss/TerBossPatternSelectorComponent.h"
#include "Boss/Crunch/TerCrunchBossCharacter.h"
#include "AI/Combat/TerAIAttackTraceComponent.h"
#include "AI/Combat/TerAIAttackTraceData.h"
#include "AI/Combat/TerAIAnimNotifyState_AttackTrace.h"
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
#include "MotionWarpingComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBossAttackAbilityTest, "Ter.Boss.MontageExecution",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBossDashPreparationTest, "Ter.Boss.Dash.NoPreparation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBossDashPreparationTest::RunTest(const FString& Parameters)
{
	UAnimMontage* Montage = NewObject<UAnimMontage>();
	for (UClass* Parent : { UBossAttackAbility::StaticClass(), UBossDashAttackAbility::StaticClass() })
	{
		UBlueprint* Blueprint = FKismetEditorUtilities::CreateBlueprint(Parent, GetTransientPackage(),
			MakeUniqueObjectName(GetTransientPackage(), UBlueprint::StaticClass(), TEXT("BossPreparationPolicyTest")), BPTYPE_Normal);
		UBossAttackAbility* Ability = Blueprint->GeneratedClass->GetDefaultObject<UBossAttackAbility>();
		const bool bExpected = Parent == UBossAttackAbility::StaticClass();
		Ability->PreparationMontage = Montage;
		TestEqual(TEXT("Only non-Dash abilities accept legacy preparation"), Ability->CanPrepareAtDistance(200.0f), bExpected);
		Ability->PreparationMontage = nullptr;
		FBossPrepareOption Option;
		Option.Montage = Montage;
		Option.Move = EBossPrepareMove::BackLeap;
		Option.TargetDistance = 1600.0f;
		Ability->PrepareOptions.Add(Option);
		TestEqual(TEXT("Only non-Dash abilities accept authored preparation leaps"), Ability->CanPrepareAtDistance(200.0f), bExpected);
	}
	return true;
}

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
		Test->TestEqual(TEXT("Completion removes pattern hyper armor"), Boss->PoiseComponent->GetEffectiveHyperArmorMultiplier(false), 1.0f);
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

class FWaitForBossDashBrake : public IAutomationLatentCommand
{
public:
	FWaitForBossDashBrake(FAutomationTestBase* InTest, UWorld* InWorld, ACrunchBossCharacter* InBoss,
		ACrunchBossCharacter* InTarget, UBossPatternData* InPattern, FGameplayAbilitySpecHandle InHandle)
		: Test(InTest), World(InWorld), Boss(InBoss), Target(InTarget), Pattern(InPattern), Handle(InHandle),
		Start(InBoss->GetActorLocation()) {}
	virtual bool Update() override
	{
		// Task Tick과 CharacterMovement를 실제로 서로 다른 프레임에서 진행한다.
		World->Tick(LEVELTICK_All, 0.01f);
		if (++Frames < 80) { return false; }
		Test->AddInfo(FString::Printf(TEXT("Automatic dash: distance=%.1f speed=%.1f"),
			Boss->GetActorLocation().X - Start.X, Boss->GetVelocity().Size2D()));
		Test->TestTrue(TEXT("Distance completion automatically brakes without landing notify"),
			FMath::IsNearlyEqual(Boss->GetActorLocation().X - Start.X, 2800.0f, 100.0f));
		Test->TestTrue(TEXT("Automatic brake comes to rest"), Boss->GetVelocity().Size2D() < 1.0f);
		UAbilitySystemComponent* ASC = Boss->GetAbilitySystemComponent();
		ASC->CancelAbilityHandle(Handle);
		Target->SetActorLocation(Boss->GetActorLocation() + FVector(200, 0, 0));
		Test->TestTrue(TEXT("Final montage starts"), Boss->ActivatePattern(Pattern, Handle));
		FGameplayEventData Event;
		Event.EventTag = BossGameplayTags::Event_Recovery;
		ASC->HandleGameplayEvent(Event.EventTag, &Event);
		return true;
	}
private:
	FAutomationTestBase* Test;
	UWorld* World;
	ACrunchBossCharacter* Boss;
	ACrunchBossCharacter* Target;
	UBossPatternData* Pattern;
	FGameplayAbilitySpecHandle Handle;
	FVector Start;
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
	UBlueprint* Blueprint = FKismetEditorUtilities::CreateBlueprint(UBossDashAttackAbility::StaticClass(), GetTransientPackage(),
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
	Boss->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPose;
	const EVisibilityBasedAnimTickOption OriginalAnimTickOption = Boss->GetMesh()->VisibilityBasedAnimTickOption;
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
	TestEqual(TEXT("Windup has pattern hyper armor"), Boss->PoiseComponent->GetEffectiveHyperArmorMultiplier(false), Ability->PatternHyperArmorMultiplier);
	TestTrue(TEXT("Attacks refresh offscreen bones for socket traces"),
		Boss->GetMesh()->VisibilityBasedAnimTickOption == EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones);
	const auto Send = [ASC](FGameplayTag Tag)
	{
		FGameplayEventData Event;
		Event.EventTag = Tag;
		ASC->HandleGameplayEvent(Tag, &Event);
	};
	UAIAttackTraceData* TraceData = NewObject<UAIAttackTraceData>(Boss);
	TraceData->Parts.SetNum(1);
	UAIAnimNotifyState_AttackTrace* TraceSource = NewObject<UAIAnimNotifyState_AttackTrace>(Boss);
	const auto StartTrace = [Boss, TraceData, TraceSource]()
	{
		return Boss->AttackTrace->StartTrace(TraceData, TraceSource, TEXT("TestPunch"),
			FVector::ZeroVector, FVector::ZeroVector);
	};
	Send(BossGameplayTags::Event_Commit);
	TestFalse(TEXT("Commit ends tracking"), Boss->IsTrackingAttackTarget());
	Send(BossGameplayTags::Event_Tracking_Begin);
	TestFalse(TEXT("A late Begin cannot undo commitment before the hit"), Boss->IsTrackingAttackTarget());
	Send(BossGameplayTags::Event_Movement_Begin);
	Movement->TickComponent(0.1f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Movement window drives CharacterMovement"), Movement->Velocity.X > 250.0f);
	Send(BossGameplayTags::Event_AttackWindow_Begin);
	TestTrue(TEXT("Hit window sets active phase"), Ability->AttackPhase == EBossAttackPhase::Active);
	Send(BossGameplayTags::Event_GuardableWindow_Begin);
	TestFalse(TEXT("A separate Guardable Begin cannot open a window without an actual trace"), Ability->bGuardableWindowOpen);
	TestTrue(TEXT("Attack montage grants permission to trace Crunch hand_r"), StartTrace());
	Send(BossGameplayTags::Event_Tracking_Begin);
	TestFalse(TEXT("Active damage cannot reopen target tracking"), Boss->IsTrackingAttackTarget());
	TestTrue(TEXT("An actual trace window is open before recovery"), Boss->AttackTrace->IsTracing());
	TestTrue(TEXT("The guardable trace opens the ability guardable window"), Ability->bGuardableWindowOpen);
	Send(BossGameplayTags::Event_GuardableWindow_End);
	TestTrue(TEXT("A separate Guardable End cannot close an active guardable trace window"), Ability->bGuardableWindowOpen);
	Send(BossGameplayTags::Event_GuardableWindow_Begin);
	Boss->AttackTrace->EndTrace(TraceSource);
	TestFalse(TEXT("Ending the trace closes the same guardable window"), Ability->bGuardableWindowOpen);
	TestTrue(TEXT("Trace end is follow-through, not a new windup"), Ability->AttackPhase == EBossAttackPhase::FollowThrough);
	Send(BossGameplayTags::Event_Tracking_Begin);
	TestTrue(TEXT("The next combo windup explicitly resumes tracking"), Boss->IsTrackingAttackTarget());
	TestTrue(TEXT("Tracking Begin identifies the next windup"), Ability->AttackPhase == EBossAttackPhase::Windup);
	TraceData->bCanBeGuarded = false;
	TestTrue(TEXT("An unguardable trace can still open for hit detection"), StartTrace());
	TestFalse(TEXT("Real trace Begin locks tracking even without Commit"), Boss->IsTrackingAttackTarget());
	Send(BossGameplayTags::Event_GuardableWindow_Begin);
	TestFalse(TEXT("A separate Guardable Begin cannot override an unguardable trace"), Ability->bGuardableWindowOpen);
	Boss->AttackTrace->EndTrace(TraceSource);
	TraceData->bCanBeGuarded = true;
	TestTrue(TEXT("A guardable trace reopens before Recovery"), StartTrace());
	Send(BossGameplayTags::Event_Recovery);
	TestTrue(TEXT("Recovery restores the original animation tick policy"),
		Boss->GetMesh()->VisibilityBasedAnimTickOption == OriginalAnimTickOption);
	TestFalse(TEXT("Recovery closes an active trace"), Boss->AttackTrace->IsTracing());
	TestFalse(TEXT("Recovery closes an active guardable window"), Ability->bGuardableWindowOpen);
	TestFalse(TEXT("Recovery prevents a late trace Begin"), StartTrace());
	Send(BossGameplayTags::Event_AttackWindow_Begin);
	Send(BossGameplayTags::Event_GuardableWindow_Begin);
	TestFalse(TEXT("Recovery prevents a late Guardable Begin"), Ability->bGuardableWindowOpen);
	Send(BossGameplayTags::Event_Tracking_Begin);
	Send(BossGameplayTags::Event_Movement_Begin);
	Movement->TickComponent(0.1f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Recovery is still part of active GA"), Boss->IsPatternActive() && Ability->AttackPhase == EBossAttackPhase::Recovery);
	TestFalse(TEXT("Recovery cannot reopen tracking"), Boss->IsTrackingAttackTarget());
	TestFalse(TEXT("Recovery clears movement source"), Movement->HasRootMotionSources());
	TestTrue(TEXT("Recovery stops numerical movement"), Movement->Velocity.Size2D() < 1.0f);
	TestEqual(TEXT("Recovery retains pattern hyper armor"), Boss->PoiseComponent->GetEffectiveHyperArmorMultiplier(false), Ability->PatternHyperArmorMultiplier);
	const FTerHyperArmorHandle OtherArmor = Boss->PoiseComponent->AddAttackHyperArmor(0.75f);
	ASC->CancelAbilityHandle(Handle);
	TestEqual(TEXT("Cancellation preserves another owner's hyper armor"), Boss->PoiseComponent->GetEffectiveHyperArmorMultiplier(false), 0.75f);
	Boss->PoiseComponent->RemoveAttackHyperArmor(OtherArmor);
	TestEqual(TEXT("Cancellation leaves no pattern hyper armor"), Boss->PoiseComponent->GetEffectiveHyperArmorMultiplier(false), 1.0f);
	TestEqual(TEXT("Cancellation restores rotation policy"), Movement->bOrientRotationToMovement, bOriginalOrient);
	TestFalse(TEXT("Cancellation clears owned attacking tag"), ASC->HasMatchingGameplayTag(BossGameplayTags::State_Attacking));
	TestTrue(TEXT("Attack reactivates for interruption of live combat windows"), Boss->ActivatePattern(Pattern, Handle));
	TestTrue(TEXT("A fresh attack resumes offscreen bone refresh"),
		Boss->GetMesh()->VisibilityBasedAnimTickOption == EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones);
	TestTrue(TEXT("A fresh activation permits another trace"), StartTrace());
	TestTrue(TEXT("Trace and guardable window are both open before cancellation"),
		Boss->AttackTrace->IsTracing() && Ability->bGuardableWindowOpen);
	ASC->CancelAbilityHandle(Handle);
	TestFalse(TEXT("Cancellation closes the live trace"), Boss->AttackTrace->IsTracing());
	TestTrue(TEXT("Cancellation restores the original animation tick policy"),
		Boss->GetMesh()->VisibilityBasedAnimTickOption == OriginalAnimTickOption);
	TestFalse(TEXT("Cancellation closes the live guardable window"), Ability->bGuardableWindowOpen);
	TestFalse(TEXT("Cancellation removes permission for late trace notifies"), StartTrace());

	Ability->AttackMontage = nullptr;
	Pattern->CooldownTime = 5.0f;
	TestFalse(TEXT("Missing montage is a start failure"), Boss->ActivatePattern(Pattern, Handle));
	TestTrue(TEXT("Start failure does not consume DA cooldown"), Boss->PatternSelector->IsPatternCooldownReady(Pattern));
	Ability->AttackMontage = Montage;
	Pattern->CooldownTime = 0.0f;
	Boss->SetActorLocation(FVector::ZeroVector);
	Boss->SetActorRotation(FRotator::ZeroRotator);
	Target->SetActorLocation(FVector(-200, 0, 0));
	Ability->FacingPolicy = EBossAttackFacingPolicy::PreAlign;
	TestFalse(TEXT("Execution rechecks current target angle"), Boss->ActivatePattern(Pattern, Handle));
	Ability->FacingPolicy = EBossAttackFacingPolicy::WindupWindows;
	TestTrue(TEXT("Windup policy also skips the execution angle gate"), Boss->ActivatePattern(Pattern, Handle));
	TestFalse(TEXT("Windup policy waits for its first tracking notify"), Boss->IsTrackingAttackTarget());
	Ability->bTrackDuringWindup = false;
	Send(BossGameplayTags::Event_Tracking_Begin);
	TestFalse(TEXT("Tracking Begin respects the disabled tracking option"), Boss->IsTrackingAttackTarget());
	Ability->bTrackDuringWindup = true;
	Send(BossGameplayTags::Event_Tracking_Begin);
	TestTrue(TEXT("The rear attack can track during windup"), Boss->IsTrackingAttackTarget());
	Send(BossGameplayTags::Event_Tracking_End);
	TestFalse(TEXT("Tracking End commits the strike"), Boss->IsTrackingAttackTarget());
	Send(BossGameplayTags::Event_Tracking_Begin);
	TestFalse(TEXT("Tracking End cannot be undone before a strike finishes"), Boss->IsTrackingAttackTarget());
	ASC->CancelAbilityHandle(Handle);

	Target->SetActorLocation(FVector(200, 0, 0));
	Pattern->HardMinDistance = 500.0f;
	Ability->PreparationMontage = Montage;
	Ability->PreparationMovementSpeed = 200.0f;
	// Selector에서 준비 가능 여부를 읽는 CDO에도 동일한 준비 설정을 지정한다.
	Defaults->PreparationMontage = Montage;
	TestFalse(TEXT("Dash cannot use preparation to bypass its hard minimum range"), Boss->PatternSelector->IsPatternAvailable(Pattern, 200.0f));
	TestFalse(TEXT("Dash ignores instance preparation settings"), Ability->CanPrepareAtDistance(200.0f));

	Pattern->HardMinDistance = 0.0f;
	Ability->PreparationMontage = nullptr;
	Defaults->PreparationMontage = nullptr;
	Boss->SetActorLocation(FVector::ZeroVector);
	Target->SetActorLocation(FVector(200, 0, 0));
	Target->SetActorEnableCollision(false);
	UBossDashAttackAbility* DashAbility = CastChecked<UBossDashAttackAbility>(Ability);
	DashAbility->DashDistance = 2500.0f;
	DashAbility->DashSpeed = 5000.0f;
	DashAbility->SlideDuration = 0.625f;
	TestTrue(TEXT("Distance dash activates"), Boss->ActivatePattern(Pattern, Handle));
	Send(BossGameplayTags::Event_Commit);
	Send(BossGameplayTags::Event_Dash_Begin);
	Send(BossGameplayTags::Event_Tracking_Begin);
	TestFalse(TEXT("Dash direction cannot reopen target tracking"), Boss->IsTrackingAttackTarget());
	for (int32 Frame = 0; Frame < 50; ++Frame) { Movement->TickComponent(0.01f, LEVELTICK_All, nullptr); }
	TestTrue(TEXT("Dash reaches 2500 cm without a target-distance dependency"),
		FMath::IsNearlyEqual(Boss->GetActorLocation().X, 2500.0f, 10.0f));
	const FVector SlideStart = Boss->GetActorLocation();
	Boss->SetActorRotation(FRotator(0, 90, 0));
	const FVector LandingVelocity = Movement->Velocity;
	Send(BossGameplayTags::Event_Slide_Begin);
	Send(BossGameplayTags::Event_AttackWindow_End);
	Send(BossGameplayTags::Event_Tracking_Begin);
	TestFalse(TEXT("A late combo window cannot retarget the slide"), Boss->IsTrackingAttackTarget());
	TestTrue(TEXT("Landing transition preserves velocity immediately"), Movement->Velocity.Equals(LandingVelocity, 0.1f));
	Send(BossGameplayTags::Event_Dash_End);
	Send(BossGameplayTags::Event_Recovery);
	Movement->TickComponent(0.01f, LEVELTICK_All, nullptr);
	const float InitialSlideSpeed = Movement->Velocity.Size2D();
	TestTrue(TEXT("First slide frame continues dash speed"), FMath::IsNearlyEqual(InitialSlideSpeed, 5000.0f, 50.0f));
	for (int32 Frame = 0; Frame < 20; ++Frame) { Movement->TickComponent(0.01f, LEVELTICK_All, nullptr); }
	TestTrue(TEXT("Landing slide loses most speed in its first third"), Movement->Velocity.Size2D() < InitialSlideSpeed * 0.45f);
	TestTrue(TEXT("Strong braking retains a moving tail"), Movement->Velocity.Size2D() > InitialSlideSpeed * 0.1f);
	for (int32 Frame = 0; Frame < 45; ++Frame) { Movement->TickComponent(0.01f, LEVELTICK_All, nullptr); }
	TestTrue(TEXT("Slide distance follows speed * duration * 0.3"),
		FMath::IsNearlyEqual(Boss->GetActorLocation().X - SlideStart.X, 937.5f, 30.0f));
	TestTrue(TEXT("Slide retains dash direction even if actor yaw changes"),
		FMath::IsNearlyEqual(Boss->GetActorLocation().Y, SlideStart.Y, 1.0f));
	TestTrue(TEXT("Slide finishes with zero velocity"), Movement->Velocity.Size2D() < 1.0f);
	Send(BossGameplayTags::Event_Slide_End);
	ASC->CancelAbilityHandle(Handle);
	Movement->TickComponent(0.01f, LEVELTICK_All, nullptr);
	TestFalse(TEXT("Dash cancellation removes movement sources"), Movement->HasRootMotionSources());
	Boss->SetActorRotation(FRotator::ZeroRotator);
	Target->SetActorLocation(Boss->GetActorLocation() + FVector(200, 0, 0));
	TestTrue(TEXT("Dash reactivates after cancellation"), Boss->ActivatePattern(Pattern, Handle));
	Send(BossGameplayTags::Event_Dash_Begin);
	Movement->TickComponent(0.01f, LEVELTICK_All, nullptr);
	Send(BossGameplayTags::Event_Slide_Begin);
	Movement->TickComponent(0.01f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Slide source exists before interruption"), Movement->HasRootMotionSources());
	ASC->CancelAbilityHandle(Handle);
	Movement->TickComponent(0.01f, LEVELTICK_All, nullptr);
	TestFalse(TEXT("Interrupting a live slide removes its source"), Movement->HasRootMotionSources());
	TestTrue(TEXT("Interrupting a live slide stops velocity"), Movement->Velocity.Size2D() < 1.0f);
	// 실제 Crunch 설정: 돌진 속도 3000에서 0.625초 제동해 약 563cm를 이동한다.
	DashAbility->DashSpeed = 3000.0f;
	Target->SetActorLocation(Boss->GetActorLocation() + FVector(200, 0, 0));
	TestTrue(TEXT("Crunch braking configuration activates"), Boss->ActivatePattern(Pattern, Handle));
	Send(BossGameplayTags::Event_Dash_Begin);
	Movement->TickComponent(0.005f, LEVELTICK_All, nullptr);
	const FVector CrunchSlideStart = Boss->GetActorLocation();
	Send(BossGameplayTags::Event_Slide_Begin);
	for (int32 Frame = 0; Frame < 120; ++Frame) { Movement->TickComponent(0.005f, LEVELTICK_All, nullptr); }
	TestTrue(TEXT("Braking lasts beyond 0.6 seconds"), Movement->HasRootMotionSources());
	for (int32 Frame = 0; Frame < 10; ++Frame) { Movement->TickComponent(0.005f, LEVELTICK_All, nullptr); }
	AddInfo(FString::Printf(TEXT("Crunch braking: distance=%.1f speed=%.1f duration=%.3f"),
		Boss->GetActorLocation().X - CrunchSlideStart.X, Movement->Velocity.Size2D(), DashAbility->SlideDuration));
	TestTrue(TEXT("Crunch slide stays within 500 to 600 cm"),
		Boss->GetActorLocation().X - CrunchSlideStart.X >= 500.0f
		&& Boss->GetActorLocation().X - CrunchSlideStart.X <= 600.0f);
	TestTrue(TEXT("Crunch braking ends at rest"), Movement->Velocity.Size2D() < 1.0f);
	ASC->CancelAbilityHandle(Handle);
	DashAbility->DashSpeed = 5000.0f;
	// 특수 공격도 같은 선딜 추적을 사용하지만, 이륙 이후에는 타깃/착지 목표를 다시 열지 않는다.
	UAnimSequence* RootSequence = DuplicateObject<UAnimSequence>(Original, GetTransientPackage());
	RootSequence->bEnableRootMotion = true;
	RootSequence->Notifies.Reset();
	UAnimMontage* RootMontage = UAnimMontage::CreateSlotAnimationAsDynamicMontage(RootSequence, TEXT("DefaultSlot"), 0.0f, 0.0f);
	TestTrue(TEXT("Jump test montage contains root motion"), RootMontage->HasRootMotion());
	UBlueprint* JumpBlueprint = FKismetEditorUtilities::CreateBlueprint(UBossJumpAttackAbility::StaticClass(), GetTransientPackage(),
		MakeUniqueObjectName(GetTransientPackage(), UBlueprint::StaticClass(), TEXT("BossTrackingJumpTest")), BPTYPE_Normal);
	JumpBlueprint->GeneratedClass->GetDefaultObject<UBossJumpAttackAbility>()->AttackMontage = RootMontage;
	FKismetEditorUtilities::CompileBlueprint(JumpBlueprint);
	UBossPatternData* JumpPattern = NewObject<UBossPatternData>(Boss);
	JumpPattern->AbilityClass = JumpBlueprint->GeneratedClass;
	JumpPattern->bUseHardRange = true;
	JumpPattern->HardMaxDistance = 2000.0f;
	ASC->GiveAbility(FGameplayAbilitySpec(JumpPattern->AbilityClass, 1, INDEX_NONE, JumpPattern));
	FGameplayAbilitySpecHandle JumpHandle;
	Target->SetActorLocation(Boss->GetActorLocation() + FVector(1000, 0, 0));
	if (!TestTrue(TEXT("Root-motion jump begins without pre-alignment"), Boss->ActivatePattern(JumpPattern, JumpHandle)))
	{
		World->EndPlay(EEndPlayReason::Quit);
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
		return false;
	}
	UBossJumpAttackAbility* JumpAbility = CastChecked<UBossJumpAttackAbility>(ASC->FindAbilitySpecFromHandle(JumpHandle)->GetPrimaryInstance());
	Send(BossGameplayTags::Event_Tracking_Begin);
	TestTrue(TEXT("Root-motion windup can explicitly track"), Boss->IsTrackingAttackTarget());
	Target->SetActorLocation(Boss->GetActorLocation() + FVector(0, 1000, 0));
	const FMotionWarpingTarget* WarpTarget = Boss->MotionWarping->FindWarpTarget(JumpAbility->WarpTargetName);
	if (TestNotNull(TEXT("Jump has a landing target during windup"), WarpTarget))
	{
		Send(BossGameplayTags::Event_Flight_Begin);
		const FVector LockedLanding = Boss->MotionWarping->FindWarpTarget(JumpAbility->WarpTargetName)->GetLocation();
		TestTrue(TEXT("Takeoff captures the latest player position"), LockedLanding.Equals(
			UBossJumpAttackAbility::ComputeLandingLocation(Boss->GetActorLocation(), Target->GetActorLocation(), JumpAbility->LandingOffset), 0.1f));
		TestFalse(TEXT("Takeoff locks tracking even without Commit"), Boss->IsTrackingAttackTarget());
		Target->SetActorLocation(Boss->GetActorLocation() + FVector(-1000, 0, 0));
		Send(BossGameplayTags::Event_Commit);
		Send(BossGameplayTags::Event_AttackWindow_End);
		Send(BossGameplayTags::Event_Tracking_Begin);
		TestFalse(TEXT("Flight cannot reopen tracking after late events"), Boss->IsTrackingAttackTarget());
		TestTrue(TEXT("A late Commit cannot retarget the airborne landing"),
			Boss->MotionWarping->FindWarpTarget(JumpAbility->WarpTargetName)->GetLocation().Equals(LockedLanding, 0.1f));
		Send(BossGameplayTags::Event_Flight_End);
		Send(BossGameplayTags::Event_Recovery);
		Send(BossGameplayTags::Event_Flight_Begin);
		TestTrue(TEXT("Recovery cannot reopen flight from a late Begin"), Movement->MovementMode != MOVE_Flying);
	}
	ASC->CancelAbilityHandle(JumpHandle);
	TestNull(TEXT("Jump cancellation removes the landing target"), Boss->MotionWarping->FindWarpTarget(JumpAbility->WarpTargetName));
	TestTrue(TEXT("Cancellation permits a fresh jump"), Boss->ActivatePattern(JumpPattern, JumpHandle));
	Send(BossGameplayTags::Event_Tracking_Begin);
	TestTrue(TEXT("Fresh jump resets its committed state"), Boss->IsTrackingAttackTarget());
	ASC->CancelAbilityHandle(JumpHandle);
	Boss->SetActorRotation(FRotator::ZeroRotator);
	Movement->SetMovementMode(MOVE_Flying);
	DashAbility->SlideDuration = 0.2f;
	Target->SetActorLocation(Boss->GetActorLocation() + FVector(200, 0, 0));
	TestTrue(TEXT("Dash starts with delayed landing notify"), Boss->ActivatePattern(Pattern, Handle));
	Send(BossGameplayTags::Event_Dash_Begin);
	ADD_LATENT_AUTOMATION_COMMAND(FWaitForBossDashBrake(this, World, Boss, Target, Pattern, Handle));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitForBossMontage(this, World, Boss));
	return true;
}

#endif
