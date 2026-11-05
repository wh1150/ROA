#include "TerWalkerCharacter.h"
#include "Controller/TerWalkerAIController.h"
#include "VFX/Hit/TerHitVFXComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "MotionWarpingComponent.h"
#include "Algo/RandomShuffle.h"
#include "Common/TerEnemyMontageData.h"
#include "Animation/AnimMontage.h"
#include "Common/TerEnemyNativeGameplayTags.h"
#include "AI/Combat/TerAIAnimNotifyState_AttackTrace.h"
#include "AnimNotifyState_MotionWarping.h"
#include "RootMotionModifier.h"
#include "Ability/TerGA_EnemyAttack.h"
#include "Ability/TerGA_EnemyCharge.h"
#include "Components/CapsuleComponent.h"
#include "AI/Combat/TerAIHurtboxComponent.h"
#include "AbilitySystem/TerAbilitySystemComponent.h"
#include "Data/TerEnemyAttributeSet.h"
#include "AI/Combat/TerAIAttackTraceComponent.h"
#include "Combat/Component/TerMonsterDamageReceiverComponent.h"
#include "Combat/Component/TerAdaptivePoiseComponent.h"
#include "Combat/TerCombatGameplayTags.h"
#include "AbilitySystem/TerAbilitySet.h"
#include "Combat/TerEnemyCombatComponent.h"
#include "Data/TerEnemyStatusTableRow.h"
#include "UI/Viewmodel/TerTargetInfoViewModel.h"
#include "Character/TerCharacter.h"
#include "Character/Movement/TerGroundingCharacterMovementComponent.h"
#include "Common/TerWeaponAirTrailComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Physics/TerPhysics.h"
#include "Sound/TerSoundCatalogComponent.h"

ATerWalkerCharacter::ATerWalkerCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UTerGroundingCharacterMovementComponent>(
		ACharacter::CharacterMovementComponentName))
{
	TargetRankTag = TerCombatGameplayTags::Character_Type_Enemy_Normal;
	PrimaryActorTick.bCanEverTick = false;
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	
	bUseControllerRotationYaw = false;
	GetCharacterMovement()->bOrientRotationToMovement = false;
	GetCharacterMovement()->RotationRate = FRotator(0.f, 270.f, 0.f);
	GetCharacterMovement()->bUseControllerDesiredRotation = false;
	GetCharacterMovement()->bAllowPhysicsRotationDuringAnimRootMotion = false;
	GetCharacterMovement()->MaxWalkSpeed = DefaultWalkSpeed;
	
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	GetCapsuleComponent()->SetCollisionResponseToChannel(TerObjectType::Player, ECR_Block);
	
	MotionWarpingComponent = CreateDefaultSubobject<UMotionWarpingComponent>(TEXT("MotionWarpingComponent"));
	Hurtbox = CreateDefaultSubobject<UAIHurtboxComponent>(TEXT("HurtBox"));
	Hurtbox->SetupAttachment(GetCapsuleComponent());
	
	AbilitySystemComponent = CreateDefaultSubobject<UTerAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AttributeSet = CreateDefaultSubobject<UTerEnemyAttributeSet>(TEXT("Attributes"));
	AttackTrace = CreateDefaultSubobject<UAIAttackTraceComponent>(TEXT("AIAttackTrace"));
	DamageReceiverComponent = CreateDefaultSubobject<UTerMonsterDamageReceiverComponent>(TEXT("DamageReceiverComponent"));
	CreateDefaultSubobject<UTerHitVFXComponent>(TEXT("ReceivedHitVFX"));
	UTerHitVFXComponent* AttackHitVFX = CreateDefaultSubobject<UTerHitVFXComponent>(TEXT("AttackHitVFX"));
	AttackHitVFX->Role = ETerHitVFXRole::Attack;
	CombatComponent = CreateDefaultSubobject<UTerEnemyCombatComponent>(TEXT("CombatComponent"));
	PoiseComponent = CreateDefaultSubobject<UTerAdaptivePoiseComponent>(TEXT("PoiseComponent"));
	WeaponAirTrail = CreateDefaultSubobject<UTerWeaponAirTrailComponent>(TEXT("WeaponAirTrail"));
	SoundCatalogComponent = CreateDefaultSubobject<UTerSoundCatalogComponent>(TEXT("SoundCatalogComponent"));
}

