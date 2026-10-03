#include "Player/Component/TerPlayerDebugComponent.h"

#include "Abilities/GameplayAbility.h"
#include "AbilitySystemComponent.h"
#include "Character/TerCharacter.h"
#include "DrawDebugHelpers.h"
#include "Player/Combat/Combo/TerComboComponent.h"
#include "Player/Component/TerCharacterMovementComponent.h"

UTerPlayerDebugComponent::UTerPlayerDebugComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UTerPlayerDebugComponent::TickComponent(float DeltaTime, ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

#if ENABLE_DRAW_DEBUG
	ATerCharacter* Character = Cast<ATerCharacter>(GetOwner());
	if (DebugMode == ETerPlayerDebugMode::Off || !Character || !Character->IsLocallyControlled())
	{
		return;
	}

	const UTerComboComponent* Combo = Character->GetComboComponent();
	const UTerCharacterMovementComponent* Movement = Character->GetTerCharacterMovement();
	FString Text;

	if (Combo)
	{
		Text += FString::Printf(TEXT("Action: %s\nCombo: %s [%d]\n"),
			*Combo->GetActionState().ToString(),
			*StaticEnum<ETerComboState>()->GetNameStringByValue(static_cast<int64>(Combo->GetComboState())),
			Combo->GetComboIndex());
	}
	if (Movement)
	{
		Text += FString::Printf(TEXT("Gait: %s  Speed: %.0f / %.0f\n"),
			*StaticEnum<ETerLocomotionGait>()->GetNameStringByValue(static_cast<int64>(Movement->GetLocomotionGait())),
			Movement->Velocity.Size2D(), Movement->MaxWalkSpeed);
	}

	if (DebugMode == ETerPlayerDebugMode::Full)
	{
		if (Combo)
		{
			Text += FString::Printf(TEXT("Windows: %s\nInputBuffer: %s\n"),
				*Combo->GetActionWindows().ToStringSimple(), *LexToString(Combo->IsInputBufferOpen()));
		}
		if (Movement)
		{
			const FTerLocomotionInputState InputState = Movement->GetLocomotionInputState();
			Text += FString::Printf(TEXT("Wants Sprint:%s Walk:%s Strafe:%s Aim:%s Crouch:%s\n"),
				*LexToString(InputState.bWantsToSprint), *LexToString(InputState.bWantsToWalk),
				*LexToString(InputState.bWantsToStrafe), *LexToString(InputState.bWantsToAim),
				*LexToString(InputState.bWantsToCrouch));
			Text += FString::Printf(TEXT("MoveInput: %s  Mode: %s\nOrientToMovement: %s  ControllerRotation: %s\n"),
				*LexToString(Movement->HasMovementInput()), *Movement->GetMovementName(),
				*LexToString(Movement->bOrientRotationToMovement),
				*LexToString(Movement->bUseControllerDesiredRotation));
		}
		if (const UAbilitySystemComponent* AbilitySystem = Character->GetAbilitySystemComponent())
		{
			FGameplayTagContainer OwnedTags;
			AbilitySystem->GetOwnedGameplayTags(OwnedTags);

			TArray<FString> ActiveAbilities;
			for (const FGameplayAbilitySpec& Spec : AbilitySystem->GetActivatableAbilities())
			{
				if (Spec.IsActive() && Spec.Ability)
				{
					ActiveAbilities.Add(Spec.Ability->GetClass()->GetName());
				}
			}
			Text += FString::Printf(TEXT("Tags: %s\nAbilities: %s\n"),
				*OwnedTags.ToStringSimple(), *FString::Join(ActiveAbilities, TEXT(", ")));
		}
	}

	DrawDebugString(GetWorld(), TextOffset, Text, Character, FColor::White, 0.0f, true);
#endif
}
