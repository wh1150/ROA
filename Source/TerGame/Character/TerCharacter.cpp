#include "Character/TerCharacter.h"

#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "EnhancedInputComponent.h"
#include "InputActionValue.h"
#include "Camera/TerCameraComponent.h"
#include "Camera/TerCameraMode_SugetAim.h"
#include "Combat/Component/TerPlayerCombatComponent.h"
#include "Combat/Component/TerPlayerDamageReceiverComponent.h"
#include "Combat/Component/TerPoiseComponent.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "Physics/TerPhysics.h"
#include "Sound/TerSoundCatalogComponent.h"
#include "Player/Component/TerLockOnComponent.h"
#include "Combat/Component/TerBulletReflectComponent.h"
#include "Player/Component/TerLookAtComponent.h"
#include "Player/Component/TerInteractionComponent.h"
#include "Player/Component/TerCharacterMovementComponent.h"
#include "Player/Combat/PlayerAttack/TerPlayerAttackComponent.h"
#include "Player/Combat/AttackArea/TerAttackAreaComponent.h"
#include "Player/Combat/TerPlayerCombatStateComponent.h"
#include "Player/Combat/Combo/TerChargeComboComponent.h"
#include "Player/Component/TerEquipmentActorComponent.h"
#include "Player/Component/TerEquipmentManagerComponent.h"
#include "Player/Component/TerWeaponPresentationComponent.h"
#include "VFX/TerPlayerAfterimageComponent.h"
#include "VFX/TerPlayerShieldVFXComponent.h"
#include "Player/TerPlayerState.h"
#include "Player/TerPlayerTags.h"
#include "Player/Abilities/TerGameplayAbility_Rest.h"
#include "AI/Perception/TerSightHeightPolicy.h"
#include "AISystem.h"
#include "CollisionQueryParams.h"
#include "Engine/World.h"
#include "Perception/AISense_Hearing.h"

float TerCharacterFacing::GetVisibleFacingYaw(const ACharacter* Character)
{
	if (!Character)
	{
		return 0.0f;
	}

	const float ActorYaw = FRotator::NormalizeAxis(Character->GetActorRotation().Yaw);
	const USkeletalMeshComponent* AnimationMesh = Character->GetMesh();
	if (!AnimationMesh || !AnimationMesh->IsRegistered() || AnimationMesh->GetNumBones() <= 0
		|| AnimationMesh->GetNumComponentSpaceTransforms() <= 0)
	{
		return ActorYaw;
	}

	const float RootWorldYaw = AnimationMesh->GetBoneTransform(0).Rotator().Yaw;
	const float MeshWorldYaw = AnimationMesh->GetComponentRotation().Yaw;
	return FRotator::NormalizeAxis(ActorYaw + FRotator::NormalizeAxis(RootWorldYaw - MeshWorldYaw));
}

ATerCharacter::ATerCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UTerCharacterMovementComponent>(ACharacter::CharacterMovementComponentName))
{
	GetCapsuleComponent()->SetCollisionProfileName(TEXT("Player"));
	WeaponPresentationComponent = CreateDefaultSubobject<UTerWeaponPresentationComponent>(TEXT("PresentationComponent"));
	AfterimageComponent = CreateDefaultSubobject<UTerPlayerAfterimageComponent>(TEXT("AfterimageComponent"));
	EquipmentActorComponent = CreateDefaultSubobject<UTerEquipmentActorComponent>(TEXT("EquipmentActorComponent"));
	ComboComponent = CreateDefaultSubobject<UTerChargeComboComponent>(TEXT("ComboComponent"));
	SoundCatalogComponent = CreateDefaultSubobject<UTerSoundCatalogComponent>(TEXT("SoundCatalogComponent"));

	AttackTraceComponent = CreateDefaultSubobject<UTerPlayerAttackComponent>(TEXT("AttackTraceComponent"));
	AttackAreaComponent = CreateDefaultSubobject<UTerAttackAreaComponent>(TEXT("AttackAreaComponent"));

	// Keep the legacy subobject FName so existing Blueprint component templates retain identity.
	LockOnComponent = CreateDefaultSubobject<UTerLockOnComponent>(TEXT("LockOnComponent"));
	LookAtComponent = CreateDefaultSubobject<UTerLookAtComponent>(TEXT("LookAtComponent"));
	DamageReceiverComponent = CreateDefaultSubobject<UTerPlayerDamageReceiverComponent>(TEXT("DamageReceiverComponent"));
	PoiseComponent = CreateDefaultSubobject<UTerPoiseComponent>(TEXT("PoiseComponent"));
	CombatComponent = CreateDefaultSubobject<UTerPlayerCombatComponent>(TEXT("CombatComponent"));
	PlayerCombatStateComponent = CreateDefaultSubobject<UTerPlayerCombatStateComponent>(TEXT("PlayerCombatStateComponent"));
	BulletReflectComponent = CreateDefaultSubobject<UTerBulletReflectComponent>(TEXT("BulletReflectComponent"));
	InteractionComponent = CreateDefaultSubobject<UTerInteractionComponent>(TEXT("InteractionComponent"));
	ShieldVFXComponent = CreateDefaultSubobject<UTerPlayerShieldVFXComponent>(TEXT("ShieldVFXComponent"));

	PingCameraModeClass = UTerCameraMode_SugetAim::StaticClass();

	// The camera computes its own world transform each frame; the attachment only keeps it with the pawn.
	CameraComponent = CreateDefaultSubobject<UTerCameraComponent>(TEXT("TerCameraComponent"));
	CameraComponent->SetupAttachment(GetRootComponent());
	CameraComponent->SetRelativeLocation(FVector(-300.0f, 0.0f, 75.0f));
}