UAbilitySystemComponent* ATerWalkerCharacter::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent;
}

bool ATerWalkerCharacter::ReceiveCombatHit(const FTerCombatHitRequest& Request)
{
	return DamageReceiverComponent && DamageReceiverComponent->ReceiveCombatHit(Request);
}

void ATerWalkerCharacter::BeginPlay()
{
	Super::BeginPlay();

	// 구글 시트에서 가져온 값 세팅
	if (const FTerEnemyStatusTableRow* Balance = BalanceRow.IsNull() ? 
		nullptr : BalanceRow.GetRow<FTerEnemyStatusTableRow>(TEXT("EnemyStatus")))
	{
		const FTerEnemyStatusTableRow& Values = *Balance;
		InitialHealth = Values.MaxHealth;
		InitialPoise = Values.MaxPoise;
	}
	
	bPlayerDead = false;
	HomeLocation = GetActorLocation();
	HomeRotation = GetActorRotation();
	
	UCharacterMovementComponent* CM = GetCharacterMovement();
	CM->GetNavMovementProperties()->bUseAccelerationForPaths = true;
	CM->MaxDepenetrationWithPawn = 0.f;			// 겹칠 때 밀려나지 않도록 설정
	CM->MaxDepenetrationWithPawnAsProxy = 0.f;	// 겹칠 때 밀려나지 않도록 설정
	CM->SetAvoidanceEnabled(false);		// RVO 비활성화
	
	// Walker 간 메시 충돌 무시
	GetCapsuleComponent()->SetCollisionResponseToChannel(TerObjectType::Enemy, ECR_Block);
	GetMesh()->SetCollisionResponseToChannel(TerObjectType::Enemy, ECR_Ignore);

	TInlineComponentArray<UStaticMeshComponent*> StaticMeshes(this);
	for (UStaticMeshComponent* StaticMesh : StaticMeshes)
	{
		if (!StaticMesh->IsAttachedTo(GetMesh())) continue;
		StaticMesh->SetCollisionResponseToChannel(TerObjectType::Enemy, ECR_Ignore);
	}
	
	CombatComponent->SetFinishReactionWithoutMontage(true);
	CombatComponent->OnReactionRequested.AddUniqueDynamic(this, &ThisClass::HandleCombatReaction);
	CombatComponent->OnReactionFinished.AddUniqueDynamic(this, &ThisClass::HandleCombatReactionFinished);
	
	AIController = Cast<ATerWalkerAIController>(GetController());
	AttackTrace->SetTraceMesh(GetMesh());
	InitAbilitySystemComponent();
}

void ATerWalkerCharacter::PostInitializeComponents()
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

void ATerWalkerCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	AttackTrace->EndAttack();
	DamageReceiverComponent->UninitializeFromAbilitySystem();
	CombatComponent->OnReactionRequested.RemoveDynamic(this, &ThisClass::HandleCombatReaction);
	CombatComponent->OnReactionFinished.RemoveDynamic(this, &ThisClass::HandleCombatReactionFinished);
	CombatComponent->UninitializeFromAbilitySystem();
	PoiseComponent->UninitializeFromAbilitySystem();
	AbilitySystemComponent->CancelAllAbilities();
	EndDodgeInvulnerability(); // Dodge 무적 해제
	Super::EndPlay(EndPlayReason);
}

FVector ATerWalkerCharacter::GetDefaultLockOnPivotLocation() const
{
	if (!LockOnSocketName.IsNone() && GetMesh()->DoesSocketExist(LockOnSocketName))
	{
		return GetMesh()->GetSocketLocation(LockOnSocketName);
	}
	return GetCapsuleComponent()->GetComponentLocation()
		+ FVector::UpVector * GetCapsuleComponent()->GetScaledCapsuleHalfHeight() * LockOnHeightRatio;
}

