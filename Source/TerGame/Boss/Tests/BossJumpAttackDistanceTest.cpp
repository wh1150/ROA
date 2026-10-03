#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Boss/BossAIController.h"
#include "Boss/BossJumpAttackAbility.h"
#include "Boss/BossPatternData.h"
#include "Boss/Crunch/CrunchBossCharacter.h"
#include "AbilitySystemComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBossJumpDistanceTest, "Ter.Boss.JumpAttack.Distances",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

namespace BossJumpDistanceTest
{
	const TCHAR* BossClassPath = TEXT("/Game/Ter/Boss/Crunch/BP_BossCrunch.BP_BossCrunch_C");
	// GA 이름이 바뀌어도 되도록 패턴 DA가 가리키는 Ability Class를 사용한다.
	const TCHAR* PatternPath = TEXT("/Game/Ter/Boss/Crunch/Data/DA_Crunch_Heavy03.DA_Crunch_Heavy03");
	// 근거리 백도약 준비와 준비 없이 실행되는 경계를 함께 확인한다.
	const float Distances[] = {500.0f, 750.0f, 1000.0f, 1250.0f, 1500.0f};
	// Skew Warp의 착지 오차 허용치(cm). 보스 캡슐 반지름(약 112)보다 충분히 작다.
	const float Tolerance = 50.0f;
	// 착지 시 바닥 높이 허용치(cm). 이보다 높으면 공중에 떠 보인다.
	const float GroundTolerance = 5.0f;
	const int32 MaxFrames = 60 * 8;
}

// 거리마다 임시 월드를 만들고 엔진 프레임당 한 번 Tick하며 실제 Montage/Root Motion/Motion Warping 결과를 측정한다.
class FRunBossJumpAtDistances : public IAutomationLatentCommand
{
public:
	explicit FRunBossJumpAtDistances(FAutomationTestBase* InTest) : Test(InTest) {}

