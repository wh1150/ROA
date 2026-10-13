#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Boss/Ability/TerBossAttackAbility.h"
#include "Boss/TerBossAIController.h"
#include "Boss/TerBossGameplayTags.h"
#include "Boss/TerBossPatternData.h"
#include "Boss/TerBossPatternSelectorComponent.h"
#include "Boss/Crunch/TerCrunchBossCharacter.h"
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBossWindupApproachTest, "Ter.Boss.WindupApproach",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

class FTickBossWindupApproach : public IAutomationLatentCommand
{
public:
	FTickBossWindupApproach(FAutomationTestBase* InTest, UWorld* InWorld, ACrunchBossCharacter* InBoss,
		ACrunchBossCharacter* InTarget, FGameplayAbilitySpecHandle InHandle)
		: Test(InTest), World(InWorld), Boss(InBoss), Target(InTarget), Handle(InHandle) {}
	virtual bool Update() override
	{
		// AnimInstance only advances once per engine frame; do not loop World::Tick inside RunTest.
		World->Tick(LEVELTICK_All, 0.01f);
		++Frames;
		if (Frames == 1 || Frames == 26 || Frames == 41)
		{
			ABossAIController* AI = Cast<ABossAIController>(Boss->GetController());
			const FGameplayAbilitySpec* Spec = Boss->GetAbilitySystemComponent()->FindAbilitySpecFromHandle(Handle);
			UBossAttackAbility* Ability = Cast<UBossAttackAbility>(Spec->GetPrimaryInstance());
			Test->AddInfo(FString::Printf(TEXT("Frame %d: AI tick=%d tracking=%d speed=%.1f active=%d rootScale=%.2f phase=%d"),
				Frames, AI && AI->IsActorTickEnabled(), Boss->IsTrackingAttackTarget(), Ability->WindupApproachSpeed,
				Spec->IsActive(), Boss->GetAnimRootMotionTranslationScale(), static_cast<int32>(Ability->AttackPhase)));
		}
		if (Frames == 25)
		{
			Start = Boss->GetActorLocation();
			Target->SetActorLocation(Start + FVector(200, 0, 0));
		}
		if (Frames == 40)
		{
			UAbilitySystemComponent* ASC = Boss->GetAbilitySystemComponent();
			const UBossAttackAbility* Ability = Cast<UBossAttackAbility>(ASC->FindAbilitySpecFromHandle(Handle)->GetPrimaryInstance());
			Test->TestTrue(TEXT("Close target suppresses displacement while montage keeps playing"),
				FVector::Dist2D(Start, Boss->GetActorLocation()) < 4.0f && Boss->GetMesh()->GetAnimInstance()->Montage_IsPlaying(Ability->AttackMontage));
			Close = Boss->GetActorLocation();
			Target->SetActorLocation(Close + FVector(1000, 0, 0));
		}
		if (Frames == 65)
		{
			Test->AddInfo(FString::Printf(TEXT("Approach: initial %.2fcm, close %.2fcm, retreat %.2fcm"),
				Start.X, Close.X, Boss->GetActorLocation().X));
			Test->TestTrue(TEXT("Retreat resumes approach in the same attack"),
				FVector::Dist2D(Close, Boss->GetActorLocation()) > 10.0f && Boss->IsPatternActive());
		}
		if (Frames < 95) { return false; }
		Test->TestTrue(TEXT("Actual movement budget caps approach"), Boss->GetActorLocation().X <= 103.0f);
		UAbilitySystemComponent* ASC = Boss->GetAbilitySystemComponent();
		FGameplayEventData Event;
		Event.EventTag = BossGameplayTags::Event_Commit;
		ASC->HandleGameplayEvent(Event.EventTag, &Event);
		Test->TestFalse(TEXT("Commit ends tracking"), Boss->IsTrackingAttackTarget());
		Test->TestEqual(TEXT("Commit restores root motion scale"), Boss->GetAnimRootMotionTranslationScale(), 1.0f);
		ASC->CancelAbilityHandle(Handle);
		Test->TestEqual(TEXT("Cancellation leaves root motion scale restored"), Boss->GetAnimRootMotionTranslationScale(), 1.0f);
		World->EndPlay(EEndPlayReason::Quit);
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
		return true;
	}
private:
	FAutomationTestBase* Test;
	UWorld* World;
	ACrunchBossCharacter* Boss;
	ACrunchBossCharacter* Target;
	FGameplayAbilitySpecHandle Handle;
	FVector Start = FVector::ZeroVector;
	FVector Close = FVector::ZeroVector;
	int32 Frames = 0;
};