bool ATerWalkerCharacter::TryGetLockOnLocation(FVector& OutLocation) const
{
	if (CombatComponent && CombatComponent->IsDead())
	{
		return false;
	}
	OutLocation = GetDefaultLockOnPivotLocation();
	return true;
}

UTerTargetInfoViewModel* ATerWalkerCharacter::CreateTargetInfoViewModel(UObject* Outer)
{
	return UTerTargetInfoViewModel::CreateFromActor(Outer, this, DisplayName, TargetInfoMeshes);
}

// Walker와 플레이어가 높이 차 있을 때 시야 처리를 위함.
bool ATerWalkerCharacter::IsTargetWithinSightHeight(const ACharacter* Target) const
{
	if (!IsValid(Target)) return false;
	return FMath::Abs(GetCharacterMovement()->GetActorFeetLocation().Z - Target->GetCharacterMovement()->GetActorFeetLocation().Z) < MaxPlayerDetectZOffset;
}

void ATerWalkerCharacter::OnSquadEngaged(ATerCharacter* Player)
{
	if (!IsValid(Player) || !IsValid(AIController)) return;

	MaintainDistanceToPlayer = GetCapsuleComponent()->GetScaledCapsuleRadius() + 
		Player->GetCapsuleComponent()->GetScaledCapsuleRadius() + AttackDistanceAdjustment;
	
	TargetPlayer = Player;
	AIController->SetCombatTarget(Player);
}

bool ATerWalkerCharacter::TryCalculateAttackStartDistance(float& OutDistance)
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

bool ATerWalkerCharacter::SetAttackWarpTarget()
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

bool ATerWalkerCharacter::StartDraw()
{
	if (bDrawn)
	{
		if (!IsValid(AIController)) return false;
		AIController->SendAIEvent(TerEnemyNativeGameplayTags::Enemy_DrawFinished);
		return true;
	}

	UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (!IsValid(AnimInstance) || !IsValid(MontageData) || !IsValid(MontageData->DrawMontage)) return false;
	
	if (AnimInstance->Montage_Play(MontageData->DrawMontage.Get()) <= 0.f) return false;
	
	FOnMontageBlendedInEnded BlendedInDelegate;
	BlendedInDelegate.BindUObject(this, &ATerWalkerCharacter::OnDrawMontageBlendedIn);
	AnimInstance->Montage_SetBlendedInDelegate(BlendedInDelegate, MontageData->DrawMontage.Get());
	
	FOnMontageEnded EndDelegate;
	EndDelegate.BindUObject(this, &ATerWalkerCharacter::OnDrawMontageEnded);
	AnimInstance->Montage_SetEndDelegate(EndDelegate, MontageData->DrawMontage.Get());
	
	return true;
}

bool ATerWalkerCharacter::StartAttack()
{
	UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (!IsValid(AnimInstance) || !IsValid(ReservedAttackMontage)) return false;

	return AbilitySystemComponent->TryActivateAbilityByClass(UTerGA_EnemyAttack::StaticClass(), false);
}

