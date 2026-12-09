#include "TerSniperRifleWalkerCharacter.h"
#include "Ability/TerGA_SniperWalkerAttack.h"
#include "AbilitySystem/TerAbilitySystemComponent.h"
#include "Animation/AnimMontage.h"
#include "Character/TerCharacter.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Combat/TerEnemyCombatComponent.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "MontageData/TerRifleEnemyMontageData.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/ShapeComponent.h"
#include "Controller/TerWalkerAIController.h"
#include "Data/TerEnemyStatusTableRow.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "Physics/TerPhysics.h"
#include "Player/TerPlayerTags.h"
#include "TimerManager.h"

namespace TerSniperWalkerPrivate
{
	const FName BeamStartName(TEXT("User.BeamStart"));
	const FName BeamEndName(TEXT("User.BeamEnd"));
	const FName WarningProgressName(TEXT("User.WarningProgress"));
	const FName LaserHitVisibleName(TEXT("User.LaserHitVisible"));
	constexpr float MaxAimOffsetYaw = 180.f; // AO 에셋 yaw 축 범위
	constexpr float MaxTurnStepYaw = 179.f;  // Turn 애니·모션 워핑은 최단 방향으로 돌므로 한 번에 180 미만만 돈다
	constexpr float AimYawHandoverSpeed = 360.f; // 짧은 쪽 Turn 동안 AO 를 넘기는 속도(도/초)
}

ATerSniperRifleWalkerCharacter::ATerSniperRifleWalkerCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// 이동하지 않으므로 발견 지점 이탈 복귀를 쓰지 않는다.
	MaxEngageDistance = 0.f;

	// 레이저는 애니메이션과 총구 갱신이 끝난 뒤에 실제 총열 선으로 맞춘다. 갱신할 것이 있을 때만 켠다.
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	
	// 레이저는 저격 Walker 가 화면 밖이어도 보이므로 항상 실제 포즈로 갱신한다.
	GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	GetMesh()->bEnableUpdateRateOptimizations = false;
}

void ATerSniperRifleWalkerCharacter::BeginPlay()
{
	Super::BeginPlay();

	CombatComponent->OnReactionRequested.AddUniqueDynamic(this, &ThisClass::HandleSniperCombatReaction);

	AimWorldRotation = FRotator(0.f, GetActorRotation().Yaw, 0.f);
	ContinuousAimYaw = 0.f;
	bAimOffsetEnabled = true;

	if (IsValid(LaserVFX) && IsValid(RifleMesh) && RifleMesh->DoesSocketExist(MuzzleSocket))
	{
		LaserComponent = UNiagaraFunctionLibrary::SpawnSystemAttached(LaserVFX, RifleMesh, MuzzleSocket,
			FVector::ZeroVector, FRotator::ZeroRotator, EAttachLocation::SnapToTarget, false, false, ENCPoolMethod::None, true);
	}
	if (IsValid(LaserComponent))
	{
		// 레이저 파라미터는 TG_PostUpdateWork 에서 넣으므로 Niagara 는 그 뒤에 틱해야 같은 프레임에 반영된다.
		LaserComponent->SetTickBehavior(ENiagaraTickBehavior::ForceTickLast);
		LaserComponent->SetVariableFloat(TerSniperWalkerPrivate::LaserHitVisibleName, 0.f);
		SetLaserWarningProgress(0.f);
		RequestLaserUpdate();
		LaserComponent->Activate(true);
	}
}

void ATerSniperRifleWalkerCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CombatComponent->OnReactionRequested.RemoveDynamic(this, &ThisClass::HandleSniperCombatReaction);
	DestroyLaser();
	Super::EndPlay(EndPlayReason);
}

void ATerSniperRifleWalkerCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (bLaserUpdateRequested)
	{
		UpdateLaser();
	}
	bLaserUpdateRequested = false;

	if (bLaserWarningFading)
	{
		float Progress = FMath::FInterpTo(LaserWarningProgress, 0.f, DeltaTime, WarningDecaySpeed);
		if (Progress <= KINDA_SMALL_NUMBER) Progress = 0.f;
		SetLaserWarningProgress(Progress);
		bLaserWarningFading = Progress > 0.f;
	}

	// 다음 갱신 요청이 오면 다시 켠다.
	if (!bLaserWarningFading) SetActorTickEnabled(false);
}

bool ATerSniperRifleWalkerCharacter::StartAttack()
{
	if (!IsValid(TargetPlayer) || !IsValid(AIController)) return false;
	return AbilitySystemComponent->TryActivateAbilityByClass(UTerGA_SniperWalkerAttack::StaticClass(), false);
}

bool ATerSniperRifleWalkerCharacter::IsAttackActive() const
{
	const FGameplayAbilitySpec* AttackSpec = AbilitySystemComponent ? AbilitySystemComponent->FindAbilitySpecFromClass(UTerGA_SniperWalkerAttack::StaticClass()) : nullptr;
	return AttackSpec && AttackSpec->IsActive();
}

void ATerSniperRifleWalkerCharacter::CancelCombatAbilities()
{
	if (UTerGA_SniperWalkerAttack* AttackGA = GetActiveSniperAttackGA())
	{
		AttackGA->AbortAttackGA();
	}
}

bool ATerSniperRifleWalkerCharacter::ReceiveCombatHit(const FTerCombatHitRequest& Request)
{
	if (AbilitySystemComponent && AbilitySystemComponent->HasMatchingGameplayTag(TerCombatGameplayTags::State_Appearing))
	{
		return false;
	}

	const FGameplayEffectSpecHandle& Spec = Request.PoiseDamageSpec.IsValid() ? Request.PoiseDamageSpec : Request.DamageSpec;
	if (Spec.IsValid())
	{
		const FGameplayEffectContextHandle& EffectContext = Spec.Data->GetContext();
		const FTerGameplayEffectContext* Context = FTerGameplayEffectContext::Extract(EffectContext);
		const FTerCombatHitData* HitData = Context ? Context->GetCombatHitData() : nullptr;
		// 총알의 퍼펙트 가드 반격은 포이즈와 공격 상태에 영향을 주지 않는다.
		if (HitData && HitData->GetHitId() == TerCombatGameplayTags::Attack_PerfectGuardCounter.GetTag().GetTagName()) return false;

		// 감지 전(뒤쪽, 감지 범위 밖)에 공격받아도 공격자를 타깃으로 잡는다. 피격 후 HitReact 를 거쳐 바로 발견 상태가 된다.
		AActor* Attacker = EffectContext.GetInstigator() ? EffectContext.GetInstigator() : EffectContext.GetEffectCauser();
		ATerCharacter* Player = Cast<ATerCharacter>(Attacker);
		if (IsValid(Player) && IsValid(AIController) && TargetPlayer != Player && !CombatComponent->IsDead())
		{
			AIController->SetCombatTarget(Player);
		}
	}
	return Super::ReceiveCombatHit(Request);
}

void ATerSniperRifleWalkerCharacter::OnTurnMontageEnded(UAnimMontage* Montage, bool bInterrupted)
{
	bTurning = false;
	Super::OnTurnMontageEnded(Montage, bInterrupted);
}

