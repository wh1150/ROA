#include "TerWalkerCharacter.h"
#include "Controller/TerWalkerAIController.h"
#include "VFX/Hit/TerHitVFXComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "MotionWarpingComponent.h"
#include "Common/TerEnemyMontageData.h"
#include "Animation/AnimMontage.h"
#include "Common/TerEnemyNativeGameplayTags.h"
#include "Components/CapsuleComponent.h"
#include "AI/Combat/TerAIHurtboxComponent.h"
#include "AbilitySystem/TerAbilitySystemComponent.h"
#include "Data/TerEnemyAttributeSet.h"
#include "Combat/Component/TerMonsterDamageReceiverComponent.h"
#include "Combat/Component/TerAdaptivePoiseComponent.h"
#include "Combat/TerCombatGameplayTags.h"
#include "AbilitySystem/TerAbilitySet.h"
#include "Combat/TerEnemyCombatComponent.h"
#include "Data/TerEnemyStatusTableRow.h"
#include "UI/Viewmodel/TerTargetInfoViewModel.h"
#include "Character/TerCharacter.h"
#include "Character/Movement/TerGroundingCharacterMovementComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Physics/TerPhysics.h"
#include "Sound/TerSoundCatalogComponent.h"
#include "Components/StateTreeAIComponent.h"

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
	DamageReceiverComponent = CreateDefaultSubobject<UTerMonsterDamageReceiverComponent>(TEXT("DamageReceiverComponent"));
	AttackHitVFX = CreateDefaultSubobject<UTerHitVFXComponent>(TEXT("AttackHitVFX"));
	CombatComponent = CreateDefaultSubobject<UTerEnemyCombatComponent>(TEXT("CombatComponent"));
	PoiseComponent = CreateDefaultSubobject<UTerAdaptivePoiseComponent>(TEXT("PoiseComponent"));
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
	InitAbilitySystemComponent();
}

void ATerWalkerCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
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

	TargetPlayer = Player;
	AIController->SetCombatTarget(Player);
}

bool ATerWalkerCharacter::IsWeaponSheathed() const
{
	return !bDrawn && IsValid(MontageData) && IsValid(MontageData->DrawMontage);
}

// 회피 몽타주는 칼을 뽑은 자세 하나뿐이므로, 칼을 아직 뽑지 않은 Walker 는 회피하지 않는다.
bool ATerWalkerCharacter::CanDodge() const
{
	return !IsWeaponSheathed();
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
	
	// 이미 재생 중인 Draw 몽타주는 다시 재생하지 않는다. 재시작하면 이전 재생이 중단 처리되어 DrawFailed 가 오고,
	// Draw 상태가 다시 진입해 몽타주를 또 재시작하는 무한 반복이 생긴다. 기존 재생의 종료 콜백이 DrawFinished 를 보낸다.
	if (AnimInstance->Montage_IsActive(MontageData->DrawMontage)) return true;
	
	if (AnimInstance->Montage_Play(MontageData->DrawMontage.Get()) <= 0.f) return false;
	
	FOnMontageBlendedInEnded BlendedInDelegate;
	BlendedInDelegate.BindUObject(this, &ATerWalkerCharacter::OnDrawMontageBlendedIn);
	AnimInstance->Montage_SetBlendedInDelegate(BlendedInDelegate, MontageData->DrawMontage.Get());
	
	FOnMontageBlendingOutStarted BlendingOutDelegate;
	BlendingOutDelegate.BindUObject(this, &ATerWalkerCharacter::OnDrawMontageBlendingOut);
	AnimInstance->Montage_SetBlendingOutDelegate(BlendingOutDelegate, MontageData->DrawMontage.Get());

	FOnMontageEnded EndDelegate;
	EndDelegate.BindUObject(this, &ATerWalkerCharacter::OnDrawMontageEnded);
	AnimInstance->Montage_SetEndDelegate(EndDelegate, MontageData->DrawMontage.Get());
	
	return true;
}

