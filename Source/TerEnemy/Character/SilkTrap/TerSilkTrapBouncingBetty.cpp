#include "Character/SilkTrap/TerSilkTrapBouncingBetty.h"

#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "Curves/CurveFloat.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

ATerSilkTrapBouncingBetty::ATerSilkTrapBouncingBetty(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	ExplosionHitId = TEXT("SilkTrapBouncingBetty");
}

void ATerSilkTrapBouncingBetty::BeginPlay()
{
	Super::BeginPlay();
	EnterBuried();
}

void ATerSilkTrapBouncingBetty::TickTrap(const float DeltaSeconds, APawn* Player)
{
	switch (GetTrapState())
	{
	case ETerSilkTrapState::Buried:
		if (Player && FVector::Dist2D(Player->GetActorLocation(), GetActorLocation()) <= TriggerRadius) Pop(Player);
		break;

	case ETerSilkTrapState::Airborne:
		if (bKnocked)
		{
			// 쳐내진 뒤에는 CharacterMovement가 포물선으로 옮기고, 착지는 Landed에서 처리한다.
		}
		else if (PopCurve)
		{
			TickPopCurve(DeltaSeconds);
		}
		else if (GetVelocity().Z < 0.0f && GetActorLocation().Z <= ExplodeZ)
		{
			Explode(true, false);
		}
		break;

	default:
		break;
	}
}

void ATerSilkTrapBouncingBetty::Pop(const APawn* Player)
{
	LeaveBuried(ETerSilkTrapState::Airborne);

	// 최고점 = 플레이어 발 + 키 * 배율. 폭발 높이는 튀어 오르는 순간의 플레이어 높이로 고정한다.
	const float PlayerHeight = GetCharacterHeight(Player);
	const float PlayerCenterZ = Player->GetActorLocation().Z;
	const float ApexZ = PlayerCenterZ - PlayerHeight * 0.5f + PlayerHeight * PopHeightScale;
	ExplodeZ = PlayerCenterZ + PlayerHeight * 0.5f * ExplodeHeightRatio;

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	const float Rise = FMath::Max(ApexZ - GetActorLocation().Z, 50.0f);
	PopStartZ = GetActorLocation().Z;
	if (PopCurve)
	{
		// 커브가 높이를 정한다. 중력을 쓰지 않도록 이동 컴포넌트를 끈다.
		PopRise = Rise;
		PopElapsed = 0.0f;
		Movement->StopMovementImmediately();
		Movement->DisableMovement();
	}
	else
	{
		const float Gravity = FMath::Abs(Movement->GetGravityZ());
		Movement->SetMovementMode(MOVE_Falling);
		LaunchCharacter(FVector(0.0, 0.0, FMath::Sqrt(2.0f * Gravity * Rise)), true, true);
	}

	PlayAnim(PopAnim, false, PopPlayRate);
	if (PopAnim && AirLoopAnim)
	{
		GetWorldTimerManager().SetTimer(AirLoopTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			PlayAnim(AirLoopAnim, true);
		}), PopAnim->GetPlayLength() / PopPlayRate, false);
	}
}