bool ATerWalkerCharacter::StartTurn(const float TargetYaw)
{
	if (!IsValid(MotionWarpingComponent)) return false;
	UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (!IsValid(AnimInstance) || !IsValid(MontageData) 
		|| !IsValid(MontageData->TurnLeft90Montage) || !IsValid(MontageData->TurnRight90Montage)
		|| !IsValid(MontageData->TurnLeft180Montage) || !IsValid(MontageData->TurnRight180Montage)) return false;
	
	const double DeltaYaw = FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw, TargetYaw);
	
	UAnimMontage* TurnMontage = nullptr;
	if (DeltaYaw < -90.f)
	{
		TurnMontage = MontageData->TurnLeft180Montage;
	}
	else if (DeltaYaw < 0.f)
	{
		TurnMontage = MontageData->TurnLeft90Montage;
	}
	else if (DeltaYaw > 90.f)
	{
		TurnMontage = MontageData->TurnRight180Montage;
	}
	else if (DeltaYaw >= 0.f)
	{
		TurnMontage = MontageData->TurnRight90Montage;
	}
	
	const FRotator TargetRotation(0.0, TargetYaw, 0.0);

	MotionWarpingComponent->AddOrUpdateWarpTargetFromLocationAndRotation(TEXT("TurnTarget"), GetActorLocation(), TargetRotation);

	if (AnimInstance->Montage_Play(TurnMontage) <= 0.f) return false;
	bTurnMontageEnded = false;
	bTurnMontageInterrupted = false;
	
	FOnMontageEnded EndDelegate;
	EndDelegate.BindUObject(this, &ThisClass::OnTurnMontageEnded);
	AnimInstance->Montage_SetEndDelegate(EndDelegate, TurnMontage);

	return true;
}

bool ATerWalkerCharacter::StartDodge()
{
	if (DodgeInvulnerabilityHandle.IsValid() || !CombatComponent || CombatComponent->IsDead()
	|| !IsValid(TargetPlayer) || !IsValid(MotionWarpingComponent) || !IsValid(AIController)) return false;
	
	UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (!IsValid(AnimInstance) || !IsValid(MontageData) || !IsValid(MontageData->DodgeMontage)) return false;
	
	// 피격 반응 중 회피하는 경우 취소처리
	if (CombatComponent->IsReacting()) CombatComponent->FinishReaction();
	CombatComponent->EndKnockback();
	AIController->CancelCombatMovement();
	
	// 회피 워핑이 시작되기 전에 남아 있는 넉백과 루트모션 무시 상태를 정리한다.
	CombatComponent->EndKnockback();
	AIController->CancelCombatMovement();
	
	GetCharacterMovement()->bUseControllerDesiredRotation = false;
	
	// 이동 목적지: 플레이어 -> Walker 방향에서 좌우 랜덤 회전
	const FVector AwayFromPlayerDirection = (GetActorLocation() - TargetPlayer->GetActorLocation()).GetSafeNormal2D();
	const FVector DodgeDirection = AwayFromPlayerDirection.RotateAngleAxis(FMath::FRandRange(-90.f, 90.f), FVector::UpVector);
	const FVector DodgeTargetLocation = GetActorLocation() + DodgeDirection * DodgeDistance;

	// 바라보는 방향: 회피 목적지에서 플레이어를 향하는 방향
	const FVector ToPlayer = TargetPlayer->GetActorLocation() - DodgeTargetLocation;
	const FRotator TargetRotation(0.0, ToPlayer.Rotation().Yaw, 0.0);

	MotionWarpingComponent->AddOrUpdateWarpTargetFromLocationAndRotation(TEXT("DodgeTarget"), DodgeTargetLocation, TargetRotation);
	DodgeInvulnerabilityHandle = CombatComponent->AddStateWindow(TerCombatGameplayTags::State_DodgeInvulnerable); // 무적 설정
	if (!DodgeInvulnerabilityHandle.IsValid()) return false;
	if (AnimInstance->Montage_Play(MontageData->DodgeMontage) <= 0.f)
	{
		EndDodgeInvulnerability();
		return false;
	}
	
	FOnMontageEnded EndDelegate;
	EndDelegate.BindUObject(this, &ThisClass::OnDodgeMontageEnded);
	AnimInstance->Montage_SetEndDelegate(EndDelegate, MontageData->DodgeMontage);
	
	return true;
}

