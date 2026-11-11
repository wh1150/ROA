#include "TerMeleeWalkerCharacter.h"
#include "Controller/TerMeleeWalkerAIController.h"
#include "Ability/TerGA_MeleeWalkerAttack.h"
#include "Ability/TerGA_SpearWalkerCharge.h"
#include "AbilitySystem/TerAbilitySystemComponent.h"
#include "AI/Combat/TerAIAttackTraceComponent.h"
#include "AI/Combat/TerAIAnimNotifyState_AttackTrace.h"
#include "Algo/RandomShuffle.h"
#include "Animation/AnimMontage.h"
#include "AnimNotifyState_MotionWarping.h"
#include "Character/TerCharacter.h"
#include "Combat/TerEnemyCombatComponent.h"
#include "Common/TerEnemyMontageData.h"
#include "Common/TerEnemyNativeGameplayTags.h"
#include "Common/TerWeaponAirTrailComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Data/TerEnemyStatusTableRow.h"
#include "MotionWarpingComponent.h"
#include "RootMotionModifier.h"

ATerMeleeWalkerCharacter::ATerMeleeWalkerCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	AttackTrace = CreateDefaultSubobject<UAIAttackTraceComponent>(TEXT("AIAttackTrace"));
	WeaponAirTrail = CreateDefaultSubobject<UTerWeaponAirTrailComponent>(TEXT("WeaponAirTrail"));
}

void ATerMeleeWalkerCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	AttackTrace->EndAttack();
	Super::EndPlay(EndPlayReason);
}

void ATerMeleeWalkerCharacter::OnSquadEngaged(ATerCharacter* Player)
{
	if (!IsValid(Player) || !IsValid(AIController)) return;

	MaintainDistanceToPlayer = GetCapsuleComponent()->GetScaledCapsuleRadius() + Player->GetCapsuleComponent()->GetScaledCapsuleRadius() + AttackDistanceAdjustment;
	Super::OnSquadEngaged(Player);
}

ATerMeleeWalkerAIController* ATerMeleeWalkerCharacter::GetMeleeAIController() const
{
	return Cast<ATerMeleeWalkerAIController>(AIController);
}

bool ATerMeleeWalkerCharacter::IsAttackActive() const
{
	const FGameplayAbilitySpec* AttackSpec = AbilitySystemComponent ? AbilitySystemComponent->FindAbilitySpecFromClass(UTerGA_MeleeWalkerAttack::StaticClass()) : nullptr;
	return AttackSpec && AttackSpec->IsActive();
}

void ATerMeleeWalkerCharacter::CancelCombatAbilities()
{
	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponent())
	{
		const FGameplayAbilitySpec* Spec = ASC->FindAbilitySpecFromClass(UTerGA_SpearWalkerCharge::StaticClass());
		UTerGA_SpearWalkerCharge* ChargeGA = Spec ? Cast<UTerGA_SpearWalkerCharge>(Spec->GetPrimaryInstance()) : nullptr;
		if (ChargeGA) ChargeGA->AbortChargeGA();

		Spec = ASC->FindAbilitySpecFromClass(UTerGA_MeleeWalkerAttack::StaticClass());
		UTerGA_MeleeWalkerAttack* AttackGA = Spec ? Cast<UTerGA_MeleeWalkerAttack>(Spec->GetPrimaryInstance()) : nullptr;
		if (AttackGA) AttackGA->AbortAttackGA();
	}
}