void ATerSniperRifleWalkerCharacter::UpdateAimOffset(float DeltaTime)
{
	const float RawAimYaw = FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw, AimWorldRotation.Yaw);

	// 짧은 쪽으로 도는 Turn 동안 총을 몸 앞쪽을 지나 실제 조준 각도로 옮긴다. 반대쪽 포즈로 한 번에 건너뛰지 않는다.
	if (bAimYawHandover)
	{
		ContinuousAimYaw = FMath::FInterpConstantTo(ContinuousAimYaw, RawAimYaw, DeltaTime, TerSniperWalkerPrivate::AimYawHandoverSpeed);
		if (FMath::IsNearlyEqual(ContinuousAimYaw, RawAimYaw, 0.5f))
		{
			ContinuousAimYaw = RawAimYaw;
			bAimYawHandover = false;
		}
		return;
	}

	// 몸 기준 조준 각도를 끊지 않고 이어 간다. ±180 을 넘으면 AO 는 축 범위 끝(등 뒤 포즈)에 머물고, 반대쪽 포즈로 건너뛰지 않는다.
	// 넘어간 만큼은 TryTurnTowardYaw 가 이 값의 방향으로 몸을 돌려 되돌린다. Turn 보다 빠르게 계속 돌아도 무한히 감기지 않게 상한을 둔다.
	const float MaxWoundYaw = TerSniperWalkerPrivate::MaxAimOffsetYaw + TurnTriggerAngle;
	ContinuousAimYaw += FMath::FindDeltaAngleDegrees(ContinuousAimYaw, RawAimYaw);
	ContinuousAimYaw = FMath::Clamp(ContinuousAimYaw, -MaxWoundYaw, MaxWoundYaw);
}

void ATerSniperRifleWalkerCharacter::InitializeAimReference(const FVector& MuzzleStart, const FVector& MuzzleDirection)
{
	// 실제 총열 선이 몸 중심 평면(총열 방향 기준 X=0)을 지나는 점을 기준점으로 삼는다.
	// AO 가 상체를 돌려도 총열 선은 이 점 근처를 지나므로, 기준점→목표 방향으로 조준하면 총열 선이 목표를 지난다.
	const FTransform AimFrame(FRotator(0.f, MuzzleDirection.Rotation().Yaw, 0.f), GetActorLocation(), GetActorScale3D());
	const FVector LocalStart = AimFrame.InverseTransformPosition(MuzzleStart);
	const FVector LocalDirection = AimFrame.InverseTransformVectorNoScale(MuzzleDirection);
	AimReferenceOffset = LocalStart;
	if (LocalDirection.X > KINDA_SMALL_NUMBER)
	{
		// 총열을 따라 몸 중심 평면까지 거슬러 올라가 총열 피치에 따른 높이 차이도 반영한다.
		AimReferenceOffset -= LocalDirection * (LocalStart.X / LocalDirection.X);
	}
	// 총기 길이보다 가까운 목표에서도 전후 방향이 반전되지 않게 한다.
	AimReferenceOffset.X = 0.f;
	AimFeedbackYaw = 0.f;
	AimFeedbackPitch = 0.f;
	bHasAimFeedbackSample = false;
}

FVector ATerSniperRifleWalkerCharacter::GetAimReferenceLocation(float AimYaw) const
{
	const FTransform AimFrame(FRotator(0.f, AimYaw, 0.f), GetActorLocation(), GetActorScale3D());
	return AimFrame.TransformPosition(AimReferenceOffset);
}

FRotator ATerSniperRifleWalkerCharacter::GetAimPoseRotation(const FVector& AimPoint, float AimYaw) const
{
	FRotator AimRotation = (AimPoint - GetAimReferenceLocation(AimYaw)).Rotation();
	AimRotation.Pitch += AimPitchCorrection + AimFeedbackPitch;
	AimRotation.Yaw += AimYawCorrection + AimFeedbackYaw;
	return AimRotation.GetNormalized();
}

