#include "TerRifleWalkerCharacter.h"
#include "Ability/TerGA_RifleWalkerAttack.h"
#include "Character/TerCharacter.h"
#include "Controller/TerRifleWalkerAIController.h"
#include "AbilitySystem/TerAbilitySystemComponent.h"
#include "Data/TerEnemyStatusTableRow.h"
#include "Common/TerEnemyMontageData.h"
#include "NiagaraFunctionLibrary.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Combat/TerEnemyCombatComponent.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Components/SkeletalMeshComponent.h"

ATerRifleWalkerCharacter::ATerRifleWalkerCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

bool ATerRifleWalkerCharacter::StartAttack()
{
	if (!IsValid(TargetPlayer) || !IsValid(AIController)) return false;
	return AbilitySystemComponent->TryActivateAbilityByClass(UTerGA_RifleWalkerAttack::StaticClass(), false);
}

bool ATerRifleWalkerCharacter::CanDodge() const
{
	// 피격 모션과 넉백을 회피 요청으로 끊지 않는다.
	return !CombatComponent->IsReacting();
}

bool ATerRifleWalkerCharacter::ReceiveCombatHit(const FTerCombatHitRequest& Request)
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

void ATerRifleWalkerCharacter::UpdateAimOffset()
{
	const float ActorYaw = GetActorRotation().Yaw;
	const float RawAimYaw = FMath::FindDeltaAngleDegrees(ActorYaw, AimWorldRotation.Yaw);
	const float AimYawDelta = FMath::FindDeltaAngleDegrees(ContinuousAimYaw, RawAimYaw);
	ContinuousAimYaw = FMath::Clamp(ContinuousAimYaw + AimYawDelta, -180.f, 180.f);
}

void ATerRifleWalkerCharacter::InitializeAimReference(const FVector& MuzzleStart, const FVector& MuzzleDirection)
{
	// 실제 총열 선이 몸 중심 평면(총열 방향 기준 X=0)을 지나는 점을 기준점으로 삼는다.
	// AO 가 상체를 돌려도 총열 선은 이 점 근처를 지나므로, 기준점→목표 방향으로 조준하면 총열 선이 목표를 지난다.
	// AO 결과인 총구 위치를 매 프레임 AO 입력으로 다시 쓰지 않도록 공격마다 한 번만 잡는다.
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

FVector ATerRifleWalkerCharacter::GetAimReferenceLocation(float AimYaw) const
{
	// 실제 총구 포즈와 독립적인 조준 기준을 현재 캐릭터 위치에 적용한다.
	const FTransform AimFrame(FRotator(0.f, AimYaw, 0.f), GetActorLocation(), GetActorScale3D());
	return AimFrame.TransformPosition(AimReferenceOffset);
}

FRotator ATerRifleWalkerCharacter::GetAimPoseRotation(const FVector& AimPoint, float AimYaw) const
{
	FRotator AimRotation = (AimPoint - GetAimReferenceLocation(AimYaw)).Rotation();
	AimRotation.Pitch += AimPitchCorrection + AimFeedbackPitch;
	AimRotation.Yaw += AimYawCorrection + AimFeedbackYaw;
	return AimRotation.GetNormalized();
}

// 레이저가 논리 조준점을 지나도록 AO 각도 오차를 누적한다. 총구 측면 오프셋, AO 비선형성, 상체 레이어 흔들림을 함께 보정한다.
void ATerRifleWalkerCharacter::UpdateAimFeedback(const FVector& MuzzleStart, const FVector& MuzzleDirection)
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

// 플레이어의 spine_05 위치 리턴
bool ATerRifleWalkerCharacter::GetPlayerAimLocation(FVector& OutLocation) const
{
	const USkeletalMeshComponent* PlayerMesh = IsValid(TargetPlayer) ? TargetPlayer->GetMesh() : nullptr;
	if (!IsValid(PlayerMesh) || !PlayerMesh->DoesSocketExist(TargetAimBone)) return false;
	OutLocation = PlayerMesh->GetSocketLocation(TargetAimBone) - FVector::UpVector * TargetAimHeightOffset;
	return true;
}

// Rifle의 MuzzleSocket 위치 리턴
FVector ATerRifleWalkerCharacter::GetMuzzleLocation() const
{
	if (!IsValid(RifleMesh) || !IsValid(TargetPlayer)) return FVector::ZeroVector;
	static const FName MuzzleSocket(TEXT("Muzzle"));
	if (!RifleMesh->DoesSocketExist(MuzzleSocket)) return FVector::ZeroVector;

	return RifleMesh->GetSocketLocation(MuzzleSocket);
}

bool ATerRifleWalkerCharacter::GetMuzzleRay(FVector& OutStart, FVector& OutDirection) const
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

UAnimMontage* ATerRifleWalkerCharacter::GetFireMontage() const
{
	return IsValid(MontageData) ? MontageData->FireMontage.Get() : nullptr;
}

void ATerRifleWalkerCharacter::PlayMuzzleFlash(const FVector& ShotDirection)
{
	if (MuzzleFlashSystems.IsEmpty()) return;

	NextMuzzleFlashIndex %= MuzzleFlashSystems.Num();
	UNiagaraSystem* System = MuzzleFlashSystems[NextMuzzleFlashIndex].Get();
	NextMuzzleFlashIndex = (NextMuzzleFlashIndex + 1) % MuzzleFlashSystems.Num();
	if (!IsValid(System)) return;

	UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, System, GetMuzzleLocation(), ShotDirection.Rotation(), FVector::OneVector, true, true, ENCPoolMethod::AutoRelease);
}

