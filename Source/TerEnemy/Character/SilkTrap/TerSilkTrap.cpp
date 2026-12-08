#include "Character/SilkTrap/TerSilkTrap.h"
#include "Character/TerMuleCarrier.h"

#include "AbilitySystem/TerPlayerAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "AIController.h"
#include "AI/Combat/TerAIHurtboxComponent.h"
#include "Animation/AnimSequence.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Common/TerEnemyHitSound.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Physics/TerPhysics.h"
#include "Suget/Scan/TerScannableComponent.h"
#include "TimerManager.h"

namespace TerSilkTrapPrivate
{
	static const FName EnemyAttackProfile(TEXT("EnemyAttack"));
	static const FName PlayerAttackProfile(TEXT("PlayerAttack"));
}

ATerSilkTrap::ATerSilkTrap(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = true;
	// 컨트롤러가 있어야 CharacterMovement가 AddMovementInput을 소비한다.
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	AIControllerClass = AAIController::StaticClass();

	UCapsuleComponent* Capsule = GetCapsuleComponent();
	// SK_SilkTrap은 폭 약 74, 높이 약 30이다. 캡슐 반높이는 반지름보다 작을 수 없다.
	Capsule->InitCapsuleSize(35.0f, 35.0f);
	// 피격은 히트박스가 받는다. 캡슐은 이동 충돌만 맡는다.
	Capsule->SetCollisionResponseToChannel(TerObjectType::Attack, ECR_Ignore);

	Hurtbox = CreateDefaultSubobject<UAIHurtboxComponent>(TEXT("HurtBox"));
	Hurtbox->SetupAttachment(Capsule);
	Hurtbox->InitBoxExtent(FVector(45.0, 45.0, 30.0));

	AbilitySystem = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystem"));
	SoundCatalogComponent = TerEnemyHitSound::CreateSoundCatalog(this);

	GetMesh()->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	// 메시는 +Y가 정면(앞다리)이고 원점이 바닥이다.
	GetMesh()->SetRelativeLocationAndRotation(FVector(0.0, 0.0, -35.0), FRotator(0.0, -90.0, 0.0));

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->bOrientRotationToMovement = true;
	Movement->RotationRate = FRotator(0.0, 720.0, 0.0);
	bUseControllerRotationYaw = false;
}

UAbilitySystemComponent* ATerSilkTrap::GetAbilitySystemComponent() const
{
	return AbilitySystem;
}

void ATerSilkTrap::BeginPlay()
{
	Super::BeginPlay();
	AbilitySystem->InitAbilityActorInfo(this, this);
	PlayAnim(IdleAnim, true);
}

void ATerSilkTrap::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (State == ETerSilkTrapState::Dead) return;
	if (bDeployingFromCarrier)
	{
		DeploymentElapsed += DeltaSeconds;
		if (bDeploymentTumble) GetMesh()->SetRelativeTransform(EvaluateTumbleMesh(DeploymentElapsed));
		else if (bDeploymentFolded)
		{
			const FQuat Spin(FVector::UpVector, FMath::DegreesToRadians(FlightSpinSpeed * DeploymentElapsed));
			const FQuat Tilt(FVector::ForwardVector, FMath::DegreesToRadians(10.0f + 4.0f * FMath::Sin(DeploymentElapsed * 7.0f)));
			GetMesh()->SetRelativeRotation((Tilt * Spin * DeploymentMeshRotation).GetNormalized());
		}
		if (!bFollowingDeploymentArc) return;
		// 예정 착지 시간이 지나도 실제 바닥에 닿을 때까지 같은 포물선을 이어 간다.
		const float Alpha = DeploymentElapsed / DeploymentDuration;
		const FVector Position = FMath::Lerp(DeploymentStart, DeploymentEnd, Alpha)
			+ FVector::UpVector * (4.0f * DeploymentArcHeight * Alpha * (1.0f - Alpha));
		FHitResult Hit;
		SetActorLocation(Position, true, &Hit);
		if (Hit.bBlockingHit)
		{
			UCharacterMovementComponent* Movement = GetCharacterMovement();
			const float ImpactAlpha = (DeploymentElapsed - DeltaSeconds * (1.0f - Hit.Time)) / DeploymentDuration;
			const FVector ImpactVelocity = (DeploymentEnd - DeploymentStart
				+ FVector::UpVector * (4.0f * DeploymentArcHeight * (1.0f - 2.0f * ImpactAlpha))) / DeploymentDuration;
			if (ImpactVelocity.Z <= 0.0 && Movement->IsWalkable(Hit))
			{
				Movement->SetMovementMode(MOVE_Walking);
				Landed(Hit);
			}
			else
			{
				// 벽이나 천장에 막힌 경우에도 충돌 직전의 접선 속도를 보존한다.
				bFollowingDeploymentArc = false;
				Movement->SetMovementMode(MOVE_Falling);
				Movement->Velocity = FVector::VectorPlaneProject(ImpactVelocity, Hit.Normal);
			}
		}
		return;
	}
	TickTrap(DeltaSeconds, GetTargetPlayer());
}

