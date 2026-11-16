#include "Character/SilkTrap/TerSilkTrap.h"

#include "AbilitySystem/TerPlayerAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "AIController.h"
#include "AI/Combat/TerAIHurtboxComponent.h"
#include "Animation/AnimSequence.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Combat/TerCombatGameplayTags.h"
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
	TickTrap(DeltaSeconds, GetTargetPlayer());
}

bool ATerSilkTrap::ReceiveCombatHit(const FTerCombatHitRequest& Request)
{
	if (State == ETerSilkTrapState::Dead || State == ETerSilkTrapState::Buried) return false;

	const FGameplayEffectSpecHandle& Spec = Request.DamageSpec.IsValid() ? Request.DamageSpec : Request.PoiseDamageSpec;
	AActor* Attacker = nullptr;
	FVector Direction = FVector::ZeroVector;
	bHitByPerfectGuardCounter = false;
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
				bHitByPerfectGuardCounter = HitData->GetHitId() == TerCombatGameplayTags::Attack_PerfectGuardCounter.GetTag().GetTagName();
			}
		}
	}
	if (Direction.IsNearlyZero() && Attacker) Direction = (GetActorLocation() - Attacker->GetActorLocation()).GetSafeNormal2D();
	if (Direction.IsNearlyZero()) Direction = -GetActorForwardVector().GetSafeNormal2D();
	LastAttacker = Attacker;
	return HandleCombatHit(Direction, Attacker);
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
	SetHurtboxEnabled(false);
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
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), FX, Location, FRotator::ZeroRotator,
			FVector::OneVector, true, true, ENCPoolMethod::AutoRelease);
	}
	if (bDamagePlayer) DamageInRadius(Location, true);
	if (bDamageEnemies) DamageInRadius(Location, false);

	// 피격 처리 콜스택 안에서 불릴 수 있으므로 즉시 파괴하지 않는다.
	SetLifeSpan(0.2f);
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
	StartHeatFuse(KnockFuseTime, false);
}

void ATerSilkTrap::StartHeatFuse(const float InFuseTime, const bool bDamagePlayer)
{
	if (State == ETerSilkTrapState::Dead || GetWorldTimerManager().IsTimerActive(KnockFuseTimer)) return;
	const float FuseTime = FMath::Max(InFuseTime, 0.01f);
	// 폭발까지 몸체가 안에서부터 달아오른다. 진행은 머티리얼이 시작 시각과 길이로 계산한다.
	if (HeatOverlayMaterial)
	{
		UMaterialInstanceDynamic* HeatMID = UMaterialInstanceDynamic::Create(HeatOverlayMaterial, this);
		HeatMID->SetScalarParameterValue(TEXT("HeatStartTime"), GetWorld()->GetTimeSeconds());
		HeatMID->SetScalarParameterValue(TEXT("HeatDuration"), FuseTime);
		GetMesh()->SetOverlayMaterial(HeatMID);
	}
	GetWorldTimerManager().SetTimer(KnockFuseTimer, FTimerDelegate::CreateWeakLambda(this, [this, bDamagePlayer]()
	{
		if (bDamagePlayer)
		{
			Explode(true, false);
			return;
		}
		// 애니메이션으로 굴러간 몸통이 실제로 보이는 곳에서 터뜨린다.
		FVector At = GetActorLocation();
		if (GetMesh()->DoesSocketExist(TEXT("body")))
		{
			const FVector Body = GetMesh()->GetSocketLocation(TEXT("body"));
			At.X = Body.X;
			At.Y = Body.Y;
		}
		// 제대로 기폭한 게 아니라 충격으로 오작동해 터지는 사망 연출이다. 작은 폭발만 보이고 아무도 맞지 않는다.
		Explode(false, false, &At, KnockExplosionFX);
	}), FuseTime, false);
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
	World->OverlapMultiByProfile(Overlaps, Location, FQuat::Identity, bPlayerSide ? EnemyAttackProfile : PlayerAttackProfile,
		FCollisionShape::MakeSphere(ExplosionRadius), Params);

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
		if (!bPlayerSide) HitParams.AttackSource = TerCombatGameplayTags::AttackSource_Player;
		FTerCombatHitDispatcher::Dispatch(HitParams);
	}
}