bool ATerWalkerCharacter::StartTurn(const float TargetYaw)
{
	if (!IsValid(MotionWarpingComponent)) return false;
	UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (!IsValid(AnimInstance) || !IsValid(MontageData) 
		|| !IsValid(MontageData->TurnLeft90Montage) || !IsValid(MontageData->TurnRight90Montage)
		|| !IsValid(MontageData->TurnLeft180Montage) || !IsValid(MontageData->TurnRight180Montage)) return false;
	
	const float DeltaYaw = FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw, TargetYaw);
	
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
	if (!CanDodge()) return false;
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
	
	// Draw 와 같은 이유로 이미 재생 중인 Sheathe 몽타주는 다시 재생하지 않는다(SheatheFailed 무한 반복 방지).
	if (AnimInstance->Montage_IsActive(MontageData->SheatheMontage)) return true;
	
	if (AnimInstance->Montage_Play(MontageData->SheatheMontage) <= 0.f) return false;
	
	FOnMontageBlendedInEnded BlendedInDelegate;
	BlendedInDelegate.BindUObject(this, &ATerWalkerCharacter::OnSheatheMontageBlendedIn);
	AnimInstance->Montage_SetBlendedInDelegate(BlendedInDelegate, MontageData->SheatheMontage.Get());
	
	FOnMontageEnded EndDelegate;
	EndDelegate.BindUObject(this, &ThisClass::OnSheatheMontageEnded);
	AnimInstance->Montage_SetEndDelegate(EndDelegate, MontageData->SheatheMontage);
	
	return true;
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

bool ATerWalkerCharacter::RequestDodge()
{
	if (!CanDodge() || DodgeInvulnerabilityHandle.IsValid() || !IsValid(AIController) 
		|| !IsValid(AIController->StateTreeAIComponent)) 
	{
		return false;
	}

	AIController->SendAIEvent(TerEnemyNativeGameplayTags::Enemy_DodgeRequested);
	return true;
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
	if (ShouldEnterHitReactState(Result)) AIController->SendAIEvent(TerEnemyNativeGameplayTags::Enemy_HitReactStarted);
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
	
}

void ATerWalkerCharacter::OnDrawMontageBlendedIn(UAnimMontage* Montage)
{
	if (Montage != MontageData->DrawMontage.Get()) return;
	bCombatPose = true;
}

// AM_SwordEnemy_Draw 의 1500 프레임(원본 1920fps, 약 0.78초)을 지나면 칼이 손에 들어온 것으로 본다.
static constexpr float DrawCompletePosition = 1500.f / 1920.f;

// 중단 시점의 재생 위치로 칼을 뽑았는지 판단한다. 종료 콜백은 재생 인스턴스가 사라진 뒤라 위치를 읽을 수 없다.
void ATerWalkerCharacter::OnDrawMontageBlendingOut(UAnimMontage* Montage, bool bInterrupted)
{
	if (!bInterrupted || !IsValid(MontageData) || Montage != MontageData->DrawMontage.Get()) return;

	const UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	const FAnimMontageInstance* Instance = AnimInstance ? AnimInstance->GetInstanceForMontage(Montage) : nullptr;
	if (Instance && Instance->GetPosition() >= DrawCompletePosition) bDrawn = true;
}

void ATerWalkerCharacter::OnDrawMontageEnded(UAnimMontage* Montage, bool bInterrupted)
{
	if (Montage != MontageData->DrawMontage.Get()) return;
	
	// 같은 몽타주가 다시 재생되어 끊긴 이전 재생의 종료 이벤트는 무시한다.
	const UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (bInterrupted && AnimInstance && AnimInstance->Montage_IsActive(Montage)) return;

	if (!bInterrupted) bDrawn = true;
	
	if (!IsValid(AIController)) return;
	// 중단됐어도 칼을 뽑은 지점을 지났으면(bDrawn) 완료로 처리한다.
	const FGameplayTag EventTag = bDrawn ? TerEnemyNativeGameplayTags::Enemy_DrawFinished : TerEnemyNativeGameplayTags::Enemy_DrawFailed;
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
	
	// 같은 몽타주가 다시 재생되어 끊긴 이전 재생의 종료 이벤트는 무시한다.
	const UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (bInterrupted && AnimInstance && AnimInstance->Montage_IsActive(Montage)) return;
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

bool ATerWalkerCharacter::IsAttackActive() const
{
	return false;
}

void ATerWalkerCharacter::CancelCombatAbilities()
{
}
