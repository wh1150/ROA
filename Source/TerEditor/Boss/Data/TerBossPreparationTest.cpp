#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Boss/Ability/TerBossAttackAbility.h"
#include "Boss/TerBossAIController.h"
#include "Boss/TerBossPatternSelectorComponent.h"
#include "Boss/TerBossGameplayTags.h"
#include "Boss/Crunch/TerCrunchBossCharacter.h"
#include "../Animation/TerMontageEditorLibrary.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet2/KismetEditorUtilities.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBossPreparationTest, "Ter.Boss.PreparationLeap",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

class FWaitForBossPreparation : public IAutomationLatentCommand
{
public:
	FWaitForBossPreparation(FAutomationTestBase* InTest, UWorld* InWorld, ACrunchBossCharacter* InBoss,
		ABossAIController* InAI, AActor* InTarget, UBossPatternData* InPattern, FGameplayAbilitySpecHandle InHandle)
		: Test(InTest), World(InWorld), Boss(InBoss), AI(InAI), Target(InTarget), Pattern(InPattern), Handle(InHandle) {}
	virtual bool Update() override
	{
		World->Tick(LEVELTICK_All, 0.01f);
		++Frames;
		const float X = Boss->GetActorLocation().X;
		bWasAirborne |= Boss->GetCharacterMovement()->IsFalling();
		if (Frames == 10) { Test->TestTrue(TEXT("Preparation remains stationary before LiftOff"), FMath::Abs(X) < 1.0f); }
		if (Boss->IsPatternActive() && Frames < 600) { return false; }
		Test->AddInfo(FString::Printf(TEXT("Leap case %d: X=%.1f yaw=%.1f frames=%d cancelled=%d"),
			Case, X, Boss->GetActorRotation().Yaw, Frames, Boss->WasLastPatternCancelled()));
		Test->TestTrue(TEXT("LiftOff produces real airborne movement"), bWasAirborne);
		Test->TestFalse(TEXT("Leap lands and completes without cancellation"), Boss->WasLastPatternCancelled());
		Test->TestFalse(TEXT("Finished leap has no remaining root motion source"), Boss->GetCharacterMovement()->HasRootMotionSources());
		Test->TestFalse(TEXT("Completed leap is grounded"), Boss->GetCharacterMovement()->IsFalling());
		Test->TestTrue(TEXT("Back leap retains facing; front leap does not turn"), FMath::Abs(Boss->GetActorRotation().Yaw) < 1.0f);
		Test->TestTrue(TEXT("Leap reaches its planned horizontal distance"), FMath::IsNearlyEqual(X, Case == 1 ? -1400.0f : 600.0f, 60.0f));
		if (++Case < 3)
		{
			Boss->SetActorLocation(FVector(0, 0, Boss->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.0f));
			Boss->SetActorRotation(FRotator::ZeroRotator);
			Boss->GetCharacterMovement()->StopMovementImmediately();
			Target->SetActorLocation(FVector(Case == 1 ? 200.0f : -200.0f, 0, 100));
			UBossAttackAbility* Ability = CastChecked<UBossAttackAbility>(Boss->GetAbilitySystemComponent()->FindAbilitySpecFromHandle(Handle)->GetPrimaryInstance());
			Pattern->HardMinDistance = Case == 1 ? 1000.0f : 0.0f;
			Pattern->HardMaxDistance = Case == 1 ? 2500.0f : 650.0f;
			if (Case == 2)
			{
				Pattern->Purpose = EBossPatternPurpose::Reposition;
				Ability->AttackMontage = Ability->PrepareOptions[0].Montage;
				Ability->RepositionMoveDistance = 600.0f;
			}
			Test->TestTrue(TEXT("Next leap case starts"), Boss->ActivatePattern(Pattern, Handle));
			Frames = 0;
			bWasAirborne = false;
			return false;
		}
		// Cancel after LiftOff: release the source and restore animation rate, but keep natural Falling.
		Target->SetActorLocation(Boss->GetActorLocation() + FVector(-200, 0, 0));
		Test->TestTrue(TEXT("Interruptible reposition starts"), Boss->ActivatePattern(Pattern, Handle));
		FGameplayEventData Event;
		Event.EventTag = BossGameplayTags::Event_Prepare_LiftOff;
		Boss->GetAbilitySystemComponent()->HandleGameplayEvent(Event.EventTag, &Event);
		Boss->GetCharacterMovement()->TickComponent(0.01f, LEVELTICK_All, nullptr);
		Boss->GetAbilitySystemComponent()->CancelAbilityHandle(Handle);
		Boss->GetCharacterMovement()->TickComponent(0.01f, LEVELTICK_All, nullptr);
		Test->TestFalse(TEXT("Cancellation clears leap root motion"), Boss->GetCharacterMovement()->HasRootMotionSources());
		Test->TestTrue(TEXT("Cancelled leap can restart"), Boss->ActivatePattern(Pattern, Handle));
		Test->TestTrue(TEXT("Restart uses normal montage rate"),
			FMath::IsNearlyEqual(Boss->GetMesh()->GetAnimInstance()->Montage_GetPlayRate(nullptr), 1.0f));
		Boss->GetAbilitySystemComponent()->CancelAbilityHandle(Handle);
		World->EndPlay(EEndPlayReason::Quit);
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
		return true;
	}
private:
	FAutomationTestBase* Test;
	UWorld* World;
	ACrunchBossCharacter* Boss;
	ABossAIController* AI;
	AActor* Target;
	UBossPatternData* Pattern;
	FGameplayAbilitySpecHandle Handle;
	int32 Frames = 0;
	int32 Case = 0;
	bool bWasAirborne = false;
};