void ATerMeleeWalkerCharacter::InitAbilitySystemComponent()
{
	AttackTrace->SetTraceMesh(GetMesh());
	Super::InitAbilitySystemComponent();

	// TerGA_MeleeWalkerAttack 에 구글시트에서 가져온 공격력 값 세팅
	FGameplayAbilitySpecHandle AttackHandle = AbilitySystemComponent->GiveAbility(FGameplayAbilitySpec(UTerGA_MeleeWalkerAttack::StaticClass(), 1, INDEX_NONE, this));
	FGameplayAbilitySpec* AttackSpec = AbilitySystemComponent->FindAbilitySpecFromHandle(AttackHandle);
	UTerGA_MeleeWalkerAttack* EnemyAttackGA = AttackSpec ? Cast<UTerGA_MeleeWalkerAttack>(AttackSpec->GetPrimaryInstance()) : nullptr;
	if (EnemyAttackGA && !BalanceRow.IsNull())
	{
		if (const FTerEnemyStatusTableRow* Values = BalanceRow.GetRow<FTerEnemyStatusTableRow>(TEXT("EnemyStatus")))
		{
			EnemyAttackGA->SetAttackDamage(Values->WeakDamage, Values->WeakPoiseDamage, Values->StrongDamage, Values->StrongPoiseDamage);
		}
	}

	// TerGA_SpearWalkerCharge 에 공격력 세팅
	AttackHandle = AbilitySystemComponent->GiveAbility(FGameplayAbilitySpec(UTerGA_SpearWalkerCharge::StaticClass(), 1, INDEX_NONE, this));
	AttackSpec = AbilitySystemComponent->FindAbilitySpecFromHandle(AttackHandle);
	UTerGA_SpearWalkerCharge* EnemyChargeGA = AttackSpec ? Cast<UTerGA_SpearWalkerCharge>(AttackSpec->GetPrimaryInstance()) : nullptr;
	if (EnemyChargeGA && !BalanceRow.IsNull())
	{
		if (const FTerEnemyStatusTableRow* Values = BalanceRow.GetRow<FTerEnemyStatusTableRow>(TEXT("EnemyStatus")))
		{
			EnemyChargeGA->SetAttackDamage(Values->StrongDamage, Values->StrongPoiseDamage);
		}
	}
}

void ATerMeleeWalkerCharacter::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	if (IsValid(MontageData))
	{
		if (MontageData->WeakAttackMontageArr.Num() != 0)
		{
			WeakAttackMontageCount = MontageData->WeakAttackMontageArr.Num();
		}
		if (MontageData->StrongAttackMontageArr.Num() != 0)
		{
			StrongAttackMontageCount = MontageData->StrongAttackMontageArr.Num();
		}
	}

	AttackRandomStream.Initialize(FMath::Rand());
	RefillAttackBag(WeakAttackShuffleBag, WeakAttackMontageCount);
	RefillAttackBag(StrongAttackShuffleBag, StrongAttackMontageCount);
}

bool ATerMeleeWalkerCharacter::TryCalculateAttackStartDistance(float& OutDistance)
{
	OutDistance = 0.f;

	USkeletalMeshComponent* CharacterMesh = GetMesh();
	if (!IsValid(ReservedAttackMontage) || !IsValid(CharacterMesh)) return false;

	// 창끝 기준점이 설정된 공격은 실제 접촉 위치를 공격 시작 거리로 사용한다.
	for (const FAnimNotifyEvent& NotifyEvent : ReservedAttackMontage->Notifies)
	{
		const UAnimNotifyState_MotionWarping* WarpNotify = Cast<UAnimNotifyState_MotionWarping>(NotifyEvent.NotifyStateClass.Get());
		const URootMotionModifier_Warp* Modifier = IsValid(WarpNotify) ? Cast<URootMotionModifier_Warp>(WarpNotify->RootMotionModifier.Get()) : nullptr;
		if (!IsValid(Modifier) || Modifier->WarpTargetName != TEXT("AttackTarget") || Modifier->WarpPointAnimProvider != EWarpPointAnimProvider::Static) continue;

		const FTransform StartRootTransform = UMotionWarpingUtilities::ExtractRootTransformFromAnimation(ReservedAttackMontage, 0.f);
		const FTransform ContactTransform = Modifier->WarpPointAnimTransform.GetRelativeTransform(StartRootTransform);
		const FTransform WorldContactTransform = CharacterMesh->ConvertLocalRootMotionToWorld(ContactTransform);
		const float ForwardReach = FVector::DotProduct(WorldContactTransform.GetTranslation(), GetActorForwardVector());
		const float TargetRadius = IsValid(TargetPlayer) ? TargetPlayer->GetCapsuleComponent()->GetScaledCapsuleRadius() : 0.f;
		OutDistance = FMath::Max(0.f, ForwardReach + TargetRadius - AttackContactDepth);
		return true;
	}

	// 타격 구간의 중간 시점 찾기
	float MidTime = -1.f;

	for (const FAnimNotifyEvent& NotifyEvent : ReservedAttackMontage->Notifies)
	{
		if (!Cast<UAIAnimNotifyState_AttackTrace>(NotifyEvent.NotifyStateClass.Get())) continue;

		const float Start = NotifyEvent.GetTriggerTime();
		const float End = NotifyEvent.GetEndTriggerTime();

		MidTime = (Start + End) * 0.5f;
		break;
	}

	if (MidTime < 0.f) return false;

	MidTime = FMath::Clamp(MidTime, 0.f, ReservedAttackMontage->GetPlayLength());

	// 몽타주 시작부터 기준 시점까지 루트모션 추출
	const FAnimExtractContext ExtractContext(MidTime, true);
	const FTransform LocalRootMotion = ReservedAttackMontage->ExtractRootMotionFromTrackRange(0.f, MidTime, ExtractContext);

	// 캐릭터 전방 방향으로 이동하는 거리 계산
	const FTransform WorldRootMotion = CharacterMesh->ConvertLocalRootMotionToWorld(LocalRootMotion);
	const FVector ForwardDirection = GetActorForwardVector().GetSafeNormal2D();
	const float ForwardTravel = FMath::Max(0.f, FVector::DotProduct(WorldRootMotion.GetTranslation(), ForwardDirection));

	// 공격 시작 거리
	OutDistance = FMath::Max(0.f, ForwardTravel + WeaponLength + AttackDistanceAdjustment);
	return true;
}