bool ATerSilkTrapBouncingBetty::HandleCombatHit(const FVector& HitDirection, AActor* Attacker)
{
	if (GetTrapState() != ETerSilkTrapState::Airborne || bKnocked) return false;

	bKnocked = true;
	GetWorldTimerManager().ClearTimer(AirLoopTimer);

	// 날아가는 방향은 때린 캐릭터가 바라보는 방향이다.
	FVector Dir = Attacker ? Attacker->GetActorForwardVector().GetSafeNormal2D() : FVector::ZeroVector;
	if (Dir.IsNearlyZero()) Dir = HitDirection;

	// 떨어질 지점: 때린 캐릭터에서 그 방향으로 폭발 반경의 KnockDistanceScale배 떨어진 바닥.
	// 애니메이션이 몸통을 KnockAnimTravel만큼 더 굴리므로 액터는 그만큼 덜 날린다. 단, 지금 위치보다 앞쪽이어야 한다.
	const FVector Start = GetActorLocation();
	const FVector Origin = Attacker ? Attacker->GetActorLocation() : Start;
	const float AheadDistance = FVector::DotProduct(Start - Origin, Dir) + 50.0f;
	const float AimDistance = FMath::Max(ExplosionRadius * KnockDistanceScale - KnockAnimTravel, AheadDistance);
	FVector Target = Origin + Dir * AimDistance;
	Target.Z = PopStartZ;
	FHitResult Floor;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerSilkTrapKnockFloor), false, this);
	if (Attacker) Params.AddIgnoredActor(Attacker);
	if (GetWorld()->LineTraceSingleByChannel(Floor, FVector(Target.X, Target.Y, Start.Z + 100.0f),
		FVector(Target.X, Target.Y, Start.Z - 2000.0f), ECC_Visibility, Params))
	{
		Target.Z = Floor.ImpactPoint.Z + GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	}

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	// 중력을 먼저 바꿔야 아래 포물선 계산(GetGravityZ)이 같은 중력으로 목표 지점에 떨어진다.
	Movement->GravityScale = KnockGravityScale;
	FVector Velocity;
	if (!UGameplayStatics::SuggestProjectileVelocity_CustomArc(this, Velocity, Start, Target, Movement->GetGravityZ(), KnockArc))
	{
		Velocity = Dir * 600.0f + FVector(0.0, 0.0, 300.0);
	}

	// 뒤로 넘어지는 애니메이션이 자연스럽게 보이도록 때린 쪽을 바라보며 날아간다.
	Movement->bOrientRotationToMovement = false;
	SetActorRotation(FRotator(0.0, (-Dir).Rotation().Yaw, 0.0));
	Movement->StopMovementImmediately();
	Movement->SetMovementMode(MOVE_Falling);
	LaunchCharacter(Velocity, true, true);

	// 몸통이 뒤집혀 바닥에 닿는 애니메이션 시점이 실제 착지와 맞도록 재생 속도를 정한다.
	const double HorizontalSpeed = Velocity.Size2D();
	const float FlightTime = HorizontalSpeed > UE_KINDA_SMALL_NUMBER ? FVector::Dist2D(Start, Target) / HorizontalSpeed : 0.0f;
	const float KnockPlayRate = FlightTime > 0.0f ? FMath::Clamp(KnockAnimLandTime / FlightTime, 0.25f, 4.0f) : 1.0f;
	PlayAnim(KnockAnim, false, KnockPlayRate);
	return true;
}

void ATerSilkTrapBouncingBetty::TickPopCurve(const float DeltaSeconds)
{
	PopElapsed += DeltaSeconds;
	float MinTime = 0.0f;
	float MaxTime = 0.0f;
	PopCurve->GetTimeRange(MinTime, MaxTime);

	const FVector Location = GetActorLocation();
	const float PrevZ = Location.Z;
	const float TargetZ = PopStartZ + PopCurve->GetFloatValue(PopElapsed) * PopRise;
	FHitResult Hit;
	SetActorLocation(FVector(Location.X, Location.Y, TargetZ), true, &Hit);
	const float NewZ = GetActorLocation().Z;

	// 내려가다 폭발 높이에 닿거나, 내려가다 바닥에 막히거나(Landed와 같음), 커브가 끝나면 폭발한다.
	if ((Hit.bBlockingHit && TargetZ < PrevZ) || (NewZ < PrevZ && NewZ <= ExplodeZ) || PopElapsed >= MaxTime)
	{
		Explode(true, false);
	}
}

void ATerSilkTrapBouncingBetty::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	if (GetTrapState() != ETerSilkTrapState::Airborne) return;
	if (bKnocked)
	{
		// 쳐내진 경우 바닥에 떨어진 뒤 잠시 있다가 터진다. 피해 없는 사망 연출이다.
		GetCharacterMovement()->StopMovementImmediately();
		StartKnockFuse();
		return;
	}
	// 폭발 높이에 닿기 전에 바닥에 떨어진 경우(경사·플레이어가 높이 있음)에도 터뜨린다.
	Explode(true, false);
}
