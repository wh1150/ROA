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
#include "MontageData/TerMeleeEnemyMontageData.h"
#include "Common/TerEnemyNativeGameplayTags.h"
#include "Common/TerWalkerOptimization.h"
#include "Common/TerWeaponAirTrailComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Data/TerEnemyStatusTableRow.h"
#include "MotionWarpingComponent.h"
#include "RootMotionModifier.h"
#include "Squad/MeleeSquad/TerMeleeSquadSubsystem.h"
#include "GameFramework/CharacterMovementComponent.h"

ATerMeleeWalkerCharacter::ATerMeleeWalkerCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	AttackTrace = CreateDefaultSubobject<UAIAttackTraceComponent>(TEXT("AIAttackTrace"));
	WeaponAirTrail = CreateDefaultSubobject<UTerWeaponAirTrailComponent>(TEXT("WeaponAirTrail"));
}

void ATerMeleeWalkerCharacter::BeginPlay()
{
	Super::BeginPlay();

	// 손 소켓에 붙은 스태틱 메시를 칼로 본다. 검집 소켓이나 칼이 없는 Walker(창 Walker 등)는 전환하지 않는다.
	USkeletalMeshComponent* CharacterMesh = GetMesh();
	if (!IsValid(CharacterMesh) || !CharacterMesh->DoesSocketExist(SwordSheathSocketName)) return;

	TInlineComponentArray<UStaticMeshComponent*> StaticMeshes(this);
	for (UStaticMeshComponent* StaticMesh : StaticMeshes)
	{
		if (StaticMesh->GetAttachParent() != CharacterMesh || StaticMesh->GetAttachSocketName() != SwordHandSocketName) continue;
		SwordMesh = StaticMesh;
		break;
	}
	SyncSwordAttachment();
}

// 근접 Walker는 총구 소켓이 없고, 공격 판정은 AttackTrace가 공격 동안 매 프레임 포즈 갱신으로 바꿔 처리한다.
// 화면에 보이는 루트모션 몽타주는 URO가 켜져 있어도 매 프레임 갱신되므로, 전투 중에도 URO를 끄지 않는다.
void ATerMeleeWalkerCharacter::SetCombatAnimUpdate(const bool bInCombat)
{
	Super::SetCombatAnimUpdate(bInCombat && !TerWalkerOptimization::IsEnabled());
}

void ATerMeleeWalkerCharacter::AttachSwordToHand(bool bToHand)
{
	USkeletalMeshComponent* CharacterMesh = GetMesh();
	// 사망 시 떨어뜨린 칼(부모가 메시가 아님)은 다시 붙이지 않는다.
	if (!IsValid(SwordMesh) || !IsValid(CharacterMesh) || SwordMesh->GetAttachParent() != CharacterMesh) return;

	const FName TargetSocket = bToHand ? SwordHandSocketName : SwordSheathSocketName;
	if (SwordMesh->GetAttachSocketName() == TargetSocket) return;

	// 칼 메시는 두 소켓 모두에 오프셋 0으로 붙는다. 납도 애니의 weapon_r1 은 칼이 검집 소켓과 겹치도록 구워져 있어 전환 시 튀지 않는다.
	SwordMesh->AttachToComponent(CharacterMesh, FAttachmentTransformRules::KeepRelativeTransform, TargetSocket);
}

void ATerMeleeWalkerCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	AttackTrace->EndAttack();
	Super::EndPlay(EndPlayReason);
}

