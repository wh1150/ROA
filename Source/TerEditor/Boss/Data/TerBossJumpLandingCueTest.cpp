#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Boss/Ability/TerBossJumpAttackAbility.h"
#include "Boss/Crunch/TerCrunchBossCharacter.h"
#include "GameplayCueNotify_Static.h"
#include "UObject/UnrealType.h"
#include "Boss/TerBossAIController.h"
#include "Boss/TerBossGameplayTags.h"
#include "Boss/TerBossPatternData.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/TargetPoint.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "NavigationSystem.h"
#include "NavMesh/NavMeshBoundsVolume.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBossJumpLandingCueTest, "Ter.Boss.JumpLandingCue",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

class FRunBossJumpLandingCue : public IAutomationLatentCommand
{
public:
	FRunBossJumpLandingCue(FAutomationTestBase* InTest, UWorld* InWorld, ACrunchBossCharacter* InBoss,
		ATargetPoint* InTarget, UBossPatternData* InPattern, FGameplayAbilitySpecHandle InHandle)
		: Test(InTest), World(InWorld), Boss(InBoss), Target(InTarget), Pattern(InPattern), Handle(InHandle)
	{
		const UBossJumpAttackAbility* Defaults = Pattern->AbilityClass->GetDefaultObject<UBossJumpAttackAbility>();
		const UGameplayCueNotify_Static* Cue = Defaults->LandingCueClass->GetDefaultObject<UGameplayCueNotify_Static>();
		GroundBreakClass = Cast<UClass>(FindFProperty<FClassProperty>(Cue->GetClass(), TEXT("GroundBreakClass"))->GetObjectPropertyValue_InContainer(Cue));
		SpawnHandle = World->AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateLambda([this](AActor* Actor)
		{
			if (Actor->IsA(GroundBreakClass) && Actor->GetOwner() == Boss)
			{
				++Landings;
				FHitResult Duplicate;
				Boss->LandedDelegate.Broadcast(Duplicate);
			}
		}));
	}

	virtual bool Update() override
	{
		World->Tick(LEVELTICK_All, 0.01f);
		++Frame;
		if (Frame == 160)
		{
			Test->TestEqual(TEXT("No landing cue in flight"), Landings, Stage == 0 ? 0 : 1);
			if (Stage == 1) { Boss->GetAbilitySystemComponent()->CancelAbilityHandle(Handle); }
		}
		if (Frame < 400) { return false; }
		Test->TestFalse(TEXT("Jump montage completes or cancels"), Boss->IsPatternActive());
		Test->TestEqual(TEXT("Each completed jump has one cue; cancellation has none"), Landings, Stage == 2 ? 2 : 1);
		FHitResult Duplicate;
		Boss->LandedDelegate.Broadcast(Duplicate);
		Test->TestEqual(TEXT("A late landing event cannot repeat a finished or cancelled cue"), Landings, Stage == 2 ? 2 : 1);
		if (Stage < 2)
		{
			++Stage;
			Frame = 0;
			Boss->SetActorLocation(FVector(0, 0, Boss->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2));
			Boss->GetCharacterMovement()->StopMovementImmediately();
			Boss->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
			Target->SetActorLocation(FVector(Stage == 2 ? 3000 : 2000, 0, 100));
			if (Test->TestTrue(TEXT("The jump can activate again"), Boss->ActivatePattern(Pattern, Handle))) { return false; }
		}
		World->RemoveOnActorSpawnedHandler(SpawnHandle);
		World->EndPlay(EEndPlayReason::Quit);
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
		return true;
	}
private:
	FAutomationTestBase* Test;
	UWorld* World;
	ACrunchBossCharacter* Boss;
	ATargetPoint* Target;
	UBossPatternData* Pattern;
	FGameplayAbilitySpecHandle Handle;
	FDelegateHandle SpawnHandle;
	UClass* GroundBreakClass;
	int32 Frame = 0;
	int32 Stage = 0;
	int32 Landings = 0;
};