bool FBossWindupApproachTest::RunTest(const FString& Parameters)
{
	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/ParagonCrunch/Characters/Heroes/Crunch/Meshes/Crunch.Crunch"));
	UAnimSequence* Sequence = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Ter/Boss/Crunch/Animation/Prototypes/AS_Basic01MovingWindup_v004.AS_Basic01MovingWindup_v004"));
	if (!TestNotNull(TEXT("Crunch mesh"), Mesh) || !TestNotNull(TEXT("Moving windup sequence"), Sequence)) { return false; }
	UAnimMontage* Montage = UAnimMontage::CreateSlotAnimationAsDynamicMontage(Sequence, TEXT("DefaultSlot"), 0.0f, 0.0f, 1.0f, 2);
	UBlueprint* Blueprint = FKismetEditorUtilities::CreateBlueprint(UBossAttackAbility::StaticClass(), GetTransientPackage(),
		MakeUniqueObjectName(GetTransientPackage(), UBlueprint::StaticClass(), TEXT("WindupApproachTest")), BPTYPE_Normal);
	UBossAttackAbility* Defaults = Cast<UBossAttackAbility>(Blueprint->GeneratedClass->GetDefaultObject());
	TestEqual(TEXT("Other attacks remain opt-in"), Defaults->WindupApproachSpeed, 0.0f);
	Defaults->AttackMontage = Montage;
	Defaults->WindupApproachSpeed = 160.0f;
	Defaults->WindupApproachMaxDistance = 100.0f;
	Defaults->WindupApproachStopDistance = 250.0f;
	FKismetEditorUtilities::CompileBlueprint(Blueprint);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();
	ACrunchBossCharacter* Boss = World->SpawnActor<ACrunchBossCharacter>();
	ABossAIController* AI = World->SpawnActor<ABossAIController>();
	ACrunchBossCharacter* Target = World->SpawnActor<ACrunchBossCharacter>(FVector(400, 0, 0), FRotator::ZeroRotator);
	Target->SetActorEnableCollision(false);
	AI->Possess(Boss);
	if (!AI->HasActorBegunPlay()) { AI->DispatchBeginPlay(); }
	// The isolated world has no GameMode to dispatch controller BeginPlay.
	AI->SetActorTickEnabled(true);
	TestTrue(TEXT("Controller tick drives the approach"), AI->IsActorTickEnabled());
	TestTrue(TEXT("Controller tick is registered with the test world"), AI->PrimaryActorTick.IsTickFunctionRegistered());
	if (!Boss->HasActorBegunPlay()) { Boss->DispatchBeginPlay(); }
	Boss->GetMesh()->SetSkeletalMesh(Mesh);
	Boss->GetMesh()->SetRelativeRotation(FRotator(0, -90, 0));
	Boss->GetMesh()->SetAnimInstanceClass(UAnimInstance::StaticClass());
	Boss->GetMesh()->GetAnimInstance()->SetRootMotionMode(ERootMotionMode::RootMotionFromMontagesOnly);
	Boss->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
	UAbilitySystemComponent* ASC = Boss->GetAbilitySystemComponent();
	ASC->InitAbilityActorInfo(Boss, Boss);
	UBossPatternData* Pattern = NewObject<UBossPatternData>(Boss);
	Pattern->AbilityClass = Blueprint->GeneratedClass;
	Pattern->bUseHardRange = true;
	Pattern->HardMaxDistance = 350.0f;
	Boss->PatternSelector->Patterns.Add(Pattern);
	ASC->GiveAbility(FGameplayAbilitySpec(Pattern->AbilityClass, 1, INDEX_NONE, Pattern));
	AI->TargetActor = Target;
	FGameplayAbilitySpecHandle Handle;
	const bool bActivated = Boss->ActivatePattern(Pattern, Handle);
	TestTrue(TEXT("Windup starts beyond stationary execution range"), bActivated);
	if (bActivated)
	{
		UBossAttackAbility* Ability = Cast<UBossAttackAbility>(ASC->FindAbilitySpecFromHandle(Handle)->GetPrimaryInstance());
		const auto Send = [ASC](FGameplayTag Tag) { FGameplayEventData Event; Event.EventTag = Tag; ASC->HandleGameplayEvent(Tag, &Event); };
		Send(BossGameplayTags::Event_Tracking_Begin);
		ADD_LATENT_AUTOMATION_COMMAND(FTickBossWindupApproach(this, World, Boss, Target, Handle));
		return true;
	}
	World->EndPlay(EEndPlayReason::Quit);
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#endif