bool FBossPreparationTest::RunTest(const FString& Parameters)
{
	const FBossLeapParams Hop = BossPrepareMovement::ToTarget(EBossPrepareMove::FrontHop, 900.0f, 300.0f);
	TestEqual(TEXT("Front hop closes to 300"), Hop.Distance, 600.0f);
	TestTrue(TEXT("Hop timing interpolates with distance"), FMath::IsNearlyEqual(Hop.Duration, 0.4375f));
	const FBossLeapParams Back = BossPrepareMovement::ToTarget(EBossPrepareMove::BackLeap, 200.0f, 1600.0f);
	TestEqual(TEXT("Back leap gains distance"), Back.Distance, 1400.0f);
	TestEqual(TEXT("Leap clamps extreme distance"), BossPrepareMovement::FromDistance(EBossPrepareMove::FrontLeap, 10000).Distance, 2500.0f);
	TestEqual(TEXT("Hop clamps small distance"), BossPrepareMovement::FromDistance(EBossPrepareMove::BackHop, 10).Distance, 150.0f);
	for (const TCHAR* Move : { TEXT("FrontHop"), TEXT("FrontLeap"), TEXT("BackHop"), TEXT("BackLeap") })
	{
		const FString Path = FString::Printf(TEXT("/Game/Ter/Boss/Crunch/Animation/AM_Crunch_%s.AM_Crunch_%s"), Move, Move);
		const UAnimMontage* Montage = LoadObject<UAnimMontage>(nullptr, *Path);
		if (!TestNotNull(FString::Printf(TEXT("%s asset exists"), Move), Montage)) { return false; }
		for (const FName Section : { FName(TEXT("Default")), FName(TEXT("Air")), FName(TEXT("Land")) })
		{
			const int32 Index = Montage->GetSectionIndex(Section);
			if (!TestTrue(TEXT("Required preparation section exists"), Index != INDEX_NONE)) { return false; }
			TestEqual(FString::Printf(TEXT("%s %s section link is saved"), Move, *Section.ToString()),
				Montage->CompositeSections[Index].NextSectionName,
				Section == TEXT("Default") ? FName(TEXT("Air")) : Section == TEXT("Air") ? FName(TEXT("Land")) : NAME_None);
		}
	}

	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/ParagonCrunch/Characters/Heroes/Crunch/Meshes/Crunch.Crunch"));
	UAnimMontage* HopAsset = LoadObject<UAnimMontage>(nullptr, TEXT("/Game/Ter/Boss/Crunch/Animation/AM_Crunch_FrontHop.AM_Crunch_FrontHop"));
	UAnimMontage* BackAsset = LoadObject<UAnimMontage>(nullptr, TEXT("/Game/Ter/Boss/Crunch/Animation/AM_Crunch_BackLeap.AM_Crunch_BackLeap"));
	if (!TestNotNull(TEXT("Mesh exists"), Mesh) || !TestNotNull(TEXT("FrontHop montage exists"), HopAsset)
		|| !TestNotNull(TEXT("BackLeap montage exists"), BackAsset)) { return false; }
	UAnimMontage* HopMontage = DuplicateObject<UAnimMontage>(HopAsset, GetTransientPackage(), TEXT("TestPrepareFrontHop"));
	UAnimMontage* BackMontage = DuplicateObject<UAnimMontage>(BackAsset, GetTransientPackage(), TEXT("TestPrepareBackLeap"));
	HopMontage->Notifies.Reset();
	BackMontage->Notifies.Reset();
	TestTrue(TEXT("Hop lift/land notifies can be authored"), UTerMontageEditorLibrary::SetPrepareNotifies(HopMontage, 4.0f / 30, 15.0f / 30));
	TestTrue(TEXT("Back leap lift/land notifies can be authored"), UTerMontageEditorLibrary::SetPrepareNotifies(BackMontage, 11.0f / 30, 45.0f / 30));
	UBossAttackAbility* Defaults;
	UBlueprint* Blueprint = FKismetEditorUtilities::CreateBlueprint(UBossAttackAbility::StaticClass(), GetTransientPackage(),
		MakeUniqueObjectName(GetTransientPackage(), UBlueprint::StaticClass(), TEXT("BossPreparationTest")), BPTYPE_Normal);
	Defaults = CastChecked<UBossAttackAbility>(Blueprint->GeneratedClass->GetDefaultObject());
	// 본 공격은 준비 이벤트를 제거한 짧은 몽타주 복사본으로 검증한다.
	Defaults->AttackMontage = DuplicateObject<UAnimMontage>(HopMontage, GetTransientPackage(), TEXT("TestPreparationAttack"));
	Defaults->AttackMontage->Notifies.Reset();
	Defaults->AttackMontage->RefreshCacheData();
	FBossPrepareOption Front;
	Front.Montage = HopMontage;
	Front.MinTargetDistance = 450;
	Front.MaxTargetDistance = 1050;
	Front.TargetDistance = 300;
	FBossPrepareOption BackOption;
	BackOption.Montage = BackMontage;
	BackOption.Move = EBossPrepareMove::BackLeap;
	BackOption.MaxTargetDistance = 999;
	BackOption.TargetDistance = 1600;
	Defaults->PrepareOptions = {Front, BackOption};
	FKismetEditorUtilities::CompileBlueprint(Blueprint);

	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();
	AActor* Floor = World->SpawnActor<AActor>();
	UBoxComponent* Box = NewObject<UBoxComponent>(Floor);
	Floor->SetRootComponent(Box);
	Box->SetBoxExtent(FVector(10000, 10000, 10));
	Box->SetCollisionProfileName(TEXT("BlockAll"));
	Box->RegisterComponent();
	Floor->SetActorLocation(FVector(0, 0, -10));
	ACrunchBossCharacter* Boss = World->SpawnActor<ACrunchBossCharacter>(FVector(0, 0, 150), FRotator::ZeroRotator);
	ABossAIController* AI = World->SpawnActor<ABossAIController>();
	AActor* Target = World->SpawnActor<AActor>();
	USceneComponent* TargetRoot = NewObject<USceneComponent>(Target);
	Target->SetRootComponent(TargetRoot);
	TargetRoot->RegisterComponent();
	Target->SetActorLocation(FVector(900, 0, 100));
	AI->Possess(Boss);
	if (!Boss->HasActorBegunPlay()) { Boss->DispatchBeginPlay(); }
	Boss->SetActorLocation(FVector(0, 0, Boss->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.0f));
	Boss->GetMesh()->SetSkeletalMesh(Mesh);
	Boss->GetMesh()->SetAnimInstanceClass(UAnimInstance::StaticClass());
	Boss->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Boss->GetAbilitySystemComponent()->InitAbilityActorInfo(Boss, Boss);
	UBossPatternData* Pattern = NewObject<UBossPatternData>(Boss);
	Pattern->AbilityClass = Blueprint->GeneratedClass;
	Pattern->bUseHardRange = true;
	Pattern->HardMaxDistance = 450;
	Boss->PatternSelector->Patterns.Add(Pattern);
	Boss->GetAbilitySystemComponent()->GiveAbility(FGameplayAbilitySpec(Pattern->AbilityClass, 1, INDEX_NONE, Pattern));
	AI->TargetActor = Target;
	AI->DecideNextAction(true);
	TestTrue(TEXT("Front preparation remains eligible beyond hard maximum"), Boss->PatternSelector->IsPatternAvailable(Pattern, 900));
	TestTrue(TEXT("Front preparation bypasses walking Approach"), AI->DesiredAction == EBossAction::Attack);
	TestFalse(TEXT("Beyond preparation maximum is unavailable"), Boss->PatternSelector->IsPatternAvailable(Pattern, 1100));
	FGameplayAbilitySpecHandle Handle;
	TestTrue(TEXT("Reserved front preparation activates"), Boss->ActivatePattern(Pattern, Handle));
	TestFalse(TEXT("Preparation disables attack tracking"), Boss->IsTrackingAttackTarget());
	ADD_LATENT_AUTOMATION_COMMAND(FWaitForBossPreparation(this, World, Boss, AI, Target, Pattern, Handle));
	return true;
}

#endif