bool FBossJumpLandingCueTest::RunTest(const FString& Parameters)
{
	UBossPatternData* Asset = LoadObject<UBossPatternData>(nullptr,
		TEXT("/Game/Ter/Boss/Crunch/Data/DA_Crunch_JumpAttack.DA_Crunch_JumpAttack"));
	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr,
		TEXT("/Game/ParagonCrunch/Characters/Heroes/Crunch/Meshes/Crunch.Crunch"));
	if (!TestNotNull(TEXT("Jump pattern exists"), Asset) || !TestNotNull(TEXT("Crunch mesh exists"), Mesh)
		|| !TestNotNull(TEXT("Jump GA exists"), Asset->AbilityClass.Get())) { return false; }
	const UBossJumpAttackAbility* Defaults = Cast<UBossJumpAttackAbility>(Asset->AbilityClass->GetDefaultObject());
	if (!TestNotNull(TEXT("Jump GA has its landing cue"), Defaults ? Defaults->LandingCueClass.Get() : nullptr)) { return false; }
	const UGameplayCueNotify_Static* Cue = Defaults->LandingCueClass->GetDefaultObject<UGameplayCueNotify_Static>();
	const FClassProperty* GroundProperty = FindFProperty<FClassProperty>(Cue->GetClass(), TEXT("GroundBreakClass"));
	if (!TestNotNull(TEXT("Cue exposes ground break presentation"), GroundProperty)
		|| !TestNotNull(TEXT("Cue has ground break presentation"), GroundProperty->GetObjectPropertyValue_InContainer(Cue))) { return false; }
	TestTrue(TEXT("Cue has the landing tag"), Cue->GameplayCueTag == BossGameplayTags::Cue_Crunch_JumpLanding);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();
	AActor* Floor = World->SpawnActor<AActor>(FVector(0, 0, -50), FRotator::ZeroRotator);
	UBoxComponent* Box = NewObject<UBoxComponent>(Floor);
	Floor->SetRootComponent(Box);
	Box->SetBoxExtent(FVector(5000, 5000, 50));
	Box->SetCollisionProfileName(TEXT("BlockAll"));
	Box->SetMobility(EComponentMobility::Static);
	Box->SetWorldLocation(FVector(0, 0, -50));
	Box->RegisterComponent();
	ANavMeshBoundsVolume* Bounds = World->SpawnActor<ANavMeshBoundsVolume>();
	// A runtime-spawned bounds volume has no editor brush model. Supply explicit bounds.
	UBoxComponent* NavBoundsBox = NewObject<UBoxComponent>(Bounds);
	NavBoundsBox->SetupAttachment(Bounds->GetRootComponent());
	NavBoundsBox->SetBoxExtent(FVector(4000, 2000, 500));
	NavBoundsBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	NavBoundsBox->SetCanEverAffectNavigation(false);
	NavBoundsBox->RegisterComponent();
	FNavigationSystem::AddNavigationSystemToWorld(*World, FNavigationSystemRunMode::GameMode);
	if (UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World))
	{
		Nav->OnNavigationBoundsUpdated(Bounds);
		FNavigationSystem::UpdateComponentData(*Box);
		Nav->Tick(0.01f);
		Nav->Build();
		FNavLocation Projected;
		TestTrue(TEXT("Test floor has navigation at the intended landing"),
			Nav->ProjectPointToNavigation(FVector(1800, 0, 0), Projected, FVector(10, 10, 50)));
	}
	ACrunchBossCharacter* Boss = World->SpawnActorDeferred<ACrunchBossCharacter>(
		ACrunchBossCharacter::StaticClass(), FTransform(FVector(0, 0, 100)));
	Boss->GetMesh()->SetSkeletalMesh(Mesh);
	Boss->GetMesh()->SetRelativeLocation(FVector(0, 0, -Boss->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight()));
	Boss->GetMesh()->SetRelativeRotation(FRotator(0, -90, 0));
	Boss->GetMesh()->SetAnimInstanceClass(UAnimInstance::StaticClass());
	Boss->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Boss->FinishSpawning(FTransform(FVector(0, 0, Boss->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2)));
	if (!Boss->HasActorBegunPlay()) { Boss->DispatchBeginPlay(); }
	Boss->GetAbilitySystemComponent()->InitAbilityActorInfo(Boss, Boss);
	Boss->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	ATargetPoint* Target = World->SpawnActor<ATargetPoint>(FVector(2000, 0, 100), FRotator::ZeroRotator);
	CastChecked<ABossAIController>(Boss->GetController())->TargetActor = Target;
	UBossPatternData* Pattern = DuplicateObject<UBossPatternData>(Asset, Boss);
	Pattern->CooldownTime = 0;
	Boss->GetAbilitySystemComponent()->GiveAbility(FGameplayAbilitySpec(Pattern->AbilityClass, 1, INDEX_NONE, Pattern));
	FGameplayAbilitySpecHandle Handle;
	if (!TestTrue(TEXT("Authored jump montage activates on a floor"), Boss->ActivatePattern(Pattern, Handle)))
	{
		AddInfo(CastChecked<ABossAIController>(Boss->GetController())->DecisionReason);
		World->EndPlay(EEndPlayReason::Quit);
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
		return false;
	}
	ADD_LATENT_AUTOMATION_COMMAND(FRunBossJumpLandingCue(this, World, Boss, Target, Pattern, Handle));
	return true;
}

#endif