// 총열 선이 논리 조준점을 지나도록 AO 각도 오차를 누적한다. 총구 측면 오프셋, AO 비선형성, 상체 레이어 흔들림을 함께 보정한다.
void ATerSniperRifleWalkerCharacter::UpdateAimFeedback(const FVector& MuzzleStart, const FVector& MuzzleDirection)
{
	if (!IsValid(RifleMesh)) return;

	// 본이 갱신되지 않은 포즈(화면 밖, 같은 프레임 재호출)로 같은 오차를 반복 누적하지 않는다.
	const FTransform MuzzleInMesh = FTransform(MuzzleDirection.Rotation(), MuzzleStart).GetRelativeTransform(GetMesh()->GetComponentTransform());
	if (bHasAimFeedbackSample && MuzzleInMesh.Equals(LastAimFeedbackMuzzle, KINDA_SMALL_NUMBER)) return;
	LastAimFeedbackMuzzle = MuzzleInMesh;
	bHasAimFeedbackSample = true;

	const FVector ToTarget = AimTargetWorldLocation - MuzzleStart;
	if (ToTarget.Size2D() < AimFeedbackMinDistance || FVector::DotProduct(ToTarget.GetSafeNormal2D(), AimWorldRotation.Vector().GetSafeNormal2D()) <= 0.f) return;
	// AO 가 한계 각도에 막혀 총열이 목표에 닿지 못하는 동안의 오차는 보정값에 쌓지 않는다. Turn 으로 범위 안에 들어오면 다시 보정한다.
	if (bAimYawHandover || FMath::Abs(ContinuousAimYaw) >= TerSniperWalkerPrivate::MaxAimOffsetYaw) return;

	const FRotator DesiredRotation = ToTarget.Rotation();
	const FRotator BarrelRotation = MuzzleDirection.Rotation();
	const float YawError = FMath::FindDeltaAngleDegrees(BarrelRotation.Yaw, DesiredRotation.Yaw);
	const float PitchError = FMath::FindDeltaAngleDegrees(BarrelRotation.Pitch, DesiredRotation.Pitch);

	// 오차가 커도 건너뛰지 않고 한 번에 반영하는 양만 제한한다.
	const float YawStep = FMath::Clamp(YawError, -MaxAimFeedbackAngle, MaxAimFeedbackAngle);
	const float PitchStep = FMath::Clamp(PitchError, -MaxAimFeedbackAngle, MaxAimFeedbackAngle);
	AimFeedbackYaw = FMath::Clamp(AimFeedbackYaw + AimFeedbackGain * YawStep, -MaxAimFeedbackAngle, MaxAimFeedbackAngle);
	AimFeedbackPitch = FMath::Clamp(AimFeedbackPitch + AimFeedbackGain * PitchStep, -MaxAimFeedbackAngle, MaxAimFeedbackAngle);
}

// 플레이어의 조준 부위(spine_05) 위치
bool ATerSniperRifleWalkerCharacter::GetPlayerAimLocation(FVector& OutLocation) const
{
	const USkeletalMeshComponent* PlayerMesh = IsValid(TargetPlayer) ? TargetPlayer->GetMesh() : nullptr;
	if (!IsValid(PlayerMesh) || !PlayerMesh->DoesSocketExist(TargetAimBone)) return false;
	OutLocation = PlayerMesh->GetSocketLocation(TargetAimBone) - FVector::UpVector * TargetAimHeightOffset;
	return true;
}

UAnimMontage* ATerSniperRifleWalkerCharacter::GetFireMontage() const
{
	return IsValid(MontageData) ? MontageData->FireMontage.Get() : nullptr;
}

bool ATerSniperRifleWalkerCharacter::IsTargetInDetectRange() const
{
	return IsValid(TargetPlayer) && FVector::DistSquared(GetActorLocation(), TargetPlayer->GetActorLocation()) <= FMath::Square(DetectRadius);
}

bool ATerSniperRifleWalkerCharacter::CanSeeTarget() const
{
	if (!IsTargetInDetectRange()) return false;

	FVector MuzzleStart;
	FVector MuzzleDirection;
	FVector AimLocation;
	if (!GetMuzzleRay(MuzzleStart, MuzzleDirection) || !GetPlayerAimLocation(AimLocation)) return false;
	return !IsAimBlockedByWorld(MuzzleStart, AimLocation, *TargetPlayer);
}