UTerPlayerCombatComponent* ATerCharacter::GetPlayerCombatComponent() const
{
	return Cast<UTerPlayerCombatComponent>(CombatComponent);
}

UTerPlayerCombatStateComponent* ATerCharacter::GetPlayerCombatStateComponent() const
{
	return PlayerCombatStateComponent;
}

UAbilitySystemComponent* ATerCharacter::GetAbilitySystemComponent() const
{
	return GetTerAbilitySystemComponent();
}

bool ATerCharacter::ReceiveCombatHit(const FTerCombatHitRequest& Request)
{
	return DamageReceiverComponent && DamageReceiverComponent->ReceiveCombatHit(Request);
}

UTerPlayerAbilitySystemComponent* ATerCharacter::GetTerAbilitySystemComponent() const
{
	const ATerPlayerState* TerPlayerState = GetPlayerState<ATerPlayerState>();
	return TerPlayerState ? TerPlayerState->GetTerAbilitySystemComponent() : nullptr;
}

UTerCharacterMovementComponent* ATerCharacter::GetTerCharacterMovement() const
{
	return Cast<UTerCharacterMovementComponent>(GetCharacterMovement());
}

UTerComboComponent* ATerCharacter::GetComboComponent() const
{
	return UTerComboComponent::FindActiveCombo(this);
}

void ATerCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	UTerCharacterMovementComponent* Movement = GetTerCharacterMovement();
	if (!EnhancedInputComponent || !Movement || !MoveInputAction)
	{
		return;
	}

	EnhancedInputComponent->BindActionValue(MoveInputAction);
	EnhancedInputComponent->BindAction(MoveInputAction, ETriggerEvent::Triggered, this, &ThisClass::Input_Move);
	if (MoveWorldSpaceInputAction)
	{
		EnhancedInputComponent->BindActionValue(MoveWorldSpaceInputAction);
		EnhancedInputComponent->BindAction(MoveWorldSpaceInputAction, ETriggerEvent::Triggered, this, &ThisClass::Input_MoveWorldSpace);
	}
	if (SprintInputAction)
	{
		EnhancedInputComponent->BindActionValue(SprintInputAction);
		EnhancedInputComponent->BindAction(SprintInputAction, ETriggerEvent::Started, this, &ThisClass::Input_Dash);
		EnhancedInputComponent->BindAction(SprintInputAction, ETriggerEvent::Completed, this, &ThisClass::Input_Sprint);
		EnhancedInputComponent->BindAction(SprintInputAction, ETriggerEvent::Canceled, this, &ThisClass::Input_Sprint);
	}
	if (WalkInputAction)
	{
		EnhancedInputComponent->BindAction(WalkInputAction, ETriggerEvent::Triggered, this, &ThisClass::Input_Walk);
	}
	if (StrafeInputAction)
	{
		EnhancedInputComponent->BindAction(StrafeInputAction, ETriggerEvent::Triggered, this, &ThisClass::Input_Strafe);
	}
	if (AimInputAction)
	{
		EnhancedInputComponent->BindAction(AimInputAction, ETriggerEvent::Triggered, this, &ThisClass::Input_Aim);
	}

	Movement->InitializeLocomotion(EnhancedInputComponent, MoveInputAction, MoveWorldSpaceInputAction, SprintInputAction);
}

