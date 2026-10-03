#include "Character/TerCharacter.h"

#include "AbilitySystem/TerAbilitySystemComponent.h"
#include "Camera/TerCameraComponent.h"
#include "Player/Component/TerCombatComponent.h"
#include "Player/Component/TerCharacterMovementComponent.h"
#include "Player/Combat/Combo/TerComboComponent.h"
#include "Player/Component/TerEquipmentManagerComponent.h"
#include "Player/Component/TerWeaponPresentationComponent.h"
#include "Player/TerPlayerState.h"

ATerCharacter::ATerCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UTerCharacterMovementComponent>(ACharacter::CharacterMovementComponentName))
{
	WeaponPresentationComponent = CreateDefaultSubobject<UTerWeaponPresentationComponent>(TEXT("PresentationComponent"));
	ComboComponent = CreateDefaultSubobject<UTerComboComponent>(TEXT("ComboComponent"));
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