bool ATerSniperRifleWalkerCharacter::IsTrackingSuspended() const
{
	if (CombatComponent->IsReacting()) return true;

	const UAbilitySystemComponent* PlayerASC = IsValid(TargetPlayer) ? TargetPlayer->GetAbilitySystemComponent() : nullptr;
	if (!PlayerASC) return false;

	static const FGameplayTagContainer SuspendTags = FGameplayTagContainer::CreateFromArray(TArray<FGameplayTag>{
		TerPlayerTags::State_Action_Dash, TerCombatGameplayTags::State_JustDodge});
	return PlayerASC->HasAnyMatchingGameplayTags(SuspendTags);
}

bool ATerSniperRifleWalkerCharacter::IsTargetSprinting() const
{
	const UAbilitySystemComponent* PlayerASC = IsValid(TargetPlayer) ? TargetPlayer->GetAbilitySystemComponent() : nullptr;
	return PlayerASC && PlayerASC->HasMatchingGameplayTag(TerPlayerTags::State_Locomotion_Sprint);
}

// 총구→목표 사이를 전투 판정을 막는 월드가 가리는지. 아군 Walker 와 플레이어는 무시한다.
bool ATerSniperRifleWalkerCharacter::IsAimBlockedByWorld(const FVector& Start, const FVector& End, const AActor& Player) const
{
	FCollisionObjectQueryParams ObjectParams;
	ObjectParams.AddObjectTypesToQuery(ECC_WorldStatic);
	ObjectParams.AddObjectTypesToQuery(ECC_WorldDynamic);
	ObjectParams.AddObjectTypesToQuery(TerObjectType::Obstacle);

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(SniperAimObstacle), false, this);
	QueryParams.AddIgnoredActor(&Player);
	// 플레이어에 붙은 액터(유체 상호작용 볼륨 등)는 플레이어의 일부로 보고 무시한다.
	TArray<AActor*> PlayerAttachedActors;
	Player.GetAttachedActors(PlayerAttachedActors, true, true);
	QueryParams.AddIgnoredActors(PlayerAttachedActors);

	TArray<FHitResult> Hits;
	GetWorld()->LineTraceMultiByObjectType(Hits, Start, End, ObjectParams, QueryParams);
	for (const FHitResult& Hit : Hits)
	{
		const AActor* HitActor = Hit.GetActor();
		if (HitActor && HitActor->IsA<ATerWalkerCharacter>()) continue;
		const UPrimitiveComponent* Component = Hit.GetComponent();
		if (IsValid(Component) && Component->GetCollisionResponseToChannel(TerTraceChannel::Combat) == ECR_Block)
		{
			return true;
		}
	}
	return false;
}

// 레이저 선에서 아군 Walker 를 통과한 첫 충돌
bool ATerSniperRifleWalkerCharacter::TraceLaserLine(const FVector& Start, const FVector& End, FHitResult& OutHit) const
{
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(SniperLaser), false, this);
	// 플레이어에 붙은 액터를 지나 플레이어 몸에 닿게 한다. 막히면 레이저가 플레이어에 닿지 않아 경고가 진행되지 않는다.
	if (IsValid(TargetPlayer))
	{
		TArray<AActor*> PlayerAttachedActors;
		TargetPlayer->GetAttachedActors(PlayerAttachedActors, true, true);
		QueryParams.AddIgnoredActors(PlayerAttachedActors);
	}
	while (GetWorld()->LineTraceSingleByChannel(OutHit, Start, End, TerTraceChannel::Combat, QueryParams))
	{
		const ATerWalkerCharacter* Walker = Cast<ATerWalkerCharacter>(OutHit.GetActor());
		if (!Walker) return true;

		QueryParams.AddIgnoredActor(Walker);
	}
	return false;
}

void ATerSniperRifleWalkerCharacter::BeginSearchAim(bool bFaceHome)
{
	bAimOffsetEnabled = true;
	if (bFaceHome)
	{
		SearchTargetYawOffset = 0.f;
		NextSearchPickTime = GetWorld()->GetTimeSeconds() + FMath::FRandRange(SearchIntervalMin, FMath::Max(SearchIntervalMin, SearchIntervalMax));
		return;
	}
	PickSearchYaw();
}

