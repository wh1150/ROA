#include "Character/TerCharacter.h"

#include "AbilitySystem/TerAbilitySystemComponent.h"
#include "EnhancedInputComponent.h"
#include "InputActionValue.h"
#include "Camera/TerCameraComponent.h"
#include "Player/Component/TerCombatComponent.h"
#include "Player/Component/TerCharacterMovementComponent.h"
#include "Player/Combat/AttackTrace/TerAttackTraceComponent.h"
#include "Player/Combat/Combo/TerComboComponent.h"
#include "Player/Component/TerEquipmentManagerComponent.h"
#include "Player/Component/TerWeaponPresentationComponent.h"
#include "Player/TerPlayerState.h"

ATerCharacter::ATerCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UTerCharacterMovementComponent>(ACharacter::CharacterMovementComponentName))
{
	WeaponPresentationComponent = CreateDefaultSubobject<UTerWeaponPresentationComponent>(TEXT("PresentationComponent"));
	ComboComponent = CreateDefaultSubobject<UTerComboComponent>(TEXT("ComboComponent"));
	AttackTraceComponent = CreateDefaultSubobject<UTerAttackTraceComponent>(TEXT("AttackTraceComponent"));
	CombatComponent = CreateDefaultSubobject<UTerCombatComponent>(TEXT("CombatComponent"));

	// The camera computes its own world transform each frame; the attachment only keeps it with the pawn.
	CameraComponent = CreateDefaultSubobject<UTerCameraComponent>(TEXT("TerCameraComponent"));
	CameraComponent->SetupAttachment(GetRootComponent());
	CameraComponent->SetRelativeLocation(FVector(-300.0f, 0.0f, 75.0f));
}

UAbilitySystemComponent* ATerCharacter::GetAbilitySystemComponent() const
{
	return GetTerAbilitySystemComponent();
}

UTerAbilitySystemComponent* ATerCharacter::GetTerAbilitySystemComponent() const
{
	const ATerPlayerState* TerPlayerState = GetPlayerState<ATerPlayerState>();
	return TerPlayerState ? TerPlayerState->GetTerAbilitySystemComponent() : nullptr;
}

UTerCharacterMovementComponent* ATerCharacter::GetTerCharacterMovement() const
{
	return Cast<UTerCharacterMovementComponent>(GetCharacterMovement());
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
		EnhancedInputComponent->BindAction(SprintInputAction, ETriggerEvent::Triggered, this, &ThisClass::Input_Sprint);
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

	Movement->InitializeLocomotion(EnhancedInputComponent, MoveInputAction, MoveWorldSpaceInputAction);
}

void ATerCharacter::Input_Move(const FInputActionValue& Value)
{
	if (Value.Get<FVector2D>().IsNearlyZero() || !ComboComponent->RequestMovement())
	{
		return;
	}
	const FVector2D Input = GetTerCharacterMovement()->GetMovementInputScaleValue(Value.Get<FVector2D>());
	const FRotator YawRotation(0.0, GetControlRotation().Yaw, 0.0);
	AddMovementInput(FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y), Input.X);
	AddMovementInput(FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X), Input.Y);
}

void ATerCharacter::Input_MoveWorldSpace(const FInputActionValue& Value)
{
	if (Value.Get<FVector2D>().IsNearlyZero() || !ComboComponent->RequestMovement())
	{
		return;
	}
	const FVector2D Input = Value.Get<FVector2D>().GetSafeNormal();
	AddMovementInput(FVector::RightVector, Input.X);
	AddMovementInput(FVector::ForwardVector, Input.Y);
}

void ATerCharacter::Input_Sprint(const FInputActionValue& Value)
{
	GetTerCharacterMovement()->SetSprintRequested(Value.Get<bool>());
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

void ATerCharacter::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);

	InitializeAbilitySystem();
}

void ATerCharacter::UnPossessed()
{
	// APawn::UnPossessed clears PlayerState, so release the ASC avatar first.
	UninitializeAbilitySystem();

	Super::UnPossessed();
}

void ATerCharacter::OnRep_PlayerState()
{
	Super::OnRep_PlayerState();

	InitializeAbilitySystem();
}

void ATerCharacter::InitializeAbilitySystem()
{
	ATerPlayerState* TerPlayerState = GetPlayerState<ATerPlayerState>();
	if (!TerPlayerState)
	{
		return;
	}

	if (UTerAbilitySystemComponent* AbilitySystemComponent = TerPlayerState->GetTerAbilitySystemComponent())
	{
		AbilitySystemComponent->InitAbilityActorInfo(TerPlayerState, this);
		TerPlayerState->GrantAbilitySets();
	}

	if (UTerEquipmentManagerComponent* EquipmentManager = TerPlayerState->GetEquipmentManagerComponent())
	{
		EquipmentManager->RefreshEquipmentPresentation();
	}
}

void ATerCharacter::UninitializeAbilitySystem()
{
	UTerAbilitySystemComponent* AbilitySystemComponent = GetTerAbilitySystemComponent();

	// Another pawn may already have become the avatar.
	if (!AbilitySystemComponent || AbilitySystemComponent->GetAvatarActor() != this)
	{
		return;
	}

	AbilitySystemComponent->CancelAbilities();
	ComboComponent->ResetCombo();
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
