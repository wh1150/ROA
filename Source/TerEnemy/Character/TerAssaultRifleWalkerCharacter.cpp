#include "TerAssaultRifleWalkerCharacter.h"
#include "Ability/TerGA_AssaultRifleWalkerAttack.h"
#include "Character/TerCharacter.h"
#include "Controller/TerAssaultRifleWalkerAIController.h"
#include "AbilitySystem/TerAbilitySystemComponent.h"
#include "Data/TerEnemyStatusTableRow.h"
#include "MontageData/TerRifleEnemyMontageData.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraComponent.h"
#include "TimerManager.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Combat/TerEnemyCombatComponent.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Components/SkeletalMeshComponent.h"

ATerAssaultRifleWalkerCharacter::ATerAssaultRifleWalkerCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	DisplayName = NSLOCTEXT("TerEnemy", "AssaultRifleWalker", "Assault Rifle Walker");
}

bool ATerAssaultRifleWalkerCharacter::StartAttack()
{
	if (!IsValid(TargetPlayer) || !IsValid(AIController) || bPlayerDead) return false;
	return AbilitySystemComponent->TryActivateAbilityByClass(UTerGA_AssaultRifleWalkerAttack::StaticClass(), false);
}

bool ATerAssaultRifleWalkerCharacter::CanDodge() const
{
	// 피격 모션과 넉백을 회피 요청으로 끊지 않는다.
	return !CombatComponent->IsReacting();
}

bool ATerAssaultRifleWalkerCharacter::ReceiveCombatHit(const FTerCombatHitRequest& Request)
{
	if (Request.PoiseDamageSpec.IsValid())
	{
		const FTerGameplayEffectContext* Context = FTerGameplayEffectContext::Extract(Request.PoiseDamageSpec.Data->GetContext());
		const FTerCombatHitData* HitData = Context ? Context->GetCombatHitData() : nullptr;
		// 총알의 퍼펙트 가드 반격은 포이즈와 공격 상태에 영향을 주지 않는다.
		if (HitData && HitData->GetHitId() == TerCombatGameplayTags::Attack_PerfectGuardCounter.GetTag().GetTagName()) return false;
	}
	return Super::ReceiveCombatHit(Request);
}

void ATerAssaultRifleWalkerCharacter::UpdateAimOffset()
{
	const float ActorYaw = GetActorRotation().Yaw;
	const float RawAimYaw = FMath::FindDeltaAngleDegrees(ActorYaw, AimWorldRotation.Yaw);
	const float AimYawDelta = FMath::FindDeltaAngleDegrees(ContinuousAimYaw, RawAimYaw);
	const float MaxAimYaw = bStanding ? 180.f : 120.f;
	ContinuousAimYaw = FMath::Clamp(ContinuousAimYaw + AimYawDelta, -MaxAimYaw, MaxAimYaw);
}

