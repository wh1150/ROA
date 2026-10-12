#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Boss/Crunch/CrunchBossCharacter.h"
#include "Boss/BossAttributeSet.h"
#include "AI/Combat/AIHurtboxComponent.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "PhysicsEngine/BodyInstance.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCrunchLeftLegHitTest, "Ter.Boss.CrunchLeftLegHit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCrunchLeftLegHitTest::RunTest(const FString& Parameters)
{
	UStaticMesh* Weapon = LoadObject<UStaticMesh>(nullptr,
		TEXT("/Game/Ter/Item/Definition/PresenterActor/Mesh/Katana/SM_Katana01.SM_Katana01"));
	if (!TestNotNull(TEXT("Katana mesh"), Weapon)) return false;
	TestNotNull(TEXT("Blade_Base socket exists"), Weapon->FindSocket(TEXT("Blade_Base")));
	TestNotNull(TEXT("Blade_Tip socket exists"), Weapon->FindSocket(TEXT("Blade_Tip")));

	UClass* BossClass = LoadClass<ACrunchBossCharacter>(nullptr,
		TEXT("/Game/Ter/Boss/Crunch/BP_BossCrunch.BP_BossCrunch_C"));
	if (!TestNotNull(TEXT("Crunch Blueprint"), BossClass)) return false;
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT
	{
		World->EndPlay(EEndPlayReason::Quit);
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	};
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();
	ACrunchBossCharacter* Boss = World->SpawnActor<ACrunchBossCharacter>(BossClass);
	if (!TestNotNull(TEXT("Crunch spawned"), Boss)) return false;
	if (!Boss->HasActorBegunPlay()) Boss->DispatchBeginPlay();
	USkeletalMeshComponent* Mesh = Boss->GetMesh();
	Mesh->RefreshBoneTransforms();
	TArray<FHitResult> AttackHits;
	World->SweepMultiByProfile(AttackHits, Boss->GetActorLocation(), Boss->GetActorLocation(), FQuat::Identity,
		TEXT("PlayerAttack"), FCollisionShape::MakeSphere(500.0f), FCollisionQueryParams());
	bool bFoundHurtbox = false;
	for (const FHitResult& AttackHit : AttackHits)
	{
		TestTrue(TEXT("Player attack excludes movement capsule"), AttackHit.GetComponent() != Boss->GetCapsuleComponent());
		bFoundHurtbox |= Cast<UAIHurtboxComponent>(AttackHit.GetComponent()) != nullptr;
	}
	TestTrue(TEXT("Player attack still detects Crunch hurtboxes"), bFoundHurtbox);

	auto HitRegion = [Boss](EAIHitRegion Region, float Damage = 15.0f)
	{
		UAIHurtboxComponent* Hurtbox = nullptr;
		for (UAIHurtboxComponent* Box : Boss->Hurtboxes)
		{
			if (Box->Region == Region) { Hurtbox = Box; break; }
		}
		FTerCombatHitDispatchParams Hit;
		Hit.SourceAbilitySystem = Boss->GetAbilitySystemComponent();
		Hit.Target = Boss;
		Hit.FixedDamage = Damage;
		Hit.AttackDirection = FVector::ForwardVector;
		Hit.HitResult = FHitResult(Boss, Hurtbox, Hurtbox->GetComponentLocation(), -Hit.AttackDirection);
		return FTerCombatHitDispatcher::Dispatch(Hit);
	};
	TestTrue(TEXT("Body hit resolves"), HitRegion(EAIHitRegion::Body));
	TestFalse(TEXT("Body hit does not simulate left leg"), Mesh->IsSimulatingPhysics(TEXT("thigh_l")));
	const EAIHitRegion Regions[] = { EAIHitRegion::LeftArm, EAIHitRegion::RightArm, EAIHitRegion::LeftLeg, EAIHitRegion::RightLeg };
	const FName Roots[] = { TEXT("upperarm_l"), TEXT("upperarm_r"), TEXT("thigh_l"), TEXT("thigh_r") };
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Regions); ++Index)
	{
		const float HealthBefore = Boss->Attributes->GetHealth();
		TestTrue(TEXT("Limb hit resolves"), HitRegion(Regions[Index]));
		TestTrue(TEXT("Limb hit applies health damage"), Boss->Attributes->GetHealth() < HealthBefore);
		TestTrue(TEXT("Struck limb simulates"), Mesh->IsSimulatingPhysics(Roots[Index]));
		if (Regions[Index] == EAIHitRegion::LeftLeg || Regions[Index] == EAIHitRegion::RightLeg)
		{
			TestFalse(TEXT("Left foot remains animated"), Mesh->IsSimulatingPhysics(TEXT("foot_l")));
			TestFalse(TEXT("Right foot remains animated"), Mesh->IsSimulatingPhysics(TEXT("foot_r")));
		}
		for (FName Root : Roots)
		{
			if (Root != Roots[Index]) TestFalse(TEXT("Unstruck limb remains kinematic"), Mesh->IsSimulatingPhysics(Root));
		}
		TestFalse(TEXT("Pelvis remains kinematic"), Mesh->IsSimulatingPhysics(TEXT("pelvis")));
		TestFalse(TEXT("Torso remains kinematic"), Mesh->IsSimulatingPhysics(TEXT("spine_03")));
		Boss->Tick(Boss->RightArmHitDuration + 0.01f);
		TestFalse(TEXT("Limb returns to animation"), Mesh->IsSimulatingPhysics(Roots[Index]));
		TestFalse(TEXT("Feedback tick stops"), Boss->IsActorTickEnabled());
	}
	HitRegion(EAIHitRegion::LeftArm);
	Boss->Tick(Boss->RightArmHitDuration * 0.75f);
	HitRegion(EAIHitRegion::RightLeg);
	Boss->Tick(Boss->RightArmHitDuration * 0.5f);
	TestFalse(TEXT("Earlier arm hit finishes independently"), Mesh->IsSimulatingPhysics(TEXT("upperarm_l")));
	TestTrue(TEXT("Later leg hit continues"), Mesh->IsSimulatingPhysics(TEXT("thigh_r")));
	HitRegion(EAIHitRegion::RightLeg);
	Boss->Tick(Boss->RightArmHitDuration * 0.75f);
	TestTrue(TEXT("Repeated hit restarts limb duration"), Mesh->IsSimulatingPhysics(TEXT("thigh_r")));
	Boss->Tick(Boss->RightArmHitDuration);
	TestFalse(TEXT("Zero damage request is ignored"), HitRegion(EAIHitRegion::LeftLeg, 0.0f));
	TestFalse(TEXT("Zero health damage does not shake the leg"), Mesh->IsSimulatingPhysics(TEXT("thigh_l")));
	Boss->HitVelocityChangeAtReferenceDamage = 0.0f;
	TestTrue(TEXT("Damage resolves with zero feedback speed"), HitRegion(EAIHitRegion::LeftLeg));
	TestFalse(TEXT("Zero feedback speed does not enable physics"), Mesh->IsSimulatingPhysics(TEXT("thigh_l")));
	return true;
}