void ATerSilkTrap::LaunchFromCarrier(const FVector& LandingLocation, const float Duration, const float ArcHeight, const bool bFoldAndSpin)
{
	bDeployingFromCarrier = true;
	bFollowingDeploymentArc = true;
	DeploymentStart = GetActorLocation();
	DeploymentEnd = LandingLocation;
	DeploymentElapsed = 0.0f;
	DeploymentDuration = FMath::Max(Duration, 0.05f);
	DeploymentArcHeight = FMath::Max(ArcHeight, 0.0f);
	bDeploymentFolded = bFoldAndSpin;
	DeploymentMeshRotation = GetMesh()->GetRelativeRotation().Quaternion();
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
	SetHurtboxEnabled(false);
	SetBlocksCharacters(false);
	if (GetOwner()) GetCapsuleComponent()->IgnoreActorWhenMoving(GetOwner(), true);
	PrimaryActorTick.UpdateTickIntervalAndCoolDown(0.0f);
	if (bDeploymentFolded && FlightFoldAnim)
	{
		PlayAnim(FlightFoldAnim, false);
		GetMesh()->SetPosition(FlightFoldAnim->GetPlayLength(), false);
		GetMesh()->SetPlayRate(0.0f);
	}
	else PlayAnim(IdleAnim, true);
}

float ATerSilkTrap::TumbleRawAngle(const float Time, const float SteadySpeed, const float Kick, const float KickTime)
{
	// 각속도 = 정속 × (1 + Kick·e^(−t/τ)) 의 적분.
	const float Tau = FMath::Max(KickTime, 0.001f);
	return SteadySpeed * (Time + Kick * Tau * (1.0f - FMath::Exp(-Time / Tau)));
}

void ATerSilkTrap::SetTumbleFlight(const float SteadySpeed, const float Kick, const float KickTime, const float ArcScale, const float DurationScale)
{
	if (!bDeployingFromCarrier) return;
	FVector Direction = (DeploymentEnd - DeploymentStart).GetSafeNormal2D();
	if (Direction.IsNearlyZero()) Direction = GetActorForwardVector().GetSafeNormal2D();
	// 넉 착지와 같이 뒤로 넘어진 방향(사출구 쪽)을 보고 날아간다. 자세 계산 전에 요를 정해야 한다.
	SetActorRotation(FRotator(0.0, (-Direction).Rotation().Yaw, 0.0));
	DeploymentArcHeight *= FMath::Max(ArcScale, 0.0f);
	DeploymentDuration = FMath::Max(DeploymentDuration * DurationScale, 0.05f);
	if (!PrepareTumblePose(TumbleFinalMesh, TumblePivot)) return;
	bDeploymentFolded = false;
	bDeploymentTumble = true;
	// 진행 방향의 가로축: 이 축으로 +회전하면 진행 방향 앞쪽이 위로 들린다(테스트로 확인).
	TumbleAxis = GetActorQuat().UnrotateVector(FVector::CrossProduct(Direction, FVector::UpVector)).GetSafeNormal();
	TumbleSteadySpeed = FMath::Max(SteadySpeed, 0.0f);
	TumbleKick = FMath::Max(Kick, 0.0f);
	TumbleKickTime = KickTime;
	TumbleRawTotal = FMath::Max(TumbleRawAngle(DeploymentDuration, TumbleSteadySpeed, TumbleKick, TumbleKickTime), 1.0f);
	// 예정 착지 순간 뒤집힌 자세(180° + 정수 바퀴)에 닿도록 비율만 조금 보정한다.
	TumbleTotal = 360.0f * FMath::Max(FMath::RoundToFloat((TumbleRawTotal - 180.0f) / 360.0f), 0.0f) + 180.0f;
	GetMesh()->SetRelativeTransform(EvaluateTumbleMesh(0.0f));
}