void ATerAssaultRifleWalkerCharacter::InitializeAimReference(const FVector& MuzzleStart, const FVector& MuzzleDirection)
{
	// 실제 총열 선이 몸 중심 평면(총열 방향 기준 X=0)을 지나는 점을 기준점으로 삼는다.
	// AO 가 상체를 돌려도 총열 선은 이 점 근처를 지나므로, 기준점→목표 방향으로 조준하면 총열 선이 목표를 지난다.
	// AO 입력 기준점은 조준 자세에 진입할 때 잡아 총구 포즈와의 순환 의존을 줄인다.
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

FVector ATerAssaultRifleWalkerCharacter::GetAimReferenceLocation(float AimYaw) const
{
	// 실제 총구 포즈와 독립적인 조준 기준을 현재 캐릭터 위치에 적용한다.
	const FTransform AimFrame(FRotator(0.f, AimYaw, 0.f), GetActorLocation(), GetActorScale3D());
	return AimFrame.TransformPosition(AimReferenceOffset);
}

FRotator ATerAssaultRifleWalkerCharacter::GetAimPoseRotation(const FVector& AimPoint, float AimYaw) const
{
	FRotator AimRotation = (AimPoint - GetAimReferenceLocation(AimYaw)).Rotation();
	AimRotation.Pitch += AimPitchCorrection + AimFeedbackPitch;
	AimRotation.Yaw += AimYawCorrection + AimFeedbackYaw;
	return AimRotation.GetNormalized();
}

// 총열이 논리 조준점을 향하도록 AO 각도 오차를 누적한다. 총구 측면 오프셋, AO 비선형성, 상체 레이어 흔들림을 함께 보정한다.
void ATerAssaultRifleWalkerCharacter::UpdateAimFeedback(const FVector& MuzzleStart, const FVector& MuzzleDirection)
{
	if (!IsValid(RifleMesh)) return;

	// 본이 갱신되지 않은 포즈(화면 밖, 같은 프레임 재호출)로 같은 오차를 반복 누적하지 않는다.
	const FTransform MuzzleInMesh = FTransform(MuzzleDirection.Rotation(), MuzzleStart).GetRelativeTransform(GetMesh()->GetComponentTransform());
	if (bHasAimFeedbackSample && MuzzleInMesh.Equals(LastAimFeedbackMuzzle, KINDA_SMALL_NUMBER)) return;
	LastAimFeedbackMuzzle = MuzzleInMesh;
	bHasAimFeedbackSample = true;

	const FVector ToTarget = AimTargetWorldLocation - MuzzleStart;
	if (ToTarget.Size2D() < AimFeedbackMinDistance || FVector::DotProduct(ToTarget.GetSafeNormal2D(), AimWorldRotation.Vector().GetSafeNormal2D()) <= 0.f) return;

	const FRotator DesiredRotation = ToTarget.Rotation();
	const FRotator BarrelRotation = MuzzleDirection.Rotation();
	const float YawError = FMath::FindDeltaAngleDegrees(BarrelRotation.Yaw, DesiredRotation.Yaw);
	const float PitchError = FMath::FindDeltaAngleDegrees(BarrelRotation.Pitch, DesiredRotation.Pitch);
	
	// 오차가 커도 건너뛰지 않고 한 번에 반영하는 양만 제한한다. 건너뛰면 보정값이 한도 근처에 묶인 채 다시 풀리지 않는다.
	const float YawStep = FMath::Clamp(YawError, -MaxAimFeedbackAngle, MaxAimFeedbackAngle);
	const float PitchStep = FMath::Clamp(PitchError, -MaxAimFeedbackAngle, MaxAimFeedbackAngle);
	AimFeedbackYaw = FMath::Clamp(AimFeedbackYaw + AimFeedbackGain * YawStep, -MaxAimFeedbackAngle, MaxAimFeedbackAngle);
	AimFeedbackPitch = FMath::Clamp(AimFeedbackPitch + AimFeedbackGain * PitchStep, -MaxAimFeedbackAngle, MaxAimFeedbackAngle);
}

void ATerAssaultRifleWalkerCharacter::OnSquadEngaged(ATerCharacter* Player)
{
	const bool bNewTarget = TargetPlayer != Player;
	Super::OnSquadEngaged(Player);
	if (!bNewTarget || !IsValid(Player) || !IsValid(AIController)
		|| AIController->TargetPlayer != Player || CombatComponent->IsDead()) return;
	
	bAimReferenceCaptured = false;
	ContinuousAimYaw = 0.f;
	AimReferenceReadyTime = GetWorld()->GetTimeSeconds() + 0.2;
	FVector MuzzleStart;
	FVector MuzzleDirection;
	if (GetMuzzleRay(MuzzleStart, MuzzleDirection)) InitializeAimReference(MuzzleStart, MuzzleDirection);

	bAimOffsetEnabled = true;
	FTimerManagerTimerParameters TimerParameters;
	TimerParameters.bLoop = true;
	TimerParameters.bMaxOncePerFrame = true;
	GetWorldTimerManager().SetTimer(CombatAimTimerHandle, this, &ThisClass::UpdateCombatAim, 0.02f, TimerParameters);
	UpdateCombatAim();
}

void ATerAssaultRifleWalkerCharacter::UpdateCombatAim()
{
	FVector PlayerAimLocation;
	if (bPlayerDead || CombatComponent->IsDead() || !IsValid(AIController)
		|| AIController->TargetPlayer != TargetPlayer || !GetPlayerAimLocation(PlayerAimLocation))
	{
		bAimOffsetEnabled = false;
		GetWorldTimerManager().ClearTimer(CombatAimTimerHandle);
		return;
	}

	FVector MuzzleStart;
	FVector MuzzleDirection;
	if (!CombatComponent->IsReacting() && !bIsDodging && GetWorld()->GetTimeSeconds() >= AimReferenceReadyTime
		&& GetMuzzleRay(MuzzleStart, MuzzleDirection))
	{
		if (!bAimReferenceCaptured)
		{
			InitializeAimReference(MuzzleStart, MuzzleDirection);
			bAimReferenceCaptured = true;
		}
		else
		{
			UpdateAimFeedback(MuzzleStart, MuzzleDirection);
		}
	}

	PlayerAimLocation -= FVector::UpVector * TargetAimHeightOffset;
	const float ReferenceYaw = (PlayerAimLocation - GetActorLocation()).Rotation().Yaw;
	const FVector AimOrigin = GetAimReferenceLocation(ReferenceYaw);
	const FVector ToPlayer = PlayerAimLocation - AimOrigin;
	FRotator AimDirection = ToPlayer.IsNearlyZero() ? GetActorRotation() : ToPlayer.Rotation();
	AimDirection.Pitch = FMath::Clamp(AimDirection.Pitch, -MaxAimPitch, MaxAimPitch);
	AimTargetWorldLocation = AimOrigin + AimDirection.Vector() * FMath::Max(ToPlayer.Size(), MinAimDistance);
	AimWorldRotation = GetAimPoseRotation(AimTargetWorldLocation, ReferenceYaw);
	UpdateAimOffset();
	
	if (UTerGA_AssaultRifleWalkerAttack* Attack = GetActiveAssaultRifleAttackGA())
	{
		Attack->TryRepositionPerfectFire();
	}
}

bool ATerAssaultRifleWalkerCharacter::GetPlayerAimLocation(FVector& OutLocation) const
{
	if (!IsValid(TargetPlayer)) return false;

	const USkeletalMeshComponent* PlayerMesh = TargetPlayer->GetMesh();
	OutLocation = IsValid(PlayerMesh) && PlayerMesh->DoesSocketExist(TargetAimBone) ? PlayerMesh->GetSocketLocation(TargetAimBone) : TargetPlayer->GetActorLocation();
	return true;
}

bool ATerAssaultRifleWalkerCharacter::GetMuzzleRay(FVector& OutStart, FVector& OutDirection) const
{
	OutStart = FVector::ZeroVector;
	OutDirection = FVector::ZeroVector;
	if (!IsValid(RifleMesh)) return false;
	static const FName MuzzleSocket(TEXT("Muzzle"));
	if (!RifleMesh->DoesSocketExist(MuzzleSocket)) return false;

	// Muzzle의 +X는 에셋에서 확인한 실제 총열의 전방 축이다.
	const FTransform MuzzleTransform = RifleMesh->GetSocketTransform(MuzzleSocket, RTS_World);
	OutStart = MuzzleTransform.GetLocation();
	OutDirection = MuzzleTransform.GetUnitAxis(EAxis::X);
	return true;
}

UAnimMontage* ATerAssaultRifleWalkerCharacter::GetFireMontage() const
{
	if (!IsValid(MontageData)) return nullptr;
	if (bStanding)
	{
		return MontageData->FireMontage.Get();
	}
	
	return MontageData->CrouchFireMontage.Get();
}

UAnimMontage* ATerAssaultRifleWalkerCharacter::GetSitDownMontage() const
{
	return IsValid(MontageData) ? MontageData->SitDownMontage.Get() : nullptr;
}

UAnimMontage* ATerAssaultRifleWalkerCharacter::GetStandUpMontage() const
{
	return IsValid(MontageData) ? MontageData->StandUpMontage.Get() : nullptr;
}

void ATerAssaultRifleWalkerCharacter::PlayShotVFX(const FVector& ShotStart, const FVector& ShotEnd, const FVector& ShotDirection)
{
	const FRotator ShotRotation = ShotDirection.Rotation();
	if (!MuzzleFlashSystems.IsEmpty())
	{
		NextMuzzleFlashIndex %= MuzzleFlashSystems.Num();
		if (UNiagaraSystem* System = MuzzleFlashSystems[NextMuzzleFlashIndex].Get())
		{
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, System, ShotStart, ShotRotation, FVector::OneVector, true, true, ENCPoolMethod::AutoRelease);
		}
		NextMuzzleFlashIndex = (NextMuzzleFlashIndex + 1) % MuzzleFlashSystems.Num();
	}

	if (!IsValid(BulletVFX)) return;
	if (UNiagaraComponent* Bullet = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, BulletVFX, ShotStart, ShotRotation, FVector::OneVector, true, false, ENCPoolMethod::AutoRelease))
	{
		static const FName TraceEndParameter(TEXT("User.TraceEnd"));
		Bullet->SetVariablePosition(TraceEndParameter, ShotEnd);
		Bullet->Activate(true);
	}
}

void ATerAssaultRifleWalkerCharacter::PlayPerfectFireWarningLightVFX()
{
	if (IsValid(PerfectFireWarningLightComponent))
	{
		PerfectFireWarningLightComponent->Activate(true);
	}
}

void ATerAssaultRifleWalkerCharacter::StopPerfectFireWarningLightVFX()
{
	if (IsValid(PerfectFireWarningLightComponent))
	{
		PerfectFireWarningLightComponent->DeactivateImmediate();
	}
}

UTerGA_AssaultRifleWalkerAttack* ATerAssaultRifleWalkerCharacter::GetActiveAssaultRifleAttackGA() const
{
	const FGameplayAbilitySpec* Spec = AbilitySystemComponent ? AbilitySystemComponent->FindAbilitySpecFromClass(UTerGA_AssaultRifleWalkerAttack::StaticClass()) : nullptr;
	UTerGA_AssaultRifleWalkerAttack* AttackGA = Spec ? Cast<UTerGA_AssaultRifleWalkerAttack>(Spec->GetPrimaryInstance()) : nullptr;

	return AttackGA && AttackGA->IsActive() ? AttackGA : nullptr;
}

// Light 피격 시 true 리턴. 공격 복구에 사용
bool ATerAssaultRifleWalkerCharacter::ShouldPreserveAttackForReaction(const FTerCombatReactionResult& Result) const
{
	return Result.Reaction == ETerCombatReaction::PoiseBroken && Result.ReactionStage == TerCombatGameplayTags::Reaction_Light && GetActiveAssaultRifleAttackGA() != nullptr;
}