	virtual bool Update() override
	{
		if (!World)
		{
			if (Index >= UE_ARRAY_COUNT(BossJumpDistanceTest::Distances))
			{
				return true;
			}
			if (!SetUp(BossJumpDistanceTest::Distances[Index]))
			{
				TearDown();
				++Index;
			}
			return false;
		}
		World->Tick(LEVELTICK_All, 1.0f / 60.0f);
		const FGameplayAbilitySpec* Spec = Boss->GetAbilitySystemComponent()->FindAbilitySpecFromHandle(Handle);
		const UBossAttackAbility* Ability = Spec ? Cast<UBossAttackAbility>(Spec->GetPrimaryInstance()) : nullptr;
		// 본 공격의 상승/하강 분포는 백도약 준비가 끝난 위치를 기준으로 측정한다.
		if (Ability && Ability->AttackPhase == EBossAttackPhase::Preparation)
		{
			if (++PreparationFrames < BossJumpDistanceTest::MaxFrames) { return false; }
			Test->AddError(TEXT("Jump preparation did not finish"));
			TearDown();
			++Index;
			return false;
		}
		if (bStartAttackMeasurement)
		{
			StartLocation = Boss->GetActorLocation();
			bStartAttackMeasurement = false;
		}
		++Frames;
		const float Height = Boss->GetActorLocation().Z - StartLocation.Z;
		if (Height > MaxHeight)
		{
			MaxHeight = Height;
			TravelAtApex = FVector::Dist2D(Boss->GetActorLocation(), StartLocation);
		}
		// Flight.End(착지 프레임)에서 Flying이 풀릴 때 이미 바닥에 있어야 하고, 그 뒤로 다시 뜨면 안 된다.
		const bool bFlying = Boss->GetCharacterMovement()->MovementMode == MOVE_Flying;
		if (bWasFlying && !bFlying && !bFlightEnded)
		{
			bFlightEnded = true;
			HeightAtFlightEnd = Height;
		}
		if (bFlightEnded)
		{
			MaxHeightAfterLanding = FMath::Max(MaxHeightAfterLanding, Height);
		}
		bWasFlying = bFlying;
		const bool bEnded = !Spec || !Spec->IsActive();
		const bool bSettled = bEnded && Boss->GetCharacterMovement()->MovementMode == MOVE_Walking;
		if (!bSettled && Frames < BossJumpDistanceTest::MaxFrames)
		{
			return false;
		}
		const float Distance = BossJumpDistanceTest::Distances[Index];
		const FVector Final = Boss->GetActorLocation();
		const float Error = FVector::Dist2D(Final, ExpectedLanding);
		const float Travel = FVector::Dist2D(Final, StartLocation);
		const float ApexShare = Travel > 1.0f ? TravelAtApex / Travel : 0.0f;
		Test->AddInfo(FString::Printf(TEXT("Distance %.0f: landed %.1f from expected, travel %.1f, max height %.1f, travel at apex %.0f%%, height at flight end %.1f, max after landing %.1f, %.2fs"),
			Distance, Error, Travel, MaxHeight, ApexShare * 100.0f, HeightAtFlightEnd, MaxHeightAfterLanding, Frames / 60.0f));
		Test->TestTrue(FString::Printf(TEXT("%.0f: on the ground when flight ends (%.1f)"), Distance, HeightAtFlightEnd),
			bFlightEnded && FMath::Abs(HeightAtFlightEnd) <= BossJumpDistanceTest::GroundTolerance);
		Test->TestTrue(FString::Printf(TEXT("%.0f: stays on the ground after landing (%.1f)"), Distance, MaxHeightAfterLanding),
			MaxHeightAfterLanding <= BossJumpDistanceTest::GroundTolerance);
		// 수평 이동이 상승/하강에 고르게 나뉘어야 한다 (최고점에서 전체 이동의 35~70%).
		Test->TestTrue(FString::Printf(TEXT("%.0f: travel is spread over the jump (%.0f%% at apex)"), Distance, ApexShare * 100.0f),
			ApexShare > 0.35f && ApexShare < 0.7f);
		if (!bEnded)
		{
			const UAnimInstance* Anim = Boss->GetMesh()->GetAnimInstance();
			const UAnimMontage* Montage = Anim ? Anim->GetCurrentActiveMontage() : nullptr;
			Test->AddInfo(FString::Printf(TEXT("  still active: montage %s pos %.2f / %.2f section %s"),
				*GetNameSafe(Montage), Montage ? Anim->Montage_GetPosition(Montage) : -1.0f, Montage ? Montage->GetPlayLength() : -1.0f,
				Montage ? *Anim->Montage_GetCurrentSection(Montage).ToString() : TEXT("-")));
		}
		Test->TestTrue(FString::Printf(TEXT("%.0f: ability ended"), Distance), bEnded);
		Test->TestEqual(FString::Printf(TEXT("%.0f: back to walking"), Distance),
			(int32)Boss->GetCharacterMovement()->MovementMode, (int32)MOVE_Walking);
		Test->TestTrue(FString::Printf(TEXT("%.0f: landed near target (error %.1f)"), Distance, Error), Error <= BossJumpDistanceTest::Tolerance);
		Test->TestTrue(FString::Printf(TEXT("%.0f: actually left the ground (%.1f)"), Distance, MaxHeight), MaxHeight > 100.0f);
		TearDown();
		++Index;
		return false;
	}

private:
	bool SetUp(float Distance)
	{
		UClass* BossClass = LoadClass<ACrunchBossCharacter>(nullptr, BossJumpDistanceTest::BossClassPath);
		const UBossPatternData* Pattern = LoadObject<UBossPatternData>(nullptr, BossJumpDistanceTest::PatternPath);
		UClass* AbilityClass = Pattern && Pattern->AbilityClass && Pattern->AbilityClass->IsChildOf(UBossJumpAttackAbility::StaticClass())
			? Pattern->AbilityClass.Get() : nullptr;
		if (!Test->TestNotNull(TEXT("BP_BossCrunch class"), BossClass) || !Test->TestNotNull(TEXT("Jump ability class from DA_Crunch_Heavy03"), AbilityClass))
		{
			return false;
		}
		World = UWorld::CreateWorld(EWorldType::Game, false);
		FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
		Context.SetCurrentWorld(World);
		World->InitializeActorsForPlay(FURL());
		World->BeginPlay();

		// 넓은 바닥. 착지 후 Falling -> Walking 전환에 필요하다.
		AStaticMeshActor* Floor = World->SpawnActor<AStaticMeshActor>(FVector(0.0f, 0.0f, -50.0f), FRotator::ZeroRotator);
		Floor->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
		Floor->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		Floor->SetActorScale3D(FVector(200.0f, 200.0f, 1.0f));

		Boss = World->SpawnActor<ACrunchBossCharacter>(BossClass, FVector::ZeroVector, FRotator::ZeroRotator);
		if (!Test->TestNotNull(TEXT("Boss spawned"), Boss))
		{
			return false;
		}
		Boss->SetActorLocation(FVector(0.0f, 0.0f, Boss->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.0f));
		if (!Boss->HasActorBegunPlay())
		{
			Boss->DispatchBeginPlay();
		}
		// 렌더링 없는 월드에서도 애니메이션(Root Motion, Notify)을 진행한다.
		Boss->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		AActor* Target = World->SpawnActor<AStaticMeshActor>(FVector(Distance, 0.0f, Boss->GetActorLocation().Z), FRotator::ZeroRotator);
		ABossAIController* AI = Cast<ABossAIController>(Boss->GetController());
		if (!Test->TestNotNull(TEXT("Boss AI controller"), AI))
		{
			return false;
		}
		AI->TargetActor = Target;
		// 바닥을 찾을 시간을 준다.
		for (int32 i = 0; i < 5; ++i)
		{
			World->Tick(LEVELTICK_All, 1.0f / 60.0f);
		}
		StartLocation = Boss->GetActorLocation();
		const UBossJumpAttackAbility* CDO = AbilityClass->GetDefaultObject<UBossJumpAttackAbility>();
		ExpectedLanding = UBossJumpAttackAbility::ComputeLandingLocation(StartLocation, Target->GetActorLocation(), CDO->LandingOffset);
		const FGameplayAbilitySpec* Spec = Boss->GetAbilitySystemComponent()->FindAbilitySpecFromClass(AbilityClass);
		if (!Test->TestNotNull(TEXT("Jump ability granted from pattern list"), Spec))
		{
			return false;
		}
		Handle = Spec->Handle;
		if (!Test->TestTrue(TEXT("Jump ability activated"), Boss->GetAbilitySystemComponent()->TryActivateAbility(Handle)))
		{
			return false;
		}
		Frames = 0;
		PreparationFrames = 0;
		bStartAttackMeasurement = true;
		MaxHeight = 0.0f;
		TravelAtApex = 0.0f;
		bWasFlying = false;
		bFlightEnded = false;
		HeightAtFlightEnd = 0.0f;
		MaxHeightAfterLanding = -1000.0f;
		return true;
	}

	void TearDown()
	{
		if (World)
		{
			World->EndPlay(EEndPlayReason::Quit);
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
		World = nullptr;
		Boss = nullptr;
	}

	FAutomationTestBase* Test;
	UWorld* World = nullptr;
	ACrunchBossCharacter* Boss = nullptr;
	FGameplayAbilitySpecHandle Handle;
	FVector StartLocation = FVector::ZeroVector;
	FVector ExpectedLanding = FVector::ZeroVector;
	float MaxHeight = 0.0f;
	float TravelAtApex = 0.0f;
	float HeightAtFlightEnd = 0.0f;
	float MaxHeightAfterLanding = -1000.0f;
	bool bWasFlying = false;
	bool bFlightEnded = false;
	int32 Frames = 0;
	int32 PreparationFrames = 0;
	bool bStartAttackMeasurement = true;
	int32 Index = 0;
};

bool FBossJumpDistanceTest::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(FRunBossJumpAtDistances(this));
	return true;
}

#endif