// 상태 플래그뿐 아니라 실제 골격의 좌우 변위를 엔진 프레임마다 측정한다.
// 동일한 물리 상태에서 충격을 상쇄한 보스를 대조군으로 사용해 중력/드라이브 움직임을 제외한다.
class FMeasureCrunchLegRecoil : public IAutomationLatentCommand
{
public:
	FMeasureCrunchLegRecoil(FAutomationTestBase* InTest, EAIHitRegion InRegion, FName InRoot, FName InTip, float InSide)
		: Test(InTest), Region(InRegion), Root(InRoot), Tip(InTip), Side(InSide) {}

	virtual bool Update() override
	{
		if (!World)
		{
			UClass* BossClass = LoadClass<ACrunchBossCharacter>(nullptr,
				TEXT("/Game/Ter/Boss/Crunch/BP_BossCrunch.BP_BossCrunch_C"));
			if (!Test->TestNotNull(TEXT("Recoil Crunch class"), BossClass)) return true;
			World = UWorld::CreateWorld(EWorldType::Game, false);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			for (int32 Index = 0; Index < 3; ++Index)
			{
				Bosses[Index] = World->SpawnActor<ACrunchBossCharacter>(BossClass,
					FVector(Index * 1000.0f, 0.0f, 0.0f), FRotator::ZeroRotator);
				if (!Test->TestNotNull(TEXT("Recoil Crunch spawned"), Bosses[Index]))
				{
					TearDown();
					return true;
				}
				ACrunchBossCharacter* Boss = Bosses[Index];
				if (!Boss->HasActorBegunPlay()) Boss->DispatchBeginPlay();
				// 실제 HP 피해 15/30에 대한 속도 변화량 120/240cm/s를 측정한다.
				Boss->Armor->InitArmor(0, 0, 0, 0.0f);
				Boss->GetCharacterMovement()->DisableMovement();
				USkeletalMeshComponent* Mesh = Boss->GetMesh();
				Mesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
				Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
				Mesh->RefreshBoneTransforms();
				Test->TestTrue(TEXT("Recoil measurement bone exists"), Mesh->GetBoneIndex(Tip) != INDEX_NONE);
				Boss->HitReferenceDamage = 15.0f;
				Boss->HitVelocityChangeAtReferenceDamage = 120.0f;
				UAIHurtboxComponent* Hurtbox = nullptr;
				for (UAIHurtboxComponent* Box : Boss->Hurtboxes)
				{
					if (Box->Region == Region) { Hurtbox = Box; break; }
				}
				FTerCombatHitDispatchParams Hit;
				Hit.SourceAbilitySystem = Boss->GetAbilitySystemComponent();
				Hit.Target = Boss;
				Hit.FixedDamage = Index == 2 ? 30.0f : 15.0f;
				Hit.HitResult = FHitResult(Boss, Hurtbox, Hurtbox->GetComponentLocation(), FVector::UpVector);
				const float HealthBefore = Boss->Attributes->GetHealth();
				Test->TestTrue(TEXT("Recoil hit resolved"), FTerCombatHitDispatcher::Dispatch(Hit));
				Test->TestEqual(TEXT("Calibrated actual HP damage"), HealthBefore - Boss->Attributes->GetHealth(), Hit.FixedDamage);
				if (Index == 0)
				{
					// 대조군도 같은 시뮬레이션/복귀를 수행하되 타격 반동만 상쇄한다.
					Mesh->AddImpulseAtLocation(-Boss->GetActorRightVector() * Side
						* Mesh->GetBodyInstance(Root)->GetBodyMass() * Boss->HitVelocityChangeAtReferenceDamage,
						Mesh->GetSocketLocation(Tip), Root);
				}
			}
			return false;
		}
		World->Tick(LEVELTICK_All, 1.0f / 60.0f);
		auto RelativeBone = [](ACrunchBossCharacter* Boss, FName Bone)
		{
			USkeletalMeshComponent* Mesh = Boss->GetMesh();
			return Mesh->GetBoneTransform(Mesh->GetBoneIndex(Bone)).GetLocation() - Boss->GetActorLocation();
		};
		for (int32 Index = 1; Index < 3; ++Index)
		{
			const FVector FootDelta = RelativeBone(Bosses[Index], Tip) - RelativeBone(Bosses[0], Tip);
			MaxSideways[Index - 1] = FMath::Max(MaxSideways[Index - 1], FMath::Abs(FVector::DotProduct(FootDelta, Bosses[Index]->GetActorRightVector())));
			for (FName Bone : { FName("pelvis"), FName("spine_03"), FName("hand_l"), FName("hand_r"), FName("foot_l"), FName("foot_r") })
			{
				if (Bone == Tip) continue;
				MaxOtherMovement = FMath::Max(MaxOtherMovement,
					(RelativeBone(Bosses[Index], Bone) - RelativeBone(Bosses[0], Bone)).Size());
			}
		}
		if (++Frames < FMath::CeilToInt(Bosses[1]->RightArmHitDuration * 60.0f) + 2) return false;
		Test->AddInfo(FString::Printf(TEXT("%s sideways delta: damage15=%.4f cm, damage30=%.4f cm; other bones=%.4f cm"),
			*Tip.ToString(), MaxSideways[0], MaxSideways[1], MaxOtherMovement));
		Test->TestTrue(TEXT("Velocity change moves the struck limb sideways"), MaxSideways[0] > 0.01f);
		Test->TestTrue(TEXT("Higher damage also moves the struck limb sideways"), MaxSideways[1] > 0.01f);
		Test->TestTrue(TEXT("Other limbs, feet and torso stay with the control pose"), MaxOtherMovement < 0.1f);
		Test->TestFalse(TEXT("Limb simulation ends"), Bosses[1]->GetMesh()->IsSimulatingPhysics(Root));
		TearDown();
		return true;
	}

private:
	void TearDown()
	{
		World->EndPlay(EEndPlayReason::Quit);
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
		World = nullptr;
	}
	FAutomationTestBase* Test;
	EAIHitRegion Region;
	FName Root;
	FName Tip;
	float Side;
	UWorld* World = nullptr;
	ACrunchBossCharacter* Bosses[3] = {};
	int32 Frames = 0;
	float MaxSideways[2] = {};
	float MaxOtherMovement = 0.0f;
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCrunchLeftLegRecoilTest, "Ter.Boss.CrunchLeftLegRecoil",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCrunchLeftLegRecoilTest::RunTest(const FString& Parameters)
{
	FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FMeasureCrunchLegRecoil>(this, EAIHitRegion::LeftArm, TEXT("upperarm_l"), TEXT("hand_l"), -1.0f));
	FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FMeasureCrunchLegRecoil>(this, EAIHitRegion::RightArm, TEXT("upperarm_r"), TEXT("hand_r"), 1.0f));
	FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FMeasureCrunchLegRecoil>(this, EAIHitRegion::LeftLeg, TEXT("thigh_l"), TEXT("calf_l"), -1.0f));
	FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FMeasureCrunchLegRecoil>(this, EAIHitRegion::RightLeg, TEXT("thigh_r"), TEXT("calf_r"), 1.0f));
	return true;
}

#endif
