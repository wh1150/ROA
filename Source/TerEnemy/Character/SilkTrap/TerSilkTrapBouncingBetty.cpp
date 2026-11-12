#include "Character/SilkTrap/TerSilkTrapBouncingBetty.h"

#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "Curves/CurveFloat.h"
#include "GameFramework/CharacterMovementComponent.h"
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
			TickKnocked(DeltaSeconds);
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
	if (PopCurve)
	{
		// 커브가 높이를 정한다. 중력을 쓰지 않도록 이동 컴포넌트를 끈다.
		PopStartZ = GetActorLocation().Z;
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

	// 쳐낸 방향으로 직선 비행한다. 이동 컴포넌트를 끄고 직접 쓸어 옮긴다.
	bKnocked = true;
	KnockTravelled = 0.0f;
	KnockVelocity = (HitDirection + FVector::UpVector * KnockLift).GetSafeNormal() * KnockSpeed;
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
	return true;
}

void ATerSilkTrapBouncingBetty::TickKnocked(const float DeltaSeconds)
{
	const FVector Step = KnockVelocity * DeltaSeconds;
	FHitResult Hit;
	SetActorLocation(GetActorLocation() + Step, true, &Hit);
	KnockTravelled += Step.Size();
	// 벽·바닥에 부딪히거나 최대 거리에 닿으면 그 자리에서 폭발한다. 플레이어는 맞지 않는다.
	if (Hit.bBlockingHit || KnockTravelled >= KnockDistance) Explode(false, true);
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
	// 폭발 높이에 닿기 전에 바닥에 떨어진 경우(경사·플레이어가 높이 있음)에도 터뜨린다.
	if (GetTrapState() == ETerSilkTrapState::Airborne && !bKnocked) Explode(true, false);
}
