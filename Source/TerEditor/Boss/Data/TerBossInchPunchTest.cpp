#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Boss/Ability/TerBossInchPunchAbility.h"
#include "Boss/TerBossAttributeSet.h"
#include "Boss/TerBossAIController.h"
#include "Boss/TerBossGameplayTags.h"
#include "Boss/TerBossPatternData.h"
#include "Boss/Crunch/TerCrunchBossCharacter.h"
#include "VFX/TerPunchExplosionChain.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/TargetPoint.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Physics/TerPhysics.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBossInchPunchTest, "Ter.Boss.InchPunch",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

class FRunBossInchPunch : public IAutomationLatentCommand
{
public:
	FRunBossInchPunch(FAutomationTestBase* InTest, UWorld* InWorld, ACrunchBossCharacter* InBoss,
		ACrunchBossCharacter* InTarget, ACrunchBossCharacter* InOutside, UBossPatternData* InPattern,
		FGameplayAbilitySpecHandle InHandle)
		: Test(InTest), World(InWorld), Boss(InBoss), Target(InTarget), Outside(InOutside),
		Pattern(InPattern), Handle(InHandle)
	{
		SpawnHandle = World->AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateLambda([this](AActor* Actor)
		{
			if (Actor->IsA<ATerPunchExplosionChain>() && Actor->GetOwner() == Boss) { ++ExplosionChains; }
		}));
	}

	virtual bool Update() override
	{
		World->Tick(LEVELTICK_All, 0.01f);
		++Frame;
		UBossInchPunchAbility* Ability = Cast<UBossInchPunchAbility>(
			Boss->GetAbilitySystemComponent()->FindAbilitySpecFromHandle(Handle)->GetPrimaryInstance());
		if (Frame >= 260 && Frame <= 310 && Stage == 0)
		{
			const FTransform Box = Ability->GetExplosionTransform(Boss->GetMesh());
			Target->SetActorLocation(Box.GetLocation());
			Outside->SetActorLocation(Box.TransformPosition(FVector(0, Ability->ExplosionBoxSize.Y * 0.5 + 300, 0)));
		}
		if (Frame == 260)
		{
			const FTransform Box = Ability->GetExplosionTransform(Boss->GetMesh());
			Origin = Box.GetLocation();
			Target->SetActorLocation(Origin);
			Outside->SetActorLocation(Box.TransformPosition(FVector(0, Ability->ExplosionBoxSize.Y * 0.5 + 300, 0)));
			HealthBefore = Target->Attributes->GetHealth();
			Test->TestTrue(TEXT("GA stays active during the two-second wait"), Ability->IsActive());
		}
		if (Frame == 265)
		{
			Test->TestEqual(TEXT("No cosmetic explosion before its montage notify"), ExplosionChains, Stage);
			Test->TestEqual(TEXT("No explosion before its montage notify"), Target->Attributes->GetHealth(), HealthBefore);
		}
		if (Frame == 325)
		{
			if (Stage == 0)
			{
				Test->TestTrue(TEXT("Explosion deals exactly one hit across multiple hurtboxes"),
					FMath::IsNearlyEqual(Target->Attributes->GetHealth(), HealthBefore - Ability->ExplosionDamage));
				Test->TestEqual(TEXT("Outside the box is unharmed"), Outside->Attributes->GetHealth(), 1000.0f);
				Test->TestEqual(TEXT("Explosion excludes its owner"), Boss->Attributes->GetHealth(), 1000.0f);
				const float After = Target->Attributes->GetHealth();
				FGameplayEventData Event;
				Event.EventTag = BossGameplayTags::Event_Explosion;
				Boss->GetAbilitySystemComponent()->HandleGameplayEvent(Event.EventTag, &Event);
				Test->TestEqual(TEXT("Duplicate explosion event cannot hit twice"), Target->Attributes->GetHealth(), After);
				Test->TestEqual(TEXT("Direct presentation starts one chain, including after a duplicate event"), ExplosionChains, 1);
			}
			else
			{
				Test->TestEqual(TEXT("Cancellation prevents the pending explosion"), Target->Attributes->GetHealth(), HealthBefore);
				Test->TestEqual(TEXT("Cancellation cannot start another cosmetic chain"), ExplosionChains, 1);
			}
		}
		if (Stage == 1 && Frame == 266)
		{
			Boss->GetAbilitySystemComponent()->CancelAbilityHandle(Handle);
			FGameplayEventData Event;
			Event.EventTag = BossGameplayTags::Event_Explosion;
			Boss->GetAbilitySystemComponent()->HandleGameplayEvent(Event.EventTag, &Event);
		}
		if (Frame < 440) { return false; }
		Test->TestFalse(TEXT("Montage completion or cancellation ends the pattern"), Boss->IsPatternActive());
		if (Stage == 0)
		{
			Test->TestFalse(TEXT("Normal montage completion is not cancellation"), Boss->WasLastPatternCancelled());
			Stage = 1;
			Frame = 0;
			Target->SetActorLocation(FVector(10000, 0, 0));
			if (Test->TestTrue(TEXT("The same GA can activate again"), Boss->ActivatePattern(Pattern, Handle))) { return false; }
		}
		World->RemoveOnActorSpawnedHandler(SpawnHandle);
		World->EndPlay(EEndPlayReason::Quit);
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
		return true;
	}