bool ATerWalkerCharacter::StartSheathe()
{
	UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (!IsValid(AnimInstance) || !IsValid(MontageData) || !IsValid(MontageData->SheatheMontage)) return false;
	
	AIController->CancelCombatMovement();
	GetCharacterMovement()->bOrientRotationToMovement = false;
	GetCharacterMovement()->bUseControllerDesiredRotation = false;
	
	if (AnimInstance->Montage_Play(MontageData->SheatheMontage) <= 0.f) return false;
	
	FOnMontageBlendedInEnded BlendedInDelegate;
	BlendedInDelegate.BindUObject(this, &ATerWalkerCharacter::OnSheatheMontageBlendedIn);
	AnimInstance->Montage_SetBlendedInDelegate(BlendedInDelegate, MontageData->SheatheMontage.Get());
	
	FOnMontageEnded EndDelegate;
	EndDelegate.BindUObject(this, &ThisClass::OnSheatheMontageEnded);
	AnimInstance->Montage_SetEndDelegate(EndDelegate, MontageData->SheatheMontage);
	
	return true;
}

bool ATerWalkerCharacter::StartCharge()
{
	UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (!IsValid(AnimInstance) || !IsValid(MontageData) || !IsValid(MontageData->ChargeMontage)) return false;
	ReservedAttackMontage = MontageData->ChargeMontage;
	
	return AbilitySystemComponent->TryActivateAbilityByClass(UTerGA_EnemyCharge::StaticClass(), false);
}

bool ATerWalkerCharacter::IsStrongAttackActive() const
{
	const UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
	if (!IsValid(MontageData) || !IsValid(ReservedAttackMontage) || !IsValid(AnimInstance)) return false;

	return MontageData->StrongAttackMontageArr.Contains(ReservedAttackMontage) && AnimInstance->Montage_IsPlaying(ReservedAttackMontage);
}

bool ATerWalkerCharacter::UpdateTurnToYaw(float DeltaTime)
{
	const float YawError = FMath::Abs(FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw, HomeRotation.Yaw));
	const bool bRotationFinished = YawError <= 1.f;
	if (!bRotationFinished)
	{
		const FRotator CurrentRotation = GetActorRotation();
		const FRotator TargetRotation = FMath::RInterpConstantTo(CurrentRotation, HomeRotation, DeltaTime, 90.f);
		const FRotator NewRotation(0.f, TargetRotation.Yaw, 0.f);
		SetActorRotation(NewRotation);
	}

	return bRotationFinished;
}

void ATerWalkerCharacter::DropWeapon()
{
	if (!CombatComponent->IsDead()) return;

	SetActorEnableCollision(true);
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Hurtbox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	
	// 사망 시 무기를 놓아 떨어뜨리게 함
	TInlineComponentArray<UStaticMeshComponent*> StaticMeshes(this);
	for (UStaticMeshComponent* WeaponMesh : StaticMeshes)
	{
		if (!WeaponMesh->IsAttachedTo(GetMesh())) continue;

		WeaponMesh->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
		WeaponMesh->SetCollisionObjectType(ECC_PhysicsBody);
		WeaponMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
		WeaponMesh->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
		WeaponMesh->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
		WeaponMesh->SetCollisionResponseToChannel(TerObjectType::Obstacle, ECR_Block);
		WeaponMesh->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
		WeaponMesh->SetSimulatePhysics(true);
		WeaponMesh->WakeAllRigidBodies();
	}
}

void ATerWalkerCharacter::EnableDeathRagdoll()
{
	if (!CombatComponent->IsDead()) return;
	
	USkeletalMeshComponent* CharacterMesh = GetMesh();
	CharacterMesh->SetCollisionProfileName(TEXT("Ragdoll"));
	CharacterMesh->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
	CharacterMesh->SetCollisionResponseToChannel(TerObjectType::Player, ECR_Ignore);
	CharacterMesh->SetCollisionResponseToChannel(TerObjectType::Enemy, ECR_Ignore);
	CharacterMesh->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Ignore);
	
	CharacterMesh->SetSimulatePhysics(true);
	CharacterMesh->WakeAllRigidBodies();
}

bool ATerWalkerCharacter::SelectAttackMontage()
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