void ATerSniperRifleWalkerCharacter::PickSearchYaw()
{
	SearchTargetYawOffset = FMath::FRandRange(-SearchYawRange, SearchYawRange);
	NextSearchPickTime = GetWorld()->GetTimeSeconds() + FMath::FRandRange(SearchIntervalMin, FMath::Max(SearchIntervalMin, SearchIntervalMax));
}

// 배치 정면 기준 각도로 상체만 돌린다. 처음엔 빠르게(최대 SearchTurnSpeed), 목표에 가까워질수록 느리게 돈다.
void ATerSniperRifleWalkerCharacter::TickSearchAim(float DeltaTime)
{
	if (GetWorld()->GetTimeSeconds() >= NextSearchPickTime) PickSearchYaw();

	const float TargetYaw = HomeRotation.Yaw + SearchTargetYawOffset;
	const float YawDelta = FMath::FindDeltaAngleDegrees(AimWorldRotation.Yaw, TargetYaw);
	const float PitchDelta = FMath::FindDeltaAngleDegrees(AimWorldRotation.Pitch, 0.f);
	constexpr float SettledAngle = 0.05f;
	// 다 돌았으면 에임과 레이저를 갱신하지 않는다.
	if (FMath::Abs(YawDelta) <= SettledAngle && FMath::Abs(PitchDelta) <= SettledAngle) return;

	const float Alpha = FMath::Clamp(DeltaTime * SearchInterpSpeed, 0.f, 1.f);
	const float MaxStep = SearchTurnSpeed * DeltaTime;
	float YawStep = FMath::Clamp(YawDelta * Alpha, -MaxStep, MaxStep);
	float PitchStep = FMath::Clamp(PitchDelta * Alpha, -MaxStep, MaxStep);
	if (FMath::Abs(YawDelta - YawStep) <= SettledAngle) YawStep = YawDelta;
	if (FMath::Abs(PitchDelta - PitchStep) <= SettledAngle) PitchStep = PitchDelta;

	AimWorldRotation = FRotator(AimWorldRotation.Pitch + PitchStep, AimWorldRotation.Yaw + YawStep, 0.f).GetNormalized();
	UpdateAimOffset(DeltaTime);
	RequestLaserUpdate();
}

bool ATerSniperRifleWalkerCharacter::TryTurnTowardYaw(float TargetYaw)
{
	if (bTurning || CombatComponent->IsReacting() || CombatComponent->IsDead()) return false;

	// 최단 방향이 아니라 조준이 이어 온 쪽으로 돈다. 최단 방향으로 돌면 AO 가 등 뒤에서 반대쪽 포즈로 건너뛴다.
	// 한 번에 다 못 돈 각도는 다음 Turn 이 이어서 돈다.
	// 단, 상한까지 감겼으면 먼 쪽으로 크게 돌지 않고 짧은 쪽으로 돌며, 그동안 AO 를 실제 조준 각도로 넘긴다.
	const float ActorYaw = GetActorRotation().Yaw;
	const float MaxWoundYaw = TerSniperWalkerPrivate::MaxAimOffsetYaw + TurnTriggerAngle;
	const bool bTurnShortWay = FMath::Abs(ContinuousAimYaw) >= MaxWoundYaw - KINDA_SMALL_NUMBER;
	float DeltaYaw = FMath::FindDeltaAngleDegrees(ActorYaw, TargetYaw);
	if (!bTurnShortWay)
	{
		DeltaYaw += 360.f * FMath::RoundToFloat((ContinuousAimYaw - DeltaYaw) / 360.f);
	}
	DeltaYaw = FMath::Clamp(DeltaYaw, -TerSniperWalkerPrivate::MaxTurnStepYaw, TerSniperWalkerPrivate::MaxTurnStepYaw);
	if (!StartTurn(ActorYaw + DeltaYaw)) return false;

	bTurning = true;
	if (bTurnShortWay)
	{
		// 지금 보이는 등 뒤 포즈 각도에서 출발한다.
		ContinuousAimYaw = FMath::Clamp(ContinuousAimYaw, -TerSniperWalkerPrivate::MaxAimOffsetYaw, TerSniperWalkerPrivate::MaxAimOffsetYaw);
		bAimYawHandover = true;
	}
	return true;
}