FTransform ATerSilkTrap::EvaluateTumbleMesh(const float Time) const
{
	const float Clamped = FMath::Clamp(Time, 0.0f, DeploymentDuration);
	const float Angle = TumbleRawAngle(Clamped, TumbleSteadySpeed, TumbleKick, TumbleKickTime) * (TumbleTotal / TumbleRawTotal);
	const FQuat Turn(TumbleAxis, FMath::DegreesToRadians(Angle - TumbleTotal));
	return TumbleFinalMesh * FTransform(-TumblePivot) * FTransform(Turn) * FTransform(TumblePivot);
}

void ATerSilkTrap::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	if (!bDeployingFromCarrier) return;
	bDeployingFromCarrier = false;
	bFollowingDeploymentArc = false;
	if (bDeploymentTumble)
	{
		// 구르기는 예정 비행 시간에 뒤집힌 자세로 끝나 있다(늦게 닿아도 더 돌지 않는다). 자세는 그대로 두고 상태만 바꾼다.
		bDeploymentTumble = false;
		bDeploymentFolded = false;
		GetMesh()->SetRelativeTransform(TumbleFinalMesh);
		LandTumbled();
		return;
	}
	if (bDeploymentFolded) GetMesh()->SetRelativeRotation(DeploymentMeshRotation);
	bDeploymentFolded = false;
	if (State == ETerSilkTrapState::Buried) EnterBuried();
	else
	{
		SetHurtboxEnabled(true);
		SetBlocksCharacters(true);
	}
}

bool ATerSilkTrap::ReceiveCombatHit(const FTerCombatHitRequest& Request)
{
	if (bDeployingFromCarrier || State == ETerSilkTrapState::Dead
		|| (State == ETerSilkTrapState::Buried && !CanBeHitWhileBuried())) return false;

	const FGameplayEffectSpecHandle& Spec = Request.DamageSpec.IsValid() ? Request.DamageSpec : Request.PoiseDamageSpec;
	AActor* Attacker = nullptr;
	FVector Direction = FVector::ZeroVector;
	if (Spec.IsValid())
	{
		// 플레이어 ASC는 PlayerState 소유라 Instigator가 PlayerState다. 때린 폰을 찾아 쓴다.
		const FGameplayEffectContextHandle& Context = Spec.Data->GetContext();
		AActor* Causer = Context.GetEffectCauser();
		AActor* InstigatorActor = Context.GetInstigator();
		if (Cast<APawn>(Causer)) Attacker = Causer;
		else if (Cast<APawn>(InstigatorActor)) Attacker = InstigatorActor;
		else if (const APlayerState* InstigatorState = Cast<APlayerState>(InstigatorActor)) Attacker = InstigatorState->GetPawn();
		if (!Attacker) Attacker = Causer ? Causer : InstigatorActor;

		if (const FTerGameplayEffectContext* TerContext = FTerGameplayEffectContext::Extract(Context))
		{
			if (const FTerCombatHitData* HitData = TerContext->GetCombatHitData())
			{
				Direction = HitData->GetAttackDirection().GetSafeNormal2D();
			}
		}
	}
	if (Direction.IsNearlyZero() && Attacker) Direction = (GetActorLocation() - Attacker->GetActorLocation()).GetSafeNormal2D();
	if (Direction.IsNearlyZero()) Direction = -GetActorForwardVector().GetSafeNormal2D();
	LastAttacker = Attacker;
	const bool bHandled = HandleCombatHit(Direction, Attacker);
	if (bHandled) TerEnemyHitSound::PlayForRequest(this, Request);
	return bHandled;
}

void ATerSilkTrap::SetState(const ETerSilkTrapState NewState)
{
	State = NewState;
}