bool ATerMeleeWalkerCharacter::OnSquadJoined(ATerCharacter* Player)
{
	if (!IsValid(Player) || !IsValid(AIController)) return false;

	MaintainDistanceToPlayer = GetCapsuleComponent()->GetScaledCapsuleRadius() + Player->GetCapsuleComponent()->GetScaledCapsuleRadius() + AttackDistanceAdjustment;
	return Super::OnSquadJoined(Player);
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

// 돌진은 발견 지점을 벗어나도 끝까지 마친 뒤 복귀한다.
bool ATerMeleeWalkerCharacter::ShouldDeferEngageLeash() const
{
	const FGameplayAbilitySpec* ChargeSpec = AbilitySystemComponent ? AbilitySystemComponent->FindAbilitySpecFromClass(UTerGA_SpearWalkerCharge::StaticClass()) : nullptr;
	return ChargeSpec && ChargeSpec->IsActive();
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
	UTerMeleeSquadSubsystem* SquadSubsystem = GetMeleeSquadSubsystem();
	if (!IsValid(SquadSubsystem)) return false;
	
	if (!IsValid(AnimInstance) || !IsValid(ReservedAttackMontage))
	{
		SquadSubsystem->ReleaseAttackToken(this);
		return false;
	}
	
	if (!SquadSubsystem->HasAttackToken(this)) return false;

	// 실패 시 공격권 반납. 공격 시작에 실패했으므로 공격 완료 시각 갱신은 안한다.
	if (!AbilitySystemComponent->TryActivateAbilityByClass(UTerGA_MeleeWalkerAttack::StaticClass(), false))
	{
		SquadSubsystem->ReleaseAttackToken(this);
		return false;
	}
	return true;
}

bool ATerMeleeWalkerCharacter::StartDraw()
{
	if (bDrawn)
	{
		if (!IsValid(AIController)) return false;
		AIController->SendAIEvent(TerEnemyNativeGameplayTags::Enemy_DrawFinished);
		return true;
	}

	UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (!IsValid(AnimInstance) || !IsValid(MontageData) || !IsValid(MontageData->DrawMontage)) return false;
	
	// 이미 재생 중인 Draw 몽타주는 다시 재생하지 않는다. 재시작하면 이전 재생이 중단 처리되어 DrawFailed 가 오고,
	// Draw 상태가 다시 진입해 몽타주를 또 재시작하는 무한 반복이 생긴다. 기존 재생의 종료 콜백이 DrawFinished 를 보낸다.
	if (AnimInstance->Montage_IsActive(MontageData->DrawMontage)) return true;
	
	if (AnimInstance->Montage_Play(MontageData->DrawMontage.Get()) <= 0.f) return false;
	
	FOnMontageBlendedInEnded BlendedInDelegate;
	BlendedInDelegate.BindUObject(this, &ATerMeleeWalkerCharacter::OnDrawMontageBlendedIn);
	AnimInstance->Montage_SetBlendedInDelegate(BlendedInDelegate, MontageData->DrawMontage.Get());
	
	FOnMontageBlendingOutStarted BlendingOutDelegate;
	BlendingOutDelegate.BindUObject(this, &ATerMeleeWalkerCharacter::OnDrawMontageBlendingOut);
	AnimInstance->Montage_SetBlendingOutDelegate(BlendingOutDelegate, MontageData->DrawMontage.Get());

	FOnMontageEnded EndDelegate;
	EndDelegate.BindUObject(this, &ATerMeleeWalkerCharacter::OnDrawMontageEnded);
	AnimInstance->Montage_SetEndDelegate(EndDelegate, MontageData->DrawMontage.Get());
	
	return true;
}

bool ATerMeleeWalkerCharacter::IsDrawMontageRunning() const
{
	if (!IsValid(MontageData) || !IsValid(MontageData->DrawMontage)) return false;

	const UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	// 발도 종료 직전의 블렌드 아웃도 피격 자세 선택에 포함한다.
	return IsValid(AnimInstance) && AnimInstance->GetInstanceForMontage(MontageData->DrawMontage.Get()) != nullptr;
}

bool ATerMeleeWalkerCharacter::IsWeaponSheathed() const
{
	return !bDrawn && IsValid(MontageData) && IsValid(MontageData->DrawMontage);
}

bool ATerMeleeWalkerCharacter::StartSheathe()
{
	UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (!IsValid(AnimInstance) || !IsValid(MontageData) || !IsValid(MontageData->SheatheMontage)) return false;
	
	AIController->CancelCombatMovement();
	GetCharacterMovement()->bOrientRotationToMovement = false;
	GetCharacterMovement()->bUseControllerDesiredRotation = false;
	
	// Draw 와 같은 이유로 이미 재생 중인 Sheathe 몽타주는 다시 재생하지 않는다(SheatheFailed 무한 반복 방지).
	if (AnimInstance->Montage_IsActive(MontageData->SheatheMontage)) return true;
	
	if (AnimInstance->Montage_Play(MontageData->SheatheMontage) <= 0.f) return false;
	
	FOnMontageBlendedInEnded BlendedInDelegate;
	BlendedInDelegate.BindUObject(this, &ATerMeleeWalkerCharacter::OnSheatheMontageBlendedIn);
	AnimInstance->Montage_SetBlendedInDelegate(BlendedInDelegate, MontageData->SheatheMontage.Get());
	
	FOnMontageEnded EndDelegate;
	EndDelegate.BindUObject(this, &ThisClass::OnSheatheMontageEnded);
	AnimInstance->Montage_SetEndDelegate(EndDelegate, MontageData->SheatheMontage);
	
	return true;
}

// 회피 몽타주는 칼을 뽑은 자세 하나뿐이므로, 칼을 아직 뽑지 않은 Walker 는 회피하지 않는다.
bool ATerMeleeWalkerCharacter::CanDodge() const
{
	return !IsWeaponSheathed() && Super::CanDodge();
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

UTerMeleeSquadSubsystem* ATerMeleeWalkerCharacter::GetMeleeSquadSubsystem()
{
	UTerMeleeSquadSubsystem* SquadSubsystem = CachedMeleeSquadSubsystem.Get();
	if (IsValid(SquadSubsystem)) return SquadSubsystem;
	SquadSubsystem = GetWorld()->GetSubsystem<UTerMeleeSquadSubsystem>();
	CachedMeleeSquadSubsystem = SquadSubsystem;
	return SquadSubsystem;
}

void ATerMeleeWalkerCharacter::HandleAttackComboLink()
{
	if (!IsValid(TargetPlayer) || CombatComponent->IsDead() || CombatComponent->IsReacting()
		|| bPlayerDead) return;
	
	const float CurrentDistance = (GetActorLocation() - TargetPlayer->GetActorLocation()).Size2D();
	const float AttackComboProbability = FMath::Clamp(0.3 + 0.65 * Aggressiveness - 0.1 * CurrentAttackComboCount, 0, 0.95);
	
	// 연속 공격 확률, 최대 연속 공격 수, 플레이어와 거리 체크
	if (FMath::FRand() >= AttackComboProbability || CurrentAttackComboCount >= MaxAttackComboCount 
		|| CurrentDistance < MaintainDistanceToPlayer)
	{
		CurrentAttackComboCount = 0;
		return;
	}

	// GA 종료 처리
	FGameplayAbilitySpec* Spec = AbilitySystemComponent->FindAbilitySpecFromClass(UTerGA_MeleeWalkerAttack::StaticClass());
	UTerGA_MeleeWalkerAttack* AttackGA = Spec ? Cast<UTerGA_MeleeWalkerAttack>(Spec->GetPrimaryInstance()) : nullptr;
	if (!AttackGA || !AttackGA->EndComboAttack()) return;

	++CurrentAttackComboCount;

	// 연격 이벤트를 보내 StateTree의 Attack → Approach 전환을 요청한다.
	AIController->SendAIEvent(TerEnemyNativeGameplayTags::Enemy_NextAttackComboStart);
}

void ATerMeleeWalkerCharacter::OnDrawMontageBlendedIn(UAnimMontage* Montage)
{
	if (Montage != MontageData->DrawMontage.Get()) return;
	bCombatPose = true;
}

// AM_SwordEnemy_Draw 의 1500 프레임(원본 1920fps, 약 0.78초)을 지나면 칼이 손에 들어온 것으로 본다.
static constexpr float DrawCompletePosition = 1500.f / 1920.f;

// 중단 시점의 재생 위치로 칼을 뽑았는지 판단한다. 종료 콜백은 재생 인스턴스가 사라진 뒤라 위치를 읽을 수 없다.
void ATerMeleeWalkerCharacter::OnDrawMontageBlendingOut(UAnimMontage* Montage, bool bInterrupted)
{
	if (!bInterrupted || !IsValid(MontageData) || Montage != MontageData->DrawMontage.Get()) return;

	const UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	const FAnimMontageInstance* Instance = AnimInstance ? AnimInstance->GetInstanceForMontage(Montage) : nullptr;
	if (Instance && Instance->GetPosition() >= DrawCompletePosition) bDrawn = true;
}

void ATerMeleeWalkerCharacter::OnDrawMontageEnded(UAnimMontage* Montage, bool bInterrupted)
{
	if (Montage != MontageData->DrawMontage.Get()) return;
	
	// 같은 몽타주가 다시 재생되어 끊긴 이전 재생의 종료 이벤트는 무시한다.
	const UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (bInterrupted && AnimInstance && AnimInstance->Montage_IsActive(Montage)) return;

	if (!bInterrupted) bDrawn = true;
	SyncSwordAttachment();

	if (!IsValid(AIController)) return;
	// 중단됐어도 칼을 뽑은 지점을 지났으면(bDrawn) 완료로 처리한다.
	const FGameplayTag EventTag = bDrawn ? TerEnemyNativeGameplayTags::Enemy_DrawFinished : TerEnemyNativeGameplayTags::Enemy_DrawFailed;
	AIController->SendAIEvent(EventTag);
}

void ATerMeleeWalkerCharacter::OnSheatheMontageBlendedIn(UAnimMontage* Montage)
{
	if (Montage != MontageData->SheatheMontage.Get()) return;
	bCombatPose = false;
}

void ATerMeleeWalkerCharacter::OnSheatheMontageEnded(UAnimMontage* Montage, bool bInterrupted)
{
	if (Montage != MontageData->SheatheMontage.Get()) return;
	
	// 같은 몽타주가 다시 재생되어 끊긴 이전 재생의 종료 이벤트는 무시한다.
	const UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (bInterrupted && AnimInstance && AnimInstance->Montage_IsActive(Montage)) return;
	if (!bInterrupted) bDrawn = false;
	SyncSwordAttachment();
	if (!IsValid(AIController)) return;
	
	const FGameplayTag EventTag = bInterrupted ? TerEnemyNativeGameplayTags::Enemy_SheatheFailed : TerEnemyNativeGameplayTags::Enemy_SheatheFinished;
	AIController->SendAIEvent(EventTag);
}