void ATerSniperRifleWalkerCharacter::RequestLaserUpdate()
{
	if (!IsValid(LaserComponent)) return;
	bLaserUpdateRequested = true;
	SetActorTickEnabled(true);
}

void ATerSniperRifleWalkerCharacter::HoldAim(float DeltaTime)
{
	UpdateAimOffset(DeltaTime);
	RequestLaserUpdate();
}

void ATerSniperRifleWalkerCharacter::SetLaserWarningProgress(float Progress)
{
	bLaserWarningFading = false;
	LaserWarningProgress = FMath::Clamp(Progress, 0.f, 1.f);
	if (IsValid(LaserComponent))
	{
		LaserComponent->SetVariableFloat(TerSniperWalkerPrivate::WarningProgressName, LaserWarningProgress);
	}
}

void ATerSniperRifleWalkerCharacter::SetLaserVisible(bool bVisible)
{
	if (IsValid(LaserComponent) && LaserComponent->IsVisible() != bVisible)
	{
		LaserComponent->SetVisibility(bVisible);
	}
}

void ATerSniperRifleWalkerCharacter::FadeOutLaserWarning()
{
	if (!IsValid(LaserComponent) || LaserWarningProgress <= 0.f) return;
	bLaserWarningFading = true;
	SetActorTickEnabled(true);
}

// 레이저는 애니메이션이 반영된 실제 총열 선을 따라 그린다. 조준 방향으로 그리면 근접 시 총열과 레이저가 어긋난다.
void ATerSniperRifleWalkerCharacter::UpdateLaser()
{
	FVector MuzzleStart;
	FVector MuzzleDirection;
	if (!IsValid(LaserComponent) || !GetMuzzleRay(MuzzleStart, MuzzleDirection)) return;

	FHitResult Hit;
	const bool bHit = TraceLaserLine(MuzzleStart, MuzzleStart + MuzzleDirection * LaserLength, Hit);
	float Length = bHit ? FVector::Distance(MuzzleStart, Hit.ImpactPoint) : LaserLength;
	bLaserBlockedByWorld = bHit && !Cast<ATerCharacter>(Hit.GetActor());
	bLaserHitTarget = bHit && IsValid(TargetPlayer) && Hit.GetActor() == TargetPlayer.Get();

	// 플레이어 캡슐은 몸보다 커서 레이저가 몸 앞 허공에서 끝난다. 표시 길이만 조준 부위 깊이까지 늘린다.
	FVector AimLocation;
	if (bLaserHitTarget && GetPlayerAimLocation(AimLocation))
	{
		Length = FMath::Max(Length, static_cast<float>(FVector::DotProduct(AimLocation - MuzzleStart, MuzzleDirection)));
	}

	LaserComponent->SetVariablePosition(TerSniperWalkerPrivate::BeamStartName, MuzzleStart);
	LaserComponent->SetVariablePosition(TerSniperWalkerPrivate::BeamEndName, MuzzleStart + MuzzleDirection * Length);

	// 보이는 표면에만 접촉점을 표시한다. 전투 트레이스가 막히는 숨겨진 활성화 볼륨은 제외한다.
	const UPrimitiveComponent* HitComponent = Hit.GetComponent();
	const AActor* HitActor = Hit.GetActor();
	const bool bSurfaceHit = bHit && IsValid(HitActor) && !HitActor->IsHidden()
		&& !Cast<ATerCharacter>(HitActor) && IsValid(HitComponent)
		&& !HitComponent->IsA<UShapeComponent>() && HitComponent->IsVisible() && !HitComponent->bHiddenInGame;
	LaserComponent->SetVariableFloat(TerSniperWalkerPrivate::LaserHitVisibleName, bSurfaceHit ? 1.f : 0.f);
}