void ATerSilkTrap::EnterBuried()
{
	SetState(ETerSilkTrapState::Buried);
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->SetMovementMode(MOVE_None);
	SetHurtboxEnabled(CanBeHitWhileBuried());
	SetBlocksCharacters(false);
	SetActorTickInterval(BuriedTickInterval);
	if (BuriedAnim)
	{
		PlayAnim(BuriedAnim, false);
		GetMesh()->SetPosition(BuriedAnim->GetPlayLength(), false);
	}
}

void ATerSilkTrap::LeaveBuried(const ETerSilkTrapState NewState)
{
	SetState(NewState);
	SetHurtboxEnabled(true);
	// 묻힌 상태에서 예약된 간격 대기까지 취소해야 다음 프레임부터 바로 틱한다.
	PrimaryActorTick.UpdateTickIntervalAndCoolDown(0.0f);
}

void ATerSilkTrap::SetHurtboxEnabled(const bool bEnabled)
{
	Hurtbox->SetCollisionEnabled(bEnabled ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
}

void ATerSilkTrap::SetBlocksCharacters(const bool bBlock)
{
	UCapsuleComponent* Capsule = GetCapsuleComponent();
	const ECollisionResponse Response = bBlock ? ECR_Block : ECR_Ignore;
	Capsule->SetCollisionResponseToChannel(ECC_Pawn, Response);
	Capsule->SetCollisionResponseToChannel(TerObjectType::Player, Response);
	Capsule->SetCollisionResponseToChannel(TerObjectType::Enemy, Response);
}

void ATerSilkTrap::PlayAnim(UAnimSequence* Anim, const bool bLoop, const float PlayRate)
{
	USkeletalMeshComponent* MeshComponent = GetMesh();
	if (!MeshComponent || !Anim) return;
	// 같은 루프를 매 틱 다시 걸면 처음 프레임으로 되돌아간다.
	if (bLoop && Anim == CurrentLoopAnim) return;
	CurrentLoopAnim = bLoop ? Anim : nullptr;
	MeshComponent->PlayAnimation(Anim, bLoop);
	MeshComponent->SetPlayRate(PlayRate);
	// 역재생은 끝 프레임에서 시작해야 보인다.
	if (PlayRate < 0.0f) MeshComponent->SetPosition(Anim->GetPlayLength(), false);
}

APawn* ATerSilkTrap::GetTargetPlayer() const
{
	return UGameplayStatics::GetPlayerPawn(this, 0);
}

float ATerSilkTrap::GetCharacterHeight(const APawn* Pawn)
{
	const ACharacter* Character = Cast<ACharacter>(Pawn);
	const UCapsuleComponent* Capsule = Character ? Character->GetCapsuleComponent() : nullptr;
	return Capsule ? Capsule->GetScaledCapsuleHalfHeight() * 2.0f : 180.0f;
}

void ATerSilkTrap::FaceTowards(const FVector& Location, const float DeltaSeconds, const float InterpSpeed)
{
	const FVector ToTarget = (Location - GetActorLocation()).GetSafeNormal2D();
	if (ToTarget.IsNearlyZero()) return;
	const FRotator Desired(0.0, ToTarget.Rotation().Yaw, 0.0);
	SetActorRotation(InterpSpeed > 0.0f ? FMath::RInterpTo(GetActorRotation(), Desired, DeltaSeconds, InterpSpeed) : Desired);
}

void ATerSilkTrap::Shutdown()
{
	SetState(ETerSilkTrapState::Dead);
	// 터지거나 죽은 지뢰는 스캔에서 빠지고, 이미 떠 있던 표시도 지워진다.
	if (UTerScannableComponent* Scannable = FindComponentByClass<UTerScannableComponent>()) Scannable->SetScanEnabled(false);
	GetWorldTimerManager().ClearAllTimersForObject(this);
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
	SetHurtboxEnabled(false);
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetActorTickEnabled(false);
}

void ATerSilkTrap::Explode(const bool bDamagePlayer, const bool bDamageEnemies, const FVector* AtLocation, UNiagaraSystem* FXOverride)
{
	if (State == ETerSilkTrapState::Dead) return;
	const FVector Location = AtLocation ? *AtLocation : GetActorLocation();
	Shutdown();
	GetMesh()->SetVisibility(false, true);

	if (UNiagaraSystem* FX = FXOverride ? FXOverride : ExplosionFX.Get())
	{
		MulticastExplosionFX(FX, Location, ExplosionFXScale);
	}
	if (bDamagePlayer) DamageInRadius(Location, true);
	if (bDamageEnemies) DamageInRadius(Location, false);

	// 피격 처리 콜스택 안에서 불릴 수 있으므로 즉시 파괴하지 않는다.
	SetLifeSpan(0.2f);
}

void ATerSilkTrap::MulticastExplosionFX_Implementation(UNiagaraSystem* System, FVector_NetQuantize10 Location, float Scale)
{
	// A locally simulated fuse can reach the same explosion before the server event arrives.
	if (bPresentedExplosion || !System || GetNetMode() == NM_DedicatedServer) return;
	bPresentedExplosion = true;
	UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), System, Location, FRotator::ZeroRotator,
		FVector(Scale), true, true, ENCPoolMethod::AutoRelease);
	if (ExplosionSound) UGameplayStatics::PlaySoundAtLocation(this, ExplosionSound, Location);
}