void ATerCharacter::FaceRotation(FRotator NewControlRotation, float DeltaTime)
{
	if (!GetTerCharacterMovement()->IsDashing())
	{
		Super::FaceRotation(NewControlRotation, DeltaTime);
	}
}

void ATerCharacter::OnMovementModeChanged(EMovementMode PrevMovementMode, uint8 PreviousCustomMode)
{
	Super::OnMovementModeChanged(PrevMovementMode, PreviousCustomMode);
	if (GetTerCharacterMovement()->IsFalling())
	{
		if (UTerPlayerAbilitySystemComponent* AbilitySystem = GetTerAbilitySystemComponent())
		{
			const FGameplayTagContainer GuardTags(TerPlayerTags::State_Action_Guard);
			AbilitySystem->CancelAbilities(&GuardTags);
		}
	}
	if (GetTerCharacterMovement()->IsMovingOnGround())
	{
		if (UTerPlayerAbilitySystemComponent* AbilitySystem = GetTerAbilitySystemComponent())
		{
			AbilitySystem->RequestActionEvaluation();
		}
	}
}

FVector2D ATerCharacter::GetRawMoveInput() const
{
	const UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(InputComponent);
	return EnhancedInputComponent && MoveInputAction
		? EnhancedInputComponent->GetBoundActionValue(MoveInputAction).Get<FVector2D>() : FVector2D::ZeroVector;
}

void ATerCharacter::Input_Move(const FInputActionValue& Value)
{
	if (!Value.Get<FVector2D>().IsNearlyZero() && UTerGameplayAbility_Rest::ConsumeExitInput(this))
	{
		return;
	}
	if (Value.Get<FVector2D>().IsNearlyZero() || GetTerCharacterMovement()->IsDashing() ||
		GetTerCharacterMovement()->ShouldBlockMovementInput() || IsGuardStunned() ||
		!GetComboComponent()->RequestMovement())
	{
		return;
	}
	if (UTerPlayerCombatComponent* Combat = GetPlayerCombatComponent())
	{
		Combat->HandlePerfectGuardMovementInput();
		// Moving after a guard reaction's CanMove cuts the rest of that montage.
		Combat->StopCanMoveReactionMontage();
		Combat->StopHitRecoveryMontage();
	}
	const FVector2D Input = GetTerCharacterMovement()->GetMovementInputScaleValue(Value.Get<FVector2D>());
	const FRotator YawRotation(0.0, GetTerCharacterMovement()->GetMovementReferenceYaw(), 0.0);
	AddMovementInput(FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y), Input.X);
	AddMovementInput(FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X), Input.Y);
}

void ATerCharacter::Input_MoveWorldSpace(const FInputActionValue& Value)
{
	if (!Value.Get<FVector2D>().IsNearlyZero() && UTerGameplayAbility_Rest::ConsumeExitInput(this))
	{
		return;
	}
	if (Value.Get<FVector2D>().IsNearlyZero() || GetTerCharacterMovement()->IsDashing() ||
		GetTerCharacterMovement()->ShouldBlockMovementInput() || IsGuardStunned() ||
		!GetComboComponent()->RequestMovement())
	{
		return;
	}
	if (UTerPlayerCombatComponent* Combat = GetPlayerCombatComponent())
	{
		Combat->HandlePerfectGuardMovementInput();
		Combat->StopCanMoveReactionMontage();
		Combat->StopHitRecoveryMontage();
	}
	const FVector2D Input = Value.Get<FVector2D>().GetSafeNormal();
	AddMovementInput(FVector::RightVector, Input.X);
	AddMovementInput(FVector::ForwardVector, Input.Y);
}

void ATerCharacter::Input_Dash()
{
	GetTerCharacterMovement()->SetSprintRequested(false);
	if (UTerPlayerAbilitySystemComponent* AbilitySystem = GetTerAbilitySystemComponent())
	{
		AbilitySystem->AbilityInputTagPressed(TerPlayerTags::Input_Dash);
	}
}