void ATerSniperRifleWalkerCharacter::DestroyLaser()
{
	bLaserUpdateRequested = false;
	bLaserWarningFading = false;
	bLaserHitTarget = false;
	if (IsValid(LaserComponent)) LaserComponent->DestroyComponent();
	LaserComponent = nullptr;
	GetWorld()->GetTimerManager().ClearTimer(LaserRestoreTimerHandle);
}

bool ATerSniperRifleWalkerCharacter::IsFireReady() const
{
	if (GetWorld()->GetTimerManager().TimerExists(LaserRestoreTimerHandle)) return false;
	return GetWorld()->GetTimeSeconds() - LastFireTime >= FireInterval;
}

void ATerSniperRifleWalkerCharacter::MarkFired()
{
	LastFireTime = GetWorld()->GetTimeSeconds();
	SetLaserWarningProgress(0.f);

	if (LaserRestoreDelay <= 0.f) return;

	SetLaserVisible(false);
	GetWorld()->GetTimerManager().SetTimer(LaserRestoreTimerHandle, this, &ThisClass::RestoreLaserAfterFire, LaserRestoreDelay, false);
}

void ATerSniperRifleWalkerCharacter::RestoreLaserAfterFire()
{
	SetLaserVisible(true);
	RequestLaserUpdate();
}

UTerGA_SniperWalkerAttack* ATerSniperRifleWalkerCharacter::GetActiveSniperAttackGA() const
{
	const FGameplayAbilitySpec* Spec = AbilitySystemComponent ? AbilitySystemComponent->FindAbilitySpecFromClass(UTerGA_SniperWalkerAttack::StaticClass()) : nullptr;
	UTerGA_SniperWalkerAttack* AttackGA = Spec ? Cast<UTerGA_SniperWalkerAttack>(Spec->GetPrimaryInstance()) : nullptr;
	return AttackGA && AttackGA->IsActive() ? AttackGA : nullptr;
}

// 피격은 공격(발견 상태)을 유지한 채 일시정지했다가 재개한다.
bool ATerSniperRifleWalkerCharacter::ShouldPreserveAttackForReaction(const FTerCombatReactionResult& Result) const
{
	return Result.Reaction == ETerCombatReaction::PoiseBroken && GetActiveSniperAttackGA() != nullptr;
}

bool ATerSniperRifleWalkerCharacter::ShouldEnterHitReactState(const FTerCombatReactionResult& Result) const
{
	return !ShouldPreserveAttackForReaction(Result);
}

void ATerSniperRifleWalkerCharacter::InitAbilitySystemComponent()
{
	Super::InitAbilitySystemComponent();

	// 공격 GA 에 구글시트에서 가져온 약공격 값 세팅
	const FGameplayAbilitySpecHandle AttackHandle = AbilitySystemComponent->GiveAbility(FGameplayAbilitySpec(UTerGA_SniperWalkerAttack::StaticClass(), 1, INDEX_NONE, this));
	FGameplayAbilitySpec* AttackSpec = AbilitySystemComponent->FindAbilitySpecFromHandle(AttackHandle);
	UTerGA_SniperWalkerAttack* AttackGA = AttackSpec ? Cast<UTerGA_SniperWalkerAttack>(AttackSpec->GetPrimaryInstance()) : nullptr;
	if (AttackGA && !BalanceRow.IsNull())
	{
		if (const FTerEnemyStatusTableRow* Values = BalanceRow.GetRow<FTerEnemyStatusTableRow>(TEXT("EnemyStatus")))
		{
			AttackGA->SetAttackDamage(Values->WeakDamage, Values->WeakPoiseDamage);
		}
	}
}

void ATerSniperRifleWalkerCharacter::HandleSniperCombatReaction(FTerCombatReactionResult Result, FVector AttackDirection)
{
	if (Result.Reaction != ETerCombatReaction::Death) return;

	bAimOffsetEnabled = false;
	DestroyLaser();
}