void ATerSilkTrap::ApplyCarrierScale(const float Scale)
{
	if (Scale <= 0.0f) return;
	ExplosionRadius *= Scale;
	ReflectedExplosionRadius *= Scale;
	ExplosionFXScale *= Scale;
}

void ATerSilkTrap::Kill()
{
	if (State == ETerSilkTrapState::Dead) return;
	Shutdown();
	PlayAnim(DeathAnim, false);
	SetLifeSpan(DeathLifeSpan);
}

float ATerSilkTrap::GetPlayerExplosionDamage(const AActor* Victim) const
{
	float MaxShield = 0.0f;
	const float Shield = GetPlayerShield(Victim, &MaxShield);
	if (Shield <= 0.0f) return NoShieldExplosionDamage;
	return Shield >= MaxShield - 0.01f ? FullShieldExplosionDamage : PartialShieldExplosionDamage;
}

float ATerSilkTrap::GetPlayerShield(const AActor* Victim, float* OutMaxShield) const
{
	// 플레이어 ASC는 PlayerState에 있을 수 있으므로 폰에서 못 찾으면 PlayerState에서 찾는다.
	const UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Victim);
	if (!ASC)
	{
		if (const APawn* Pawn = Cast<APawn>(Victim)) ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Pawn->GetPlayerState());
	}
	if (!ASC || !ASC->HasAttributeSetForAttribute(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute())) return -1.0f;

	if (OutMaxShield) *OutMaxShield = ASC->GetNumericAttribute(UTerPlayerAttributeSet::GetMaxRegenerativeArmorAttribute());
	return ASC->GetNumericAttribute(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute());
}

void ATerSilkTrap::StartKnockFuse()
{
	if (State == ETerSilkTrapState::Dead || GetWorldTimerManager().IsTimerActive(KnockFuseTimer)) return;
	const float FuseTime = FMath::Max(GetKnockFuseTime(), 0.01f);
	const float HeatTime = FMath::Clamp(GetKnockHeatDuration(), 0.01f, FuseTime);
	if (HeatOverlayMaterial)
	{
		const float Delay = FuseTime - HeatTime;
		if (Delay > UE_KINDA_SMALL_NUMBER)
			GetWorldTimerManager().SetTimer(KnockHeatTimer, FTimerDelegate::CreateWeakLambda(this, [this, HeatTime]()
			{ StartKnockHeat(HeatTime); }), Delay, false);
		else StartKnockHeat(HeatTime);
	}
	GetWorldTimerManager().SetTimer(KnockFuseTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		// 애니메이션으로 굴러간 몸통이 실제로 보이는 곳에서 터뜨린다.
		FVector At = GetActorLocation();
		if (GetMesh()->DoesSocketExist(TEXT("body")))
		{
			const FVector Body = GetMesh()->GetSocketLocation(TEXT("body"));
			At.X = Body.X;
			At.Y = Body.Y;
		}
		// 피격 폭발은 플레이어를 해치지 않고 주변 적과 모체의 다리를 공격한다.
		Explode(false, true, &At, KnockExplosionFX);
	}), FuseTime, false);
}

void ATerSilkTrap::ClearKnockFuse()
{
	GetWorldTimerManager().ClearTimer(KnockFuseTimer);
	GetWorldTimerManager().ClearTimer(KnockHeatTimer);
}

