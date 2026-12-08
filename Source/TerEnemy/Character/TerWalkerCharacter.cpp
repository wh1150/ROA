#include "TerWalkerCharacter.h"
#include "Controller/TerWalkerAIController.h"
#include "VFX/Hit/TerHitVFXComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "MotionWarpingComponent.h"
#include "Animation/AnimMontage.h"
#include "Common/TerEnemyNativeGameplayTags.h"
#include "Common/TerWalkerOptimization.h"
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
#include "Components/MeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "Physics/TerPhysics.h"
#include "Sound/TerSoundCatalogComponent.h"
#include "Components/StateTreeAIComponent.h"
#include "MontageData/TerCommonEnemyMontageData.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Combat/Damage/TerDamageTypes.h"
#include "Sound/TerSoundSubsystem.h"
#include "Squad/TerWalkerSquadSubsystem.h"
#include "Squad/Patrol/TerWalkerPatrolZone.h"
#include "Suget/Scan/TerScannableComponent.h"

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

	ScannableComponent = CreateDefaultSubobject<UTerScannableComponent>(TEXT("ScannableComponent"));
	ScannableComponent->SetMaxScanDistance(5000.0f);
	ScannableComponent->SetScannableInfo(NSLOCTEXT("TerEnemy", "WalkerScanName", "Walker"), FText::GetEmpty());
	ScannableComponent->SetMarkerColor(FLinearColor(1.0f, 0.08f, 0.05f));
	ScannableComponent->SetOutlineColor(ScannableComponent->GetMarkerColor());
	
	AbilitySystemComponent = CreateDefaultSubobject<UTerAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AttributeSet = CreateDefaultSubobject<UTerEnemyAttributeSet>(TEXT("Attributes"));
	DamageReceiverComponent = CreateDefaultSubobject<UTerMonsterDamageReceiverComponent>(TEXT("DamageReceiverComponent"));
	AttackHitVFX = CreateDefaultSubobject<UTerHitVFXComponent>(TEXT("AttackHitVFX"));
	CombatComponent = CreateDefaultSubobject<UTerEnemyCombatComponent>(TEXT("CombatComponent"));
	PoiseComponent = CreateDefaultSubobject<UTerAdaptivePoiseComponent>(TEXT("PoiseComponent"));
	SoundCatalogComponent = CreateDefaultSubobject<UTerSoundCatalogComponent>(TEXT("SoundCatalogComponent"));
	
	// 화면 밖에서는 몽타주(루트모션·몽타주 노티파이)만 갱신한다. 평시에는 거리·화면 크기에 따라 갱신 빈도를 낮춘다.
	GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickMontagesWhenNotRendered;
	GetMesh()->bEnableUpdateRateOptimizations = true;
}

UAbilitySystemComponent* ATerWalkerCharacter::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent;
}

float ATerWalkerCharacter::GetKillNuxReward() const
{
	return KillNuxReward;
}

bool ATerWalkerCharacter::ReceiveCombatHit(const FTerCombatHitRequest& Request)
{
	if (IsValid(AIController)) AIController->SetIdleMovementPaused(false);
	return DamageReceiverComponent && DamageReceiverComponent->ReceiveCombatHit(Request);
}