void ATerWalkerCharacter::RefillAttackBag(TArray<int32>& AttackBag, int32 MontageCount)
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

void ATerWalkerCharacter::HandleAttackComboLink()
{
	if (!IsValid(TargetPlayer) || CombatComponent->IsDead() || CombatComponent->IsReacting() || bPlayerDead) return;
	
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
	FGameplayAbilitySpec* Spec = AbilitySystemComponent->FindAbilitySpecFromClass(UTerGA_EnemyAttack::StaticClass());
	UTerGA_EnemyAttack* AttackGA = Spec ? Cast<UTerGA_EnemyAttack>(Spec->GetPrimaryInstance()) : nullptr;
	if (!AttackGA || !AttackGA->EndComboAttack()) return;
	
	++CurrentAttackComboCount;

	// 연격 이벤트를 보내 StateTree의 Attack → Approach 전환을 요청한다.
	AIController->SendAIEvent(TerEnemyNativeGameplayTags::Enemy_NextAttackComboStart);
}

void ATerWalkerCharacter::HandleCombatReaction(FTerCombatReactionResult Result, FVector AttackDirection)
{
	EndDodgeInvulnerability(); // Dodge 무적 해제
	if (!IsValid(AIController)) return;
	
	const ETerCombatReaction Reaction = Result.Reaction;
	if (Reaction == ETerCombatReaction::Death)
	{
		AIController->HandleWalkerDeath();
		return;
	}

	AIController->CancelCombatMovement();
	AIController->SendAIEvent(TerEnemyNativeGameplayTags::Enemy_HitReactStarted);
}

void ATerWalkerCharacter::HandleCombatReactionFinished(FTerCombatReactionResult Result)
{
	if (!IsValid(AIController)) return;
	AIController->SendAIEvent(TerEnemyNativeGameplayTags::Enemy_HitReactFinished);
}

void ATerWalkerCharacter::InitAbilitySystemComponent()
{
	AbilitySystemComponent->InitAbilityActorInfo(this, this);
	if (TargetRankTag.IsValid())
	{
		AbilitySystemComponent->SetLooseGameplayTagCount(TargetRankTag, 1);
	}
	PoiseComponent->InitializeWithAbilitySystem(AbilitySystemComponent);
	CombatComponent->InitializeWithAbilitySystem(AbilitySystemComponent);
	DamageReceiverComponent->InitializeWithAbilitySystem(AbilitySystemComponent);

	AbilitySystemComponent->SetNumericAttributeBase(UTerEnemyAttributeSet::GetMaxHealthAttribute(), FMath::Max(1.0f, InitialHealth));
	AbilitySystemComponent->SetNumericAttributeBase(UTerEnemyAttributeSet::GetHealthAttribute(), AttributeSet->GetMaxHealth());
	AbilitySystemComponent->SetNumericAttributeBase(UTerEnemyAttributeSet::GetMaxPoiseAttribute(), FMath::Max(1.0f, InitialPoise));
	AbilitySystemComponent->SetNumericAttributeBase(UTerEnemyAttributeSet::GetPoiseAttribute(), AttributeSet->GetMaxPoise());
	
	// UTerGA_EnemyAttack 에 구글시트에서 가져온 공격력 값 세팅
	FGameplayAbilitySpecHandle AttackHandle = AbilitySystemComponent->
		GiveAbility(FGameplayAbilitySpec(UTerGA_EnemyAttack::StaticClass(), 1, INDEX_NONE, this));
	FGameplayAbilitySpec* AttackSpec = AbilitySystemComponent->FindAbilitySpecFromHandle(AttackHandle);
	UTerGA_EnemyAttack* EnemyAttackGA = AttackSpec ? Cast<UTerGA_EnemyAttack>(AttackSpec->GetPrimaryInstance()) : nullptr;
	if (EnemyAttackGA && !BalanceRow.IsNull())
	{
		if (const FTerEnemyStatusTableRow* Values = BalanceRow.GetRow<FTerEnemyStatusTableRow>(TEXT("EnemyStatus")))
		{
			EnemyAttackGA->SetAttackDamage(Values->WeakDamage, Values->WeakPoiseDamage, Values->StrongDamage, Values->StrongPoiseDamage);
		}
	}
	
	// UTerGA_EnemyCharge 에 공격력 세팅
	AttackHandle = AbilitySystemComponent->GiveAbility(FGameplayAbilitySpec(UTerGA_EnemyCharge::StaticClass(), 1, INDEX_NONE, this));
	AttackSpec = AbilitySystemComponent->FindAbilitySpecFromHandle(AttackHandle);
	UTerGA_EnemyCharge* EnemyChargeGA = AttackSpec ? Cast<UTerGA_EnemyCharge>(AttackSpec->GetPrimaryInstance()) : nullptr;
	if (EnemyChargeGA && !BalanceRow.IsNull())
	{
		if (const FTerEnemyStatusTableRow* Values = BalanceRow.GetRow<FTerEnemyStatusTableRow>(TEXT("EnemyStatus")))
		{
			EnemyChargeGA->SetAttackDamage(Values->StrongDamage, Values->StrongPoiseDamage);
		}
	}
}