void ATerCharacter::Input_Sprint()
{
	GetTerCharacterMovement()->SetSprintRequested(false);
	if (UTerPlayerAbilitySystemComponent* AbilitySystem = GetTerAbilitySystemComponent())
	{
		AbilitySystem->AbilityInputTagReleased(TerPlayerTags::Input_Dash);
	}
}

void ATerCharacter::Input_Walk()
{
	GetTerCharacterMovement()->ToggleWalk();
}

void ATerCharacter::Input_Strafe()
{
	GetTerCharacterMovement()->ToggleStrafe();
}

void ATerCharacter::Input_Aim(const FInputActionValue& Value)
{
	GetTerCharacterMovement()->SetAimRequested(Value.Get<bool>());
}

bool ATerCharacter::IsGuardStunned() const
{
	const UTerPlayerAbilitySystemComponent* AbilitySystem = GetTerAbilitySystemComponent();
	return AbilitySystem && AbilitySystem->HasMatchingGameplayTag(TerCombatGameplayTags::State_GuardStun);
}

void ATerCharacter::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);

	InitializeAbilitySystem();
	if (HasActorBegunPlay())
	{
		InitializeCameraPolicy();
	}
}

void ATerCharacter::UnPossessed()
{
	UninitializeCameraPolicy();
	GetTerCharacterMovement()->InitializeLocomotion(nullptr, nullptr, nullptr, nullptr);

	// APawn::UnPossessed clears PlayerState, so release the ASC avatar first.
	UninitializeAbilitySystem();

	Super::UnPossessed();
}

void ATerCharacter::OnRep_PlayerState()
{
	Super::OnRep_PlayerState();

	InitializeAbilitySystem();
}

// 적 시야처리에 사용됨
void ATerCharacter::Landed(const FHitResult& Hit)
{
	const bool bLandedFromJump = JumpCurrentCount > 0;
	Super::Landed(Hit);

	if (bLandedFromJump)
	{
		static const FName JumpLandNoiseTag(TEXT("PlayerJumpLand"));
		UAISense_Hearing::ReportNoiseEvent(this, GetActorLocation(), 1.f, this, 0.f, JumpLandNoiseTag);
	}
}

UAISense_Sight::EVisibilityResult ATerCharacter::CanBeSeenFrom(const FCanBeSeenFromContext& Context, FVector& OutSeenLocation, int32& OutNumberOfLoSChecksPerformed, int32& OutNumberOfAsyncLosCheckRequested, float& OutSightStrength, int32* UserData, const FOnPendingVisibilityQueryProcessedDelegate* Delegate)
{
	OutNumberOfLoSChecksPerformed = 0;
	OutNumberOfAsyncLosCheckRequested = 0;
	OutSightStrength = 0.f;
	OutSeenLocation = GetActorLocation();

	// IsTargetWithinSightHeight 는 Walker에서 오버라이드함. 높이 차 있으면 NotVisible 처리.
	const ITerSightHeightPolicy* HeightPolicy = Cast<ITerSightHeightPolicy>(Context.IgnoreActor);
	if (HeightPolicy && !HeightPolicy->IsTargetWithinSightHeight(this))
	{
		return UAISense_Sight::EVisibilityResult::NotVisible;
	}

	UWorld* World = GetWorld();
	if (!World) return UAISense_Sight::EVisibilityResult::NotVisible;

	// 벽 너머 보지 않도록 처리.
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(TerSightVisibility), true, Context.IgnoreActor);
	FHitResult HitResult;
	const bool bBlockingHit = World->LineTraceSingleByChannel(HitResult, Context.ObserverLocation, OutSeenLocation, GET_AI_CONFIG_VAR(DefaultSightCollisionChannel), QueryParams);
	++OutNumberOfLoSChecksPerformed;

	const AActor* HitActor = HitResult.GetActor();
	if (bBlockingHit && (!HitActor || !HitActor->IsOwnedBy(this)))
	{
		return UAISense_Sight::EVisibilityResult::NotVisible;
	}

	OutSightStrength = 1.f;
	return UAISense_Sight::EVisibilityResult::Visible;
}