UTerGA_RifleWalkerAttack* ATerRifleWalkerCharacter::GetActiveRifleAttackGA() const
{
	const FGameplayAbilitySpec* Spec = AbilitySystemComponent ? AbilitySystemComponent->FindAbilitySpecFromClass(UTerGA_RifleWalkerAttack::StaticClass()) : nullptr;
	UTerGA_RifleWalkerAttack* AttackGA = Spec ? Cast<UTerGA_RifleWalkerAttack>(Spec->GetPrimaryInstance()) : nullptr;

	return AttackGA && AttackGA->IsActive() ? AttackGA : nullptr;
}

// Light 피격 시 true 리턴. 공격 복구에 사용
bool ATerRifleWalkerCharacter::ShouldPreserveAttackForReaction(const FTerCombatReactionResult& Result) const
{
	return Result.Reaction == ETerCombatReaction::PoiseBroken && Result.ReactionStage == TerCombatGameplayTags::Reaction_Light && GetActiveRifleAttackGA() != nullptr;
}

bool ATerRifleWalkerCharacter::ShouldEnterHitReactState(const FTerCombatReactionResult& Result) const
{
	return !ShouldPreserveAttackForReaction(Result);
}

void ATerRifleWalkerCharacter::InitAbilitySystemComponent()
{
	Super::InitAbilitySystemComponent();
	
	// TerGA_RifleWalkerAttack 에 구글시트에서 가져온 공격력 값 세팅
	FGameplayAbilitySpecHandle AttackHandle = AbilitySystemComponent->GiveAbility(FGameplayAbilitySpec(UTerGA_RifleWalkerAttack::StaticClass(), 1, INDEX_NONE, this));
	FGameplayAbilitySpec* AttackSpec = AbilitySystemComponent->FindAbilitySpecFromHandle(AttackHandle);
	UTerGA_RifleWalkerAttack* EnemyAttackGA = AttackSpec ? Cast<UTerGA_RifleWalkerAttack>(AttackSpec->GetPrimaryInstance()) : nullptr;
	if (EnemyAttackGA && !BalanceRow.IsNull())
	{
		if (const FTerEnemyStatusTableRow* Values = BalanceRow.GetRow<FTerEnemyStatusTableRow>(TEXT("EnemyStatus")))
		{
			EnemyAttackGA->SetAttackDamage(Values->WeakDamage, Values->WeakPoiseDamage);
		}
	}
}

void ATerRifleWalkerCharacter::BeginPlay()
{
	Super::BeginPlay();
	
	TInlineComponentArray<UStaticMeshComponent*> StaticMeshes(this);
	for (UStaticMeshComponent* Component : StaticMeshes)
	{
		if (!Component->ComponentHasTag(TEXT("Rifle"))) continue;

		RifleMesh = Component;
		break;
	}
}

bool ATerRifleWalkerCharacter::IsAttackActive() const
{
	const FGameplayAbilitySpec* AttackSpec = AbilitySystemComponent ? AbilitySystemComponent->FindAbilitySpecFromClass(UTerGA_RifleWalkerAttack::StaticClass()) : nullptr;
	return AttackSpec && AttackSpec->IsActive();
}

void ATerRifleWalkerCharacter::CancelCombatAbilities()
{
	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponent())
	{
		const FGameplayAbilitySpec* Spec = ASC->FindAbilitySpecFromClass(UTerGA_RifleWalkerAttack::StaticClass());
		UTerGA_RifleWalkerAttack* AttackGA = Spec ? Cast<UTerGA_RifleWalkerAttack>(Spec->GetPrimaryInstance()) : nullptr;
		if (AttackGA) AttackGA->AbortAttackGA();
	}
}