void ATerWalkerCharacter::BeginPlay()
{
	Super::BeginPlay();

	if (!DisplayName.IsEmpty())
	{
		ScannableComponent->SetScannableInfo(DisplayName, ScannableComponent->GetScannableInfo().Description);
	}

	DefaultAnimTickOption = GetMesh()->VisibilityBasedAnimTickOption;
	bDefaultUpdateRateOptimizations = GetMesh()->bEnableUpdateRateOptimizations;
	GetCapsuleComponent()->SetCollisionObjectType(TerObjectType::Enemy);
	GetCapsuleComponent()->SetCollisionProfileName(TEXT("Enemy"));
	
	TInlineComponentArray<UMeshComponent*> Meshes(this);
	for (UMeshComponent* MeshComponent : Meshes)
	{
		MeshComponent->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	}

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

	// 메시에 붙은 무기·칼집은 살아 있는 동안 충돌·오버랩이 필요 없다. 이동마다 오버랩 갱신 비용만 든다.
	// 사망 시 DropWeapon / 장갑 사망 연출이 떨어뜨릴 무기의 충돌을 다시 설정한다.
	const bool bOptimized = TerWalkerOptimization::IsEnabled();
	TInlineComponentArray<UStaticMeshComponent*> StaticMeshes(this);
	for (UStaticMeshComponent* StaticMesh : StaticMeshes)
	{
		if (!StaticMesh->IsAttachedTo(GetMesh())) continue;
		if (!bOptimized)
		{
			StaticMesh->SetCollisionResponseToChannel(TerObjectType::Enemy, ECR_Ignore);
			continue;
		}
		StaticMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		StaticMesh->SetGenerateOverlapEvents(false);
	}
	
	CombatComponent->SetFinishReactionWithoutMontage(true);
	CombatComponent->OnReactionRequested.AddUniqueDynamic(this, &ThisClass::HandleCombatReaction);
	CombatComponent->OnReactionFinished.AddUniqueDynamic(this, &ThisClass::HandleCombatReactionFinished);
	
	AIController = Cast<ATerWalkerAIController>(GetController());
	HitSoundDelegateHandle = DamageReceiverComponent->OnCombatResolved.AddUObject(this, &ThisClass::HandleHitSound);

	InitAbilitySystemComponent();
}

ATerWalkerPatrolZone* ATerWalkerCharacter::GetPatrolZone() const
{
	return PatrolZone.Get();
}

void ATerWalkerCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (ATerWalkerPatrolZone* Zone = PatrolZone.Get())
	{
		Zone->HandleMemberGone(this);
	}
	DamageReceiverComponent->UninitializeFromAbilitySystem();
	CombatComponent->OnReactionRequested.RemoveDynamic(this, &ThisClass::HandleCombatReaction);
	CombatComponent->OnReactionFinished.RemoveDynamic(this, &ThisClass::HandleCombatReactionFinished);
	CombatComponent->UninitializeFromAbilitySystem();
	PoiseComponent->UninitializeFromAbilitySystem();
	AbilitySystemComponent->CancelAllAbilities();
	bIsDodging = false;

	DamageReceiverComponent->OnCombatResolved.Remove(HitSoundDelegateHandle);
	HitSoundDelegateHandle.Reset();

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

// Walker 컨트롤러가 전투 중이 아닐 때 Tick을 꺼둬서 몸과 컨트롤러 회전 방향 안맞아서 시야 처리 정확히 안되는 문제에 대한 처리
void ATerWalkerCharacter::GetActorEyesViewPoint(FVector& OutLocation, FRotator& OutRotation) const
{
	const USkeletalMeshComponent* MeshComponent = GetMesh();
	OutLocation = MeshComponent && MeshComponent->DoesSocketExist(SightSocketName)
		? MeshComponent->GetSocketLocation(SightSocketName) : GetPawnViewLocation();
	// 부채꼴은 항상 몸 정면·수평(포커스로 위아래가 기울면 부채꼴도 기운다)
	OutRotation = FRotator(0.f, GetActorRotation().Yaw, 0.f);
}

bool ATerWalkerCharacter::OnSquadJoined(ATerCharacter* Player)
{
	if (AbilitySystemComponent && AbilitySystemComponent->HasMatchingGameplayTag(TerCombatGameplayTags::State_Appearing))
	{
		return false;
	}
	
	if (!IsValid(Player) || !IsValid(AIController)) return false;

	TargetPlayer = Player;
	return AIController->SetCombatTarget(Player);
}

// 외부 트리거 등에서 플레이어를 강제로 인식시킨다. 피격 인식과 같은 경로(JoinSquad)를 쓴다.
bool ATerWalkerCharacter::ForceDetectPlayer(ATerCharacter* Player)
{
	if (!IsValid(Player) || !IsValid(AIController) || !CombatComponent || CombatComponent->IsDead()) return false;
	if (AIController->TargetPlayer == Player) return true;

	// OnSquadJoined 는 실패해도 캐릭터 TargetPlayer 를 먼저 채우므로, 성공 시에만 설정되는 컨트롤러 타깃으로 판정한다.
	UTerWalkerSquadSubsystem::JoinSquad(this, Player);
	return AIController->TargetPlayer == Player;
}