private:
	FAutomationTestBase* Test;
	FDelegateHandle SpawnHandle;
	int32 ExplosionChains = 0;
	UWorld* World;
	ACrunchBossCharacter* Boss;
	ACrunchBossCharacter* Target;
	ACrunchBossCharacter* Outside;
	UBossPatternData* Pattern;
	FGameplayAbilitySpecHandle Handle;
	FVector Origin;
	float HealthBefore = 0.0f;
	int32 Frame = 0;
	int32 Stage = 0;
};

bool FBossInchPunchTest::RunTest(const FString& Parameters)
{
	UBossPatternData* Asset = LoadObject<UBossPatternData>(nullptr,
		TEXT("/Game/Ter/Boss/Crunch/Data/DA_Crunch_ExplodePunch.DA_Crunch_ExplodePunch"));
	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr,
		TEXT("/Game/ParagonCrunch/Characters/Heroes/Crunch/Meshes/Crunch.Crunch"));
	if (!TestNotNull(TEXT("Registered inch punch pattern exists"), Asset)
		|| !TestNotNull(TEXT("Crunch mesh exists"), Mesh) || !TestNotNull(TEXT("Pattern has a GA"), Asset->AbilityClass.Get())) { return false; }
	UBossInchPunchAbility* Defaults = Cast<UBossInchPunchAbility>(Asset->AbilityClass->GetDefaultObject());
	if (!TestNotNull(TEXT("GA uses the dedicated native class"), Defaults)) { return false; }
	if (!TestNotNull(TEXT("GA owns the direct explosion chain class"), Defaults->ExplosionChainClass.Get())) { return false; }
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();
	FActorSpawnParameters BossSpawn;
	BossSpawn.bDeferConstruction = true;
	BossSpawn.CustomPreSpawnInitialization = [Mesh](AActor* Actor)
	{
		USkeletalMeshComponent* BossMesh = CastChecked<ACrunchBossCharacter>(Actor)->GetMesh();
		// Deferred construction alone still registers native components before returning.
		BossMesh->SetSkeletalMesh(Mesh);
		BossMesh->SetAnimInstanceClass(UAnimInstance::StaticClass());
	};
	ACrunchBossCharacter* Boss = World->SpawnActor<ACrunchBossCharacter>(
		ACrunchBossCharacter::StaticClass(), FTransform::Identity, BossSpawn);
	Boss->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Boss->FinishSpawning(FTransform::Identity);
	if (!Boss->HasActorBegunPlay()) { Boss->DispatchBeginPlay(); }
	Boss->GetAbilitySystemComponent()->InitAbilityActorInfo(Boss, Boss);
	// The attack now requires a grounded boss. Keep this isolated montage test stationary.
	Boss->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	Boss->GetCharacterMovement()->SetComponentTickEnabled(false);
	ATargetPoint* AimTarget = World->SpawnActor<ATargetPoint>(FVector(250, 0, 0), FRotator::ZeroRotator);
	CastChecked<ABossAIController>(Boss->GetController())->TargetActor = AimTarget;
	const auto SpawnTarget = [World, BossSpawn]()
	{
		const FTransform Transform(FVector(10000, 0, 0));
		FActorSpawnParameters TargetSpawn = BossSpawn;
		TargetSpawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ACrunchBossCharacter* Target = World->SpawnActor<ACrunchBossCharacter>(
			ACrunchBossCharacter::StaticClass(), Transform, TargetSpawn);
		Target->FinishSpawning(Transform);
		if (!Target->HasActorBegunPlay()) { Target->DispatchBeginPlay(); }
		Target->GetCharacterMovement()->DisableMovement();
		Target->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Target->GetCapsuleComponent()->SetCollisionObjectType(TerObjectType::Player);
		Target->GetCapsuleComponent()->SetCollisionResponseToAllChannels(ECR_Overlap);
		return Target;
	};
	ACrunchBossCharacter* Target = SpawnTarget();
	ACrunchBossCharacter* Outside = SpawnTarget();
	USphereComponent* ExtraHurtbox = NewObject<USphereComponent>(Target);
	ExtraHurtbox->InitSphereRadius(50);
	ExtraHurtbox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	ExtraHurtbox->SetCollisionObjectType(TerObjectType::Player);
	ExtraHurtbox->SetCollisionResponseToAllChannels(ECR_Overlap);
	ExtraHurtbox->SetupAttachment(Target->GetRootComponent());
	ExtraHurtbox->RegisterComponent();
	UBossPatternData* Pattern = DuplicateObject<UBossPatternData>(Asset, Boss);
	Pattern->CooldownTime = 0;
	Boss->GetAbilitySystemComponent()->GiveAbility(FGameplayAbilitySpec(Pattern->AbilityClass, 1, INDEX_NONE, Pattern));
	FGameplayAbilitySpecHandle Handle;
	if (!TestTrue(TEXT("Authored montage ability activates"), Boss->ActivatePattern(Pattern, Handle)))
	{
		World->EndPlay(EEndPlayReason::Quit);
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
		return false;
	}
	ADD_LATENT_AUTOMATION_COMMAND(FRunBossInchPunch(this, World, Boss, Target, Outside, Pattern, Handle));
	return true;
}

#endif