bool ATerAssaultRifleWalkerCharacter::ShouldEnterHitReactState(const FTerCombatReactionResult& Result) const
{
	return !ShouldPreserveAttackForReaction(Result);
}

void ATerAssaultRifleWalkerCharacter::InitAbilitySystemComponent()
{
	Super::InitAbilitySystemComponent();
	
	// TerGA_AssaultRifleWalkerAttack 에 구글시트에서 가져온 공격력 값 세팅
	FGameplayAbilitySpecHandle AttackHandle = AbilitySystemComponent->GiveAbility(FGameplayAbilitySpec(UTerGA_AssaultRifleWalkerAttack::StaticClass(), 1, INDEX_NONE, this));
	FGameplayAbilitySpec* AttackSpec = AbilitySystemComponent->FindAbilitySpecFromHandle(AttackHandle);
	UTerGA_AssaultRifleWalkerAttack* EnemyAttackGA = AttackSpec ? Cast<UTerGA_AssaultRifleWalkerAttack>(AttackSpec->GetPrimaryInstance()) : nullptr;
	if (EnemyAttackGA && !BalanceRow.IsNull())
	{
		if (const FTerEnemyStatusTableRow* Values = BalanceRow.GetRow<FTerEnemyStatusTableRow>(TEXT("EnemyStatus")))
		{
			EnemyAttackGA->SetAttackDamage(Values->WeakDamage, Values->WeakPoiseDamage);
		}
	}
}

void ATerAssaultRifleWalkerCharacter::BeginPlay()
{
	Super::BeginPlay();
	
	TInlineComponentArray<UStaticMeshComponent*> StaticMeshes(this);
	for (UStaticMeshComponent* Component : StaticMeshes)
	{
		if (!Component->ComponentHasTag(TEXT("Rifle"))) continue;

		RifleMesh = Component;
		break;
	}
	
	static const FName WarningEyeSocket(TEXT("EyeWarning"));
	USkeletalMeshComponent* BodyMesh = GetMesh();

	if (IsValid(PerfectFireWarningLightSystem) && IsValid(BodyMesh) && BodyMesh->DoesSocketExist(WarningEyeSocket))
	{
		PerfectFireWarningLightComponent = UNiagaraFunctionLibrary::SpawnSystemAttached(PerfectFireWarningLightSystem, BodyMesh, WarningEyeSocket, FVector::ZeroVector, FRotator::ZeroRotator, EAttachLocation::SnapToTarget, false, false, ENCPoolMethod::None, false);
	}
}

void ATerAssaultRifleWalkerCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(CombatAimTimerHandle);
	Super::EndPlay(EndPlayReason);
}

bool ATerAssaultRifleWalkerCharacter::IsAttackActive() const
{
	const FGameplayAbilitySpec* AttackSpec = AbilitySystemComponent ? AbilitySystemComponent->FindAbilitySpecFromClass(UTerGA_AssaultRifleWalkerAttack::StaticClass()) : nullptr;
	return AttackSpec && AttackSpec->IsActive();
}

void ATerAssaultRifleWalkerCharacter::CancelCombatAbilities()
{
	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponent())
	{
		const FGameplayAbilitySpec* Spec = ASC->FindAbilitySpecFromClass(UTerGA_AssaultRifleWalkerAttack::StaticClass());
		UTerGA_AssaultRifleWalkerAttack* AttackGA = Spec ? Cast<UTerGA_AssaultRifleWalkerAttack>(Spec->GetPrimaryInstance()) : nullptr;
		if (AttackGA) AttackGA->AbortAttackGA();
	}
}