void ATerSilkTrap::StartKnockHeat(const float Duration)
{
	if (State == ETerSilkTrapState::Dead || !HeatOverlayMaterial) return;
	static const FName StartParameter(TEXT("HeatStartTime"));
	static const FName DurationParameter(TEXT("HeatDuration"));
	UMaterialInstanceDynamic* HeatMID = UMaterialInstanceDynamic::Create(HeatOverlayMaterial, this);
	HeatMID->SetScalarParameterValue(StartParameter, GetWorld()->GetTimeSeconds());
	HeatMID->SetScalarParameterValue(DurationParameter, Duration);
	GetMesh()->SetOverlayMaterial(HeatMID);
}

void ATerSilkTrap::DamageInRadius(const FVector& Location, const bool bPlayerSide)
{
	using namespace TerSilkTrapPrivate;
	UWorld* World = GetWorld();
	if (!World) return;

	AActor* Attacker = LastAttacker.Get();
	UAbilitySystemComponent* AttackerASC = Attacker ? UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Attacker) : nullptr;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerSilkTrapExplosion), false, this);
	TArray<FOverlapResult> Overlaps;
	const float Radius = bPlayerSide ? ExplosionRadius : ReflectedExplosionRadius;
	World->OverlapMultiByProfile(Overlaps, Location, FQuat::Identity, bPlayerSide ? EnemyAttackProfile : PlayerAttackProfile,
		FCollisionShape::MakeSphere(Radius), Params);

	TSet<const AActor*> Damaged;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Victim = Overlap.GetActor();
		if (!Victim || Victim == this || Victim->IsA<ATerSilkTrap>() || !Victim->Implements<UTerDamageable>()
			|| Damaged.Contains(Victim)) continue;
		const APawn* VictimPawn = Cast<APawn>(Victim);
		const bool bIsPlayer = VictimPawn && VictimPawn->IsPlayerControlled();
		if (bIsPlayer != bPlayerSide) continue;
		Damaged.Add(Victim);
		if (!bPlayerSide)
		{
			if (ATerMuleCarrier* Mule = Cast<ATerMuleCarrier>(Victim))
			{
				Mule->ReceiveTrapExplosion(Location, Radius, EnemyExplosionDamage,
					AttackerASC ? AttackerASC : AbilitySystem.Get(), this);
				continue;
			}
		}

		FVector Closest = Victim->GetActorLocation();
		if (const UPrimitiveComponent* Component = Overlap.GetComponent()) Component->GetClosestPointOnCollision(Location, Closest);
		FHitResult Hit;
		Hit.HitObjectHandle = FActorInstanceHandle(Victim);
		Hit.Component = Overlap.Component;
		Hit.Location = Hit.ImpactPoint = Closest;
		Hit.ImpactNormal = (Location - Closest).GetSafeNormal();
		Hit.TraceStart = Location;
		Hit.TraceEnd = Closest;

		FTerCombatHitDispatchParams HitParams;
		HitParams.SourceAbilitySystem = bPlayerSide || !AttackerASC ? AbilitySystem.Get() : AttackerASC;
		HitParams.Target = Victim;
		HitParams.SourceObject = this;
		HitParams.HitResult = Hit;
		HitParams.HitId = ExplosionHitId;
		HitParams.AttackDirection = (Victim->GetActorLocation() - Location).GetSafeNormal();
		HitParams.bCanBeGuarded = bPlayerSide && bExplosionCanBeGuarded;
		HitParams.FixedDamage = bPlayerSide ? GetPlayerExplosionDamage(Victim) : EnemyExplosionDamage;
		HitParams.PoiseDamage = ExplosionPoiseDamage;
		HitParams.ReactionStage = TerCombatGameplayTags::Reaction_Medium;
		if (bPlayerSide && bCrushedByCarrier)
		{
			// 모체가 밟아 터뜨린 지뢰: 착지 공격과 같이 퍼펙트 패링으로만 막히고, 맞으면 넘어진다.
			HitParams.bCanBeGuarded = true;
			HitParams.bPerfectGuardOnly = true;
			HitParams.ReactionStage = TerCombatGameplayTags::Reaction_Falldown_GuardKnockback;
		}
		if (!bPlayerSide) HitParams.AttackSource = TerCombatGameplayTags::AttackSource_Player;
		FTerCombatHitDispatcher::Dispatch(HitParams);
	}
}