void ATerWalkerCharacter::OnDrawMontageBlendedIn(UAnimMontage* Montage)
{
	if (Montage != MontageData->DrawMontage.Get()) return;
	bCombatPose = true;
}

void ATerWalkerCharacter::OnDrawMontageEnded(UAnimMontage* Montage, bool bInterrupted)
{
	if (Montage != MontageData->DrawMontage.Get()) return;
	
	if (!bInterrupted) bDrawn = true;
	
	if (!IsValid(AIController)) return;
	const FGameplayTag EventTag = bInterrupted ? TerEnemyNativeGameplayTags::Enemy_DrawFailed : TerEnemyNativeGameplayTags::Enemy_DrawFinished;
	AIController->SendAIEvent(EventTag);
}

void ATerWalkerCharacter::OnTurnMontageEnded(UAnimMontage* Montage, bool bInterrupted)
{
	bTurnMontageEnded = true;
	bTurnMontageInterrupted = bInterrupted;
}

void ATerWalkerCharacter::OnDodgeMontageEnded(UAnimMontage* Montage, bool bInterrupted)
{
	if (Montage != MontageData->DodgeMontage.Get()) return;
	
	EndDodgeInvulnerability(); // Dodge 종료 시 무적 해제
	
	if (CombatComponent && (CombatComponent->IsReacting() || CombatComponent->IsDead())) return;
	if (!IsValid(AIController)) return;
	
	const FGameplayTag EventTag = bInterrupted ? TerEnemyNativeGameplayTags::Enemy_DodgeFailed : TerEnemyNativeGameplayTags::Enemy_DodgeFinished;
	AIController->SendAIEvent(EventTag);
}

void ATerWalkerCharacter::OnSheatheMontageBlendedIn(UAnimMontage* Montage)
{
	if (Montage != MontageData->SheatheMontage.Get()) return;
	bCombatPose = false;
}

void ATerWalkerCharacter::OnSheatheMontageEnded(UAnimMontage* Montage, bool bInterrupted)
{
	if (Montage != MontageData->SheatheMontage.Get()) return;
	if (!bInterrupted) bDrawn = false;
	if (!IsValid(AIController)) return;
	
	const FGameplayTag EventTag = bInterrupted ? TerEnemyNativeGameplayTags::Enemy_SheatheFailed : TerEnemyNativeGameplayTags::Enemy_SheatheFinished;
	AIController->SendAIEvent(EventTag);
}

// Dodge 무적 해제
void ATerWalkerCharacter::EndDodgeInvulnerability()
{
	if (CombatComponent && DodgeInvulnerabilityHandle.IsValid())
	{
		CombatComponent->RemoveStateWindow(DodgeInvulnerabilityHandle);
	}

	DodgeInvulnerabilityHandle.Invalidate();
}