void ATerCharacter::BeginPlay()
{
	Super::BeginPlay();
	GetMesh()->SetCollisionResponseToChannel(TerObjectType::Enemy, ECR_Ignore);
	InitializeCameraPolicy();
	
	UTerCharacterMovementComponent* Movement = GetTerCharacterMovement();
	SprintNoiseListener = Movement->OnSprintStateChanged.AddUObject(this, &ThisClass::HandleSprintNoiseStateChanged);
	HandleSprintNoiseStateChanged(Movement->IsSprintStateActive());
}

void ATerCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetTerCharacterMovement()->OnSprintStateChanged.Remove(SprintNoiseListener);
	SprintNoiseListener.Reset();
	GetWorldTimerManager().ClearTimer(SprintNoiseTimerHandle);
	
	PlayerCombatStateComponent->bEndingPlay = true;
	PlayerCombatStateComponent->UninitializeFromAbilitySystem();
	UninitializeCameraPolicy();
	Super::EndPlay(EndPlayReason);
}

void ATerCharacter::InitializeAbilitySystem()
{
	ATerPlayerState* TerPlayerState = GetPlayerState<ATerPlayerState>();
	if (!TerPlayerState)
	{
		return;
	}

	if (UTerPlayerAbilitySystemComponent* AbilitySystemComponent = TerPlayerState->GetTerAbilitySystemComponent())
	{
		AbilitySystemComponent->InitAbilityActorInfo(TerPlayerState, this);
		PoiseComponent->InitializeWithAbilitySystem(AbilitySystemComponent);
		CombatComponent->InitializeWithAbilitySystem(AbilitySystemComponent);
		DamageReceiverComponent->InitializeWithAbilitySystem(AbilitySystemComponent);
		if (ShieldVFXComponent->SurfaceOverlayMaterial)
		{
			ShieldVFXComponent->InitializeWithAbilitySystem(AbilitySystemComponent);
		}
		PlayerCombatStateComponent->InitializeWithAbilitySystem(AbilitySystemComponent);
		TerPlayerState->GrantAbilitySets();
	}

	if (UTerEquipmentManagerComponent* EquipmentManager = TerPlayerState->GetEquipmentManagerComponent())
	{
		EquipmentManager->InitializeEquipmentForAvatar(this);
	}
}

void ATerCharacter::UninitializeAbilitySystem()
{
	PlayerCombatStateComponent->UninitializeFromAbilitySystem();
	EquipmentActorComponent->Uninitialize();
	UTerPlayerAbilitySystemComponent* AbilitySystemComponent = GetTerAbilitySystemComponent();
	ShieldVFXComponent->UninitializeFromAbilitySystem();
	DamageReceiverComponent->UninitializeFromAbilitySystem();
	CombatComponent->UninitializeFromAbilitySystem();
	PoiseComponent->UninitializeFromAbilitySystem();

	// Another pawn may already have become the avatar.
	if (!AbilitySystemComponent || AbilitySystemComponent->GetAvatarActor() != this)
	{
		return;
	}

	AbilitySystemComponent->ResetActionInput();
	AbilitySystemComponent->CancelAbilities();
	GetComboComponent()->ResetCombo();
	GetTerCharacterMovement()->ClearStateTags();
	AbilitySystemComponent->RemoveAllGameplayCues();

	if (AbilitySystemComponent->GetOwnerActor())
	{
		AbilitySystemComponent->SetAvatarActor(nullptr);
	}
	else
	{
		AbilitySystemComponent->ClearActorInfo();
	}
}

// 적 청각 처리에 사용: 질주하는 동안 SprintNoiseInterval 마다 소리를 낸다.
void ATerCharacter::HandleSprintNoiseStateChanged(bool bActive)
{
	FTimerManager& TimerManager = GetWorldTimerManager();
	if (!bActive)
	{
		TimerManager.ClearTimer(SprintNoiseTimerHandle);
		return;
	}
	ReportSprintNoise();
	TimerManager.SetTimer(SprintNoiseTimerHandle, this, &ThisClass::ReportSprintNoise, SprintNoiseInterval, true);
}

void ATerCharacter::ReportSprintNoise()
{
	static const FName SprintNoiseTag(TEXT("PlayerSprint"));
	UAISense_Hearing::ReportNoiseEvent(this, GetActorLocation(), 1.f, this, 0.f, SprintNoiseTag);
}