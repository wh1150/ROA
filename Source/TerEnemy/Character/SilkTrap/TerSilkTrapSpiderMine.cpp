#include "Character/SilkTrap/TerSilkTrapSpiderMine.h"

#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "NiagaraComponent.h"
#include "Suget/Scan/TerScannableComponent.h"
#include "TimerManager.h"

ATerSilkTrapSpiderMine::ATerSilkTrapSpiderMine(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	ExplosionHitId = TEXT("SilkTrapSpiderMine");
	// 뛰어드는 공격은 가드·패링할 수 있다.
	bExplosionCanBeGuarded = true;

	WarningEffect = CreateDefaultSubobject<UNiagaraComponent>(TEXT("WarningEffect"));
	WarningEffect->SetupAttachment(GetMesh(), TEXT("body"));
	WarningEffect->SetAutoActivate(false);

	ScannableComponent = CreateDefaultSubobject<UTerScannableComponent>(TEXT("ScannableComponent"));
	ScannableComponent->SetMaxScanDistance(5000.0f);
	ScannableComponent->SetScannableInfo(NSLOCTEXT("TerEnemy", "SpiderMineScanName", "Spider Mine"), FText::GetEmpty());
	ScannableComponent->SetMarkerColor(FLinearColor(1.0f, 0.08f, 0.05f));
	ScannableComponent->SetOutlineColor(ScannableComponent->GetMarkerColor());
}

void ATerSilkTrapSpiderMine::BeginPlay()
{
	Super::BeginPlay();
	EnterBuried();
}

void ATerSilkTrapSpiderMine::TickTrap(const float DeltaSeconds, APawn* Player)
{
	if (!Player || Phase == EPhase::Knocked) return;

	switch (GetTrapState())
	{
	case ETerSilkTrapState::Buried:
		if (FVector::Dist(Player->GetActorLocation(), GetActorLocation()) <= DetectRadius) Unburrow();
		break;

	case ETerSilkTrapState::Unburrowing:
		FaceTowards(Player->GetActorLocation(), DeltaSeconds, 8.0f);
		break;

	case ETerSilkTrapState::Active:
		switch (Phase)
		{
		case EPhase::Chase:
			if (FVector::Dist2D(Player->GetActorLocation(), GetActorLocation()) <= StopDistance)
			{
				StartWindup(Player);
				return;
			}
			AddMovementInput((Player->GetActorLocation() - GetActorLocation()).GetSafeNormal2D());
			break;
		case EPhase::Lunge:
			TickLunge(Player);
			break;
		case EPhase::Turn:
			TickTurn(DeltaSeconds, Player);
			break;
		default:
			break;
		}
		break;

	default:
		break;
	}
}

void ATerSilkTrapSpiderMine::Unburrow()
{
	LeaveBuried(ETerSilkTrapState::Unburrowing);
	PlayAnim(UnburrowAnim, false, UnburrowPlayRate);
	const float Duration = UnburrowAnim && !FMath::IsNearlyZero(UnburrowPlayRate)
		? UnburrowAnim->GetPlayLength() / FMath::Abs(UnburrowPlayRate) : 0.0f;
	if (Duration > 0.0f)
	{
		GetWorldTimerManager().SetTimer(UnburrowTimer, this, &ThisClass::StartChase, Duration, false);
	}
	else
	{
		StartChase();
	}
}

void ATerSilkTrapSpiderMine::StartChase()
{
	SetState(ETerSilkTrapState::Active);
	Phase = EPhase::Chase;
	SetBlocksCharacters(true);
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->MaxWalkSpeed = ChaseSpeed;
	Movement->SetMovementMode(MOVE_Walking);
	// 발이 미끄러지지 않도록 달리는 속도에 맞춰 재생한다.
	PlayAnim(ChaseAnim, true, ChaseSpeed / FMath::Max(ChaseAnimMoveSpeed, 1.0f));
}

void ATerSilkTrapSpiderMine::StartWindup(const APawn* Player)
{
	Phase = EPhase::Windup;
	GetCharacterMovement()->StopMovementImmediately();
	// 뛰어들 방향은 멈춰 서는 이 순간 한 번만 정한다. 준비 중에도 플레이어를 따라 돌지 않으므로 옆으로 피할 수 있다.
	FVector Direction = (Player->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	if (Direction.IsNearlyZero()) Direction = GetActorForwardVector().GetSafeNormal2D();
	LungeDirection = Direction;
	SetActorRotation(FRotator(0.0, Direction.Rotation().Yaw, 0.0));

	// 준비 시간 동안 0~WindupEndFrame을 재생한다.
	const float WindupAnimTime = GetAttackFrameTime(WindupEndFrame);
	PlayAnim(AttackAnim, false, WindupAnimTime > 0.0f ? WindupAnimTime / WindupTime : 1.0f);

	if (WarningFX)
	{
		// 경고는 준비를 시작하고 WarningFXDelay만큼 뒤에 띄운다. 0이면 타이머가 동작하지 않으므로 바로 띄운다.
		if (WarningFXDelay > 0.0f)
		{
			GetWorldTimerManager().SetTimer(WarningTimer, this, &ThisClass::PlayWarning, WarningFXDelay, false);
		}
		else
		{
			PlayWarning();
		}
	}
	GetWorldTimerManager().SetTimer(PhaseTimer, this, &ThisClass::StartLunge, WindupTime, false);
}

void ATerSilkTrapSpiderMine::PlayWarning()
{
	WarningEffect->SetAsset(WarningFX);
	WarningEffect->SetCustomTimeDilation(WarningFXPlayRate);
	WarningEffect->Activate(true);
	// NS_DroneStrafeWarning은 약 0.98초 동안 보이고 1초마다 다시 나온다. 드론처럼 한 번만 보이도록 다시 나오기 직전에 끈다.
	// 그 전에 뛰어들면 StartLunge에서 끈다.
	const float WarningCycle = 0.95f / FMath::Max(WarningFXPlayRate, 0.01f);
	if (WarningFXDelay + WarningCycle < WindupTime)
	{
		GetWorldTimerManager().SetTimer(WarningTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			WarningEffect->DeactivateImmediate();
		}), WarningCycle, false);
	}
}

void ATerSilkTrapSpiderMine::StartLunge()
{
	Phase = EPhase::Lunge;
	GetWorldTimerManager().ClearTimer(WarningTimer);
	WarningEffect->DeactivateImmediate();

	PlayAnim(AttackAnim, false, LungePlayRate);
	GetMesh()->SetPosition(GetAttackFrameTime(LungeStartFrame), false);
	bLungePoseHeld = false;

	// 준비 때 정한 방향으로 포물선을 그리며 뛰어든다. 최고 높이 LungeHeight, 수평 LungeDistance에서 착지한다.
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	DefaultGravityScale = Movement->GravityScale;
	Movement->GravityScale = LungeGravityScale;
	const float Gravity = FMath::Max(FMath::Abs(Movement->GetGravityZ()), 1.0f);
	const float VerticalSpeed = FMath::Sqrt(2.0f * Gravity * LungeHeight);
	const float FlightTime = 2.0f * VerticalSpeed / Gravity;
	const float HorizontalSpeed = LungeDistance / FlightTime;
	Movement->bOrientRotationToMovement = false;
	Movement->StopMovementImmediately();
	Movement->SetMovementMode(MOVE_Falling);
	LaunchCharacter(LungeDirection * HorizontalSpeed + FVector(0.0, 0.0, VerticalSpeed), true, true);
	bLungeJumping = true;
}

void ATerSilkTrapSpiderMine::EndLungeJump()
{
	if (!bLungeJumping) return;
	bLungeJumping = false;
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->GravityScale = DefaultGravityScale;
	Movement->bOrientRotationToMovement = true;
}

void ATerSilkTrapSpiderMine::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	if (Phase != EPhase::Lunge) return;
	// 닿지 못하고 착지했으면 빗나간 것이다. 멈춰서 플레이어 쪽으로 돈다.
	EndLungeJump();
	StartTurn();
}

void ATerSilkTrapSpiderMine::TickLunge(const APawn* Player)
{
	// LungeEndFrame에 닿으면 그 자세로 멈춘 채 달려든다.
	const float HoldTime = GetAttackFrameTime(LungeEndFrame);
	if (!bLungePoseHeld && GetMesh()->GetPosition() >= HoldTime)
	{
		GetMesh()->SetPosition(HoldTime, false);
		GetMesh()->SetPlayRate(0.0f);
		bLungePoseHeld = true;
	}

	// 몸에 닿으면 폭발한다. 가드·패링·회피 무적은 플레이어 쪽 피격 처리에서 판정한다.
	const ACharacter* PlayerCharacter = Cast<ACharacter>(Player);
	const UCapsuleComponent* PlayerCapsule = PlayerCharacter ? PlayerCharacter->GetCapsuleComponent() : nullptr;
	const float PlayerRadius = PlayerCapsule ? PlayerCapsule->GetScaledCapsuleRadius() : 40.0f;
	const float PlayerHalfHeight = PlayerCapsule ? PlayerCapsule->GetScaledCapsuleHalfHeight() : 90.0f;
	const FVector Location = GetActorLocation();
	if (FVector::Dist2D(Player->GetActorLocation(), Location) <= PlayerRadius + ContactRadius
		&& FMath::Abs(Player->GetActorLocation().Z - Location.Z) <= PlayerHalfHeight + GetCapsuleComponent()->GetScaledCapsuleHalfHeight())
	{
		Explode(true, false);
	}
}

void ATerSilkTrapSpiderMine::StartTurn()
{
	Phase = EPhase::Turn;
	TurnElapsed = 0.0f;
	GetCharacterMovement()->StopMovementImmediately();
	// 멈춰 둔 돌진 자세에서 이어지도록 AttackAnim의 나머지(반동 후 서 있는 자세로 복귀)를 재생한다.
	PlayAnim(AttackAnim, false);
	const float LandStartTime = GetAttackFrameTime(LandStartFrame);
	GetMesh()->SetPosition(LandStartTime, false);
	LandAnimTime = AttackAnim ? FMath::Max(AttackAnim->GetPlayLength() - LandStartTime, 0.0f) : 0.0f;
}

void ATerSilkTrapSpiderMine::TickTurn(const float DeltaSeconds, const APawn* Player)
{
	const FVector ToPlayer = (Player->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	const float CurrentYaw = GetActorRotation().Yaw;
	const float Delta = ToPlayer.IsNearlyZero() ? 0.0f : FMath::FindDeltaAngleDegrees(CurrentYaw, ToPlayer.Rotation().Yaw);
	TurnElapsed += DeltaSeconds;
	if (TurnElapsed < LandAnimTime)
	{
		// 착지 동작이 끝날 때까지는 애니메이션을 바꾸지 않고 몸만 플레이어 쪽으로 돌린다.
		const float LandStep = FMath::Min(TurnSpeed * DeltaSeconds, FMath::Abs(Delta)) * FMath::Sign(Delta);
		SetActorRotation(FRotator(0.0, CurrentYaw + LandStep, 0.0));
		return;
	}
	if (FMath::Abs(Delta) <= 5.0f)
	{
		// 돌 필요가 없거나 빨리 다 돌았어도 착지 후 LungeRecoverTime은 숨을 고른다. 뒤로 피했을 때도 옆으로 피했을 때처럼 틈이 생긴다.
		if (TurnElapsed < LungeRecoverTime)
		{
			PlayAnim(IdleAnim, true);
			return;
		}
		// 다 돌았으면 가까우면 다시 뛰어들고, 플레이어가 멀어졌으면 다시 쫓아간다.
		if (FVector::Dist2D(Player->GetActorLocation(), GetActorLocation()) <= StopDistance * 1.5f) StartWindup(Player);
		else StartChase();
		return;
	}

	// 회전은 코드가 하고, 애니메이션은 제자리에서 발을 옮기는 동작만 반복한다. +Yaw가 오른쪽이다.
	PlayAnim(Delta > 0.0f ? TurnRightAnim : TurnLeftAnim, true);
	const float Step = FMath::Min(TurnSpeed * DeltaSeconds, FMath::Abs(Delta)) * FMath::Sign(Delta);
	SetActorRotation(FRotator(0.0, CurrentYaw + Step, 0.0));
}

float ATerSilkTrapSpiderMine::GetAttackFrameTime(const int32 Frame) const
{
	return AttackAnim ? AttackAnim->GetTimeAtFrame(Frame) : 0.0f;
}

bool ATerSilkTrapSpiderMine::HandleCombatHit(const FVector& HitDirection, AActor* Attacker)
{
	const ETerSilkTrapState TrapState = GetTrapState();
	if (Phase == EPhase::Knocked
		|| (TrapState != ETerSilkTrapState::Unburrowing && TrapState != ETerSilkTrapState::Active)) return false;

	// 그 자리에서 뒤로 넘어진 뒤, 바닥에 닿으면 달아오르다가 주변 적에게만 피해를 주며 터진다.
	Phase = EPhase::Knocked;
	// 뛰어드는 중에 맞았으면 원래 중력으로 그 자리에 떨어진다.
	EndLungeJump();
	GetWorldTimerManager().ClearTimer(UnburrowTimer);
	GetWorldTimerManager().ClearTimer(PhaseTimer);
	GetWorldTimerManager().ClearTimer(WarningTimer);
	WarningEffect->DeactivateImmediate();
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->bOrientRotationToMovement = false;
	SetActorRotation(FRotator(0.0, (-HitDirection).Rotation().Yaw, 0.0));
	PlayAnim(KnockAnim, false);
	GetWorldTimerManager().SetTimer(PhaseTimer, this, &ThisClass::StartKnockFuse, KnockAnimLandTime, false);
	return true;
}