// 플레이어 인식 시작/종료 때 컨트롤러가 부른다. 화면 밖 애니메이션 갱신 정책을 바꾼다.
void ATerWalkerCharacter::SetCombatAnimUpdate(const bool bInCombat)
{
	if (USkeletalMeshComponent* MeshComp = GetMesh())
	{
		MeshComp->bEnableUpdateRateOptimizations = bInCombat ? false : bDefaultUpdateRateOptimizations;
	}
}

bool ATerWalkerCharacter::StartTurn(const float TargetYaw)
{
	if (!IsValid(MotionWarpingComponent)) return false;
	UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	const UTerCommonEnemyMontageData* TurnData = GetTurnMontageData();
	if (!IsValid(AnimInstance) || !IsValid(TurnData)
		|| !IsValid(TurnData->TurnLeft90Montage) || !IsValid(TurnData->TurnRight90Montage)
		|| !IsValid(TurnData->TurnLeft180Montage) || !IsValid(TurnData->TurnRight180Montage)) return false;

	const float DeltaYaw = FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw, TargetYaw);

	UAnimMontage* TurnMontage = nullptr;
	if (DeltaYaw < -90.f)
	{
		TurnMontage = TurnData->TurnLeft180Montage;
	}
	else if (DeltaYaw < 0.f)
	{
		TurnMontage = TurnData->TurnLeft90Montage;
	}
	else if (DeltaYaw > 90.f)
	{
		TurnMontage = TurnData->TurnRight180Montage;
	}
	else if (DeltaYaw >= 0.f)
	{
		TurnMontage = TurnData->TurnRight90Montage;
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

bool ATerWalkerCharacter::CanDodge() const
{
	const UWorld* World = GetWorld();
	return World && World->GetTimeSeconds() >= NextAllowedDodgeTime;
}

bool ATerWalkerCharacter::StartDodge()
{
	if (!CanDodge()) return false;
	if (bIsDodging || !CombatComponent || CombatComponent->IsDead()
	|| !IsValid(TargetPlayer) || !IsValid(MotionWarpingComponent) || !IsValid(AIController)) return false;
	
	UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (!IsValid(AnimInstance) || !IsValid(CommonMontageData) || !IsValid(CommonMontageData->DodgeMontage)) return false;
	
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
	if (AnimInstance->Montage_Play(CommonMontageData->DodgeMontage) <= 0.f)
	{
		return false;
	}
	
	bIsDodging = true;
	
	FOnMontageEnded EndDelegate;
	EndDelegate.BindUObject(this, &ThisClass::OnDodgeMontageEnded);
	AnimInstance->Montage_SetEndDelegate(EndDelegate, CommonMontageData->DodgeMontage);

	NextAllowedDodgeTime = GetWorld()->GetTimeSeconds() + DodgeCoolTime;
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
		// 메시에 직접 붙은 무기만 뗀다. 무기 아래에 붙은 부품은 부모를 따라 함께 떨어진다.
		if (WeaponMesh->GetAttachParent() != GetMesh()) continue;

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

	// 스켈레탈 무기(미니건 등)는 ArmorDeathWeapon 태그와 물리 에셋이 있는 것만 떨어뜨린다. 장갑·머리 메시는 태그가 없어 제외된다.
	static const FName DeathWeaponTag(TEXT("ArmorDeathWeapon"));
	TInlineComponentArray<USkeletalMeshComponent*> SkeletalMeshes(this);
	for (USkeletalMeshComponent* WeaponMesh : SkeletalMeshes)
	{
		if (WeaponMesh == GetMesh() || WeaponMesh->GetAttachParent() != GetMesh()
			|| !WeaponMesh->ComponentHasTag(DeathWeaponTag) || !WeaponMesh->GetPhysicsAsset()) continue;

		WeaponMesh->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
		WeaponMesh->SetCollisionObjectType(ECC_PhysicsBody);
		WeaponMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
		WeaponMesh->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
		WeaponMesh->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
		WeaponMesh->SetCollisionResponseToChannel(TerObjectType::Obstacle, ECR_Block);
		WeaponMesh->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
		// 평소 충돌 없음으로 바디가 없을 수 있으니 물리 상태를 다시 만든 뒤 시뮬레이션한다.
		WeaponMesh->RecreatePhysicsState();
		WeaponMesh->SetSimulatePhysics(true);
		WeaponMesh->WakeAllRigidBodies();
	}
}

bool ATerWalkerCharacter::RequestDodge()
{
	if (!CanDodge() || bIsDodging || !IsValid(AIController) 
		|| !IsValid(AIController->StateTreeAIComponent)) 
	{
		return false;
	}

	AIController->SendAIEvent(TerEnemyNativeGameplayTags::Enemy_DodgeRequested);
	return true;
}

void ATerWalkerCharacter::SetPendingDrop(const FTerPendingDrop& Drop)
{
	if (!bDeathDropConsumed)
	{
		PendingDrop = Drop;
	}
}

FTerPendingDrop ATerWalkerCharacter::ConsumePendingDrop()
{
	if (bDeathDropConsumed)
	{
		return {};
	}

	bDeathDropConsumed = true;
	return MoveTemp(PendingDrop);
}

// 피격 시 호출됨
void ATerWalkerCharacter::HandleCombatReaction(FTerCombatReactionResult Result, FVector AttackDirection)
{
	bIsDodging = false;
	const ETerCombatReaction Reaction = Result.Reaction;
	if (Reaction == ETerCombatReaction::Death)
	{
		// 시체가 스캔에 잡히지 않게 한다.
		if (ScannableComponent) ScannableComponent->SetScanEnabled(false);
		PendingDrop.DeathTransform = GetActorTransform();
		USceneComponent* Anchor = DropAttachSocket.IsNone() ? nullptr : GetMesh();
		ReleaseDeathDrop(this, Anchor, DropAttachSocket);

		if (!IsActorBeingDestroyed() && IsValid(AIController))
		{
			AIController->HandleWalkerDeath();
		}
		return;
	}

	if (!IsValid(AIController))
	{
		return;
	}

	// ReceiveCombatHit 을 거치지 않은 반응도 잠든 메시(틱 꺼짐)에서 몽타주가 멈춰 보이지 않게 깨운다.
	if (TerWalkerOptimization::IsEnabled()) AIController->SetIdleMovementPaused(false);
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

void ATerWalkerCharacter::OnTurnMontageEnded(UAnimMontage* Montage, bool bInterrupted)
{
	bTurnMontageEnded = true;
	bTurnMontageInterrupted = bInterrupted;
}

void ATerWalkerCharacter::OnDodgeMontageEnded(UAnimMontage* Montage, bool bInterrupted)
{
	if (Montage != CommonMontageData->DodgeMontage.Get()) return;
	
	bIsDodging = false;
	
	if (CombatComponent && (CombatComponent->IsReacting() || CombatComponent->IsDead())) return;
	if (!IsValid(AIController)) return;
	
	const FGameplayTag EventTag = bInterrupted ? TerEnemyNativeGameplayTags::Enemy_DodgeFailed : TerEnemyNativeGameplayTags::Enemy_DodgeFinished;
	AIController->SendAIEvent(EventTag);
}

// 피격 시 호출되어 사운드 재생한다.
void ATerWalkerCharacter::HandleHitSound(const FTerGameplayEffectContext& EffectContext, const FTerCombatHitData& HitData, const FTerDamageResolution& Resolution)
{
	if (Resolution.bArmorOnly || Resolution.DefenseResult == ETerDamageDefenseResult::Dodged || HitData.GetAttackSource() != TerCombatGameplayTags::AttackSource_Player) return;

	const FHitResult* Hit = EffectContext.GetHitResult();
	if (!Hit) return;

	if (UTerSoundSubsystem* SoundSubsystem = UTerSoundSubsystem::Get(this))
	{
		SoundSubsystem->PlayAtLocation(TerEnemyNativeGameplayTags::Sound_Enemy_Walker_Hit, Hit->ImpactPoint, this);
	}
}