bool ATerMeleeWalkerCharacter::SetAttackWarpTarget()
{
	if (!IsValid(ReservedAttackMontage) || !IsValid(TargetPlayer)) return false;

	float WarpEndTime = -1.f;
	const URootMotionModifier_Warp* AttackWarpModifier = nullptr;

	for (const FAnimNotifyEvent& NotifyEvent : ReservedAttackMontage->Notifies)
	{
		const UAnimNotifyState_MotionWarping* WarpNotify = Cast<UAnimNotifyState_MotionWarping>(NotifyEvent.NotifyStateClass.Get());
		if (!IsValid(WarpNotify)) continue;

		const URootMotionModifier_Warp* Modifier = Cast<URootMotionModifier_Warp>(WarpNotify->RootMotionModifier.Get());
		if (!IsValid(Modifier) || Modifier->WarpTargetName != TEXT("AttackTarget")) continue;

		WarpEndTime = NotifyEvent.GetEndTriggerTime();
		AttackWarpModifier = Modifier;
		break;
	}

	if (WarpEndTime <= 0.f) return false;

	if (AttackWarpModifier->WarpPointAnimProvider == EWarpPointAnimProvider::Static)
	{
		const FVector AttackDirection = (TargetPlayer->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
		const float TargetRadius = TargetPlayer->GetCapsuleComponent()->GetScaledCapsuleRadius();
		const FVector ContactTarget = TargetPlayer->GetActorLocation() - AttackDirection * FMath::Max(0.f, TargetRadius - AttackContactDepth);
		MotionWarpingComponent->AddOrUpdateWarpTargetFromLocationAndRotation(TEXT("AttackTarget"), ContactTarget, AttackDirection.Rotation());
		return true;
	}

	WarpEndTime = FMath::Min(WarpEndTime, ReservedAttackMontage->GetPlayLength());

	// 몽타주에서 원래 전진하는 거리 OriginalForwardTravel 구하기
	const FAnimExtractContext ExtractContext(WarpEndTime, true);
	const FTransform LocalRootMotion = ReservedAttackMontage->ExtractRootMotionFromTrackRange(0.f, WarpEndTime, ExtractContext);
	const FTransform WorldRootMotion = GetMesh()->ConvertLocalRootMotionToWorld(LocalRootMotion);
	const FVector ForwardDirection = GetActorForwardVector().GetSafeNormal2D();
	const float OriginalForwardTravel = FMath::Max(0.f, FVector::DotProduct(WorldRootMotion.GetTranslation(), ForwardDirection));

	// 플레이어와의 거리에 따라 전진 거리 조절
	const FVector ToPlayer = TargetPlayer->GetActorLocation() - GetActorLocation();
	const FVector AttackDirection = ToPlayer.GetSafeNormal2D();
	const float MinCenterDistance = GetCapsuleComponent()->GetScaledCapsuleRadius() + TargetPlayer->GetCapsuleComponent()->GetScaledCapsuleRadius() + AttackDistanceAdjustment;
	const float AllowedTravel = FMath::Max(0.f, ToPlayer.Size2D() - MinCenterDistance);
	const float AttackTravel = FMath::Min(OriginalForwardTravel, AllowedTravel);
	const FVector AttackEndLocation = GetActorLocation() + AttackDirection * AttackTravel;

	MotionWarpingComponent->AddOrUpdateWarpTargetFromLocationAndRotation(TEXT("AttackTarget"), AttackEndLocation, AttackDirection.Rotation());

	return true;
}

bool ATerMeleeWalkerCharacter::StartAttack()
{
	UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (!IsValid(AnimInstance) || !IsValid(ReservedAttackMontage)) return false;

	return AbilitySystemComponent->TryActivateAbilityByClass(UTerGA_MeleeWalkerAttack::StaticClass(), false);
}

bool ATerMeleeWalkerCharacter::StartCharge()
{
	UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (!IsValid(AnimInstance) || !IsValid(MontageData) || !IsValid(MontageData->ChargeMontage)) return false;
	ReservedAttackMontage = MontageData->ChargeMontage;

	return AbilitySystemComponent->TryActivateAbilityByClass(UTerGA_SpearWalkerCharge::StaticClass(), false);
}

bool ATerMeleeWalkerCharacter::IsStrongAttackActive() const
{
	const UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
	if (!IsValid(MontageData) || !IsValid(ReservedAttackMontage) || !IsValid(AnimInstance)) return false;

	return MontageData->StrongAttackMontageArr.Contains(ReservedAttackMontage) && AnimInstance->Montage_IsPlaying(ReservedAttackMontage);
}

bool ATerMeleeWalkerCharacter::SelectAttackMontage()
{
	if (!IsValid(MontageData) || MontageData->WeakAttackMontageArr.Num() == 0 || MontageData->StrongAttackMontageArr.Num() == 0) return false;

	if (WeakAttackRemaining > 0)
	{
		if (WeakAttackBagCursor >= WeakAttackMontageCount)
		{
			RefillAttackBag(WeakAttackShuffleBag, WeakAttackMontageCount);
			WeakAttackBagCursor = 0;
		}
		ReservedAttackMontage = MontageData->WeakAttackMontageArr[WeakAttackShuffleBag[WeakAttackBagCursor]];
		WeakAttackBagCursor++;
		WeakAttackRemaining--;
	}
	else
	{
		if (StrongAttackBagCursor >= StrongAttackMontageCount)
		{
			RefillAttackBag(StrongAttackShuffleBag, StrongAttackMontageCount);
			StrongAttackBagCursor = 0;
		}
		ReservedAttackMontage = MontageData->StrongAttackMontageArr[StrongAttackShuffleBag[StrongAttackBagCursor]];
		StrongAttackBagCursor++;
		WeakAttackRemaining = FMath::RandRange(3, 5);
	}

	return true;
}

void ATerMeleeWalkerCharacter::RefillAttackBag(TArray<int32>& AttackBag, int32 MontageCount)
{
	int32 LastAttackIndex = -1;
	if (AttackBag.Num() != 0) LastAttackIndex = AttackBag[MontageCount - 1];
	AttackBag.SetNum(MontageCount);

	for (int32 i = 0; i < MontageCount; i++)
	{
		AttackBag[i] = i;
	}

	Algo::RandomShuffle(AttackBag, AttackRandomStream);

	if (MontageCount > 1 && AttackBag[0] == LastAttackIndex)
	{
		const int32 SwapIndex = AttackRandomStream.RandRange(1, MontageCount - 1);
		AttackBag.Swap(0, SwapIndex);
	}
}

void ATerMeleeWalkerCharacter::HandleAttackComboLink()
{
	if (!IsValid(TargetPlayer) || CombatComponent->IsDead() || CombatComponent->IsReacting()
		|| bPlayerDead) return;

	// 플레이어와 거리 체크
	const float CurrentDistance = (GetActorLocation() - TargetPlayer->GetActorLocation()).Size2D();

	// 최대 연속 공격 수 처리
	if (CurrentAttackComboCount >= MaxAttackComboCount || CurrentDistance < MaintainDistanceToPlayer)
	{
		CurrentAttackComboCount = 0;
		return;
	}

	// 연속 공격 확률 처리
	float AttackComboProbability = FMath::Clamp(0.3 + 0.65 * Aggressiveness - 0.1 * CurrentAttackComboCount, 0, 0.95);
	if (FMath::FRand() >= AttackComboProbability) return;

	// GA 종료 처리
	FGameplayAbilitySpec* Spec = AbilitySystemComponent->FindAbilitySpecFromClass(UTerGA_MeleeWalkerAttack::StaticClass());
	UTerGA_MeleeWalkerAttack* AttackGA = Spec ? Cast<UTerGA_MeleeWalkerAttack>(Spec->GetPrimaryInstance()) : nullptr;
	if (!AttackGA || !AttackGA->EndComboAttack()) return;

	++CurrentAttackComboCount;

	// 연격 이벤트를 보내 StateTree의 Attack → Approach 전환을 요청한다.
	AIController->SendAIEvent(TerEnemyNativeGameplayTags::Enemy_NextAttackComboStart);
}
