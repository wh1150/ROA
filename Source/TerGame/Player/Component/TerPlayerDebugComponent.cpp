#include "Player/Component/TerPlayerDebugComponent.h"

#include "Abilities/GameplayAbility.h"
#include "AbilitySystemComponent.h"
#include "Character/TerCharacter.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Player/Combat/AttackTrace/TerAttackTraceComponent.h"
#include "Player/Combat/Combo/TerComboComponent.h"
#include "Player/Combat/Combo/TerChargeComboComponent.h"
#include "Player/Component/TerCharacterMovementComponent.h"
#include "Player/TerPlayerActionStateMessage.h"
#include "Player/TerPlayerTags.h"

UTerPlayerDebugComponent::UTerPlayerDebugComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UTerPlayerDebugComponent::BeginPlay()
{
	Super::BeginPlay();

#if !UE_BUILD_SHIPPING
	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		ActionStateListener = UGameplayMessageSubsystem::Get(this).RegisterListener(
			TerPlayerTags::Message_Player_ActionStateChanged, this, &ThisClass::OnActionStateChanged);
	}
#endif
}

void UTerPlayerDebugComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ActionStateListener.Unregister();
	Super::EndPlay(EndPlayReason);
}

void UTerPlayerDebugComponent::RecordEvent(const FString& Event)
{
#if !UE_BUILD_SHIPPING
	const ATerCharacter* Character = Cast<ATerCharacter>(GetOwner());
	if (DebugMode == ETerPlayerDebugMode::Off || !Character || !Character->IsLocallyControlled() || !GetWorld())
	{
		return;
	}
	constexpr int32 MaxEvents = 20;
	if (RecentEvents.Num() == MaxEvents)
	{
		RecentEvents.RemoveAt(0);
	}
	RecentEvents.Add(FString::Printf(TEXT("[%.2f] %s"), GetWorld()->GetTimeSeconds(), *Event));
#endif
}

void UTerPlayerDebugComponent::RecordInput(FGameplayTag InputTag, const FString& Result)
{
#if !UE_BUILD_SHIPPING
	if (DebugMode != ETerPlayerDebugMode::Off)
	{
		LastInputTag = InputTag;
		LastInputResult = Result;
		RecordEvent(FString::Printf(TEXT("Input %s: %s"), *InputTag.ToString(), *Result));
	}
#endif
}

void UTerPlayerDebugComponent::OnActionStateChanged(FGameplayTag Channel, const FTerPlayerActionStateMessage& Message)
{
#if !UE_BUILD_SHIPPING
	if (Message.Character != GetOwner())
	{
		return;
	}
	FGameplayTagContainer Opened = Message.Windows;
	Opened.RemoveTags(Message.PreviousWindows);
	FGameplayTagContainer Closed = Message.PreviousWindows;
	Closed.RemoveTags(Message.Windows);
	if (!Opened.IsEmpty())
	{
		RecordEvent(FString::Printf(TEXT("Windows opened: %s"), *Opened.ToStringSimple()));
	}
	if (!Closed.IsEmpty())
	{
		RecordEvent(FString::Printf(TEXT("Windows closed: %s"), *Closed.ToStringSimple()));
	}
#endif
}

void UTerPlayerDebugComponent::TickComponent(float DeltaTime, ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

#if ENABLE_DRAW_DEBUG && !UE_BUILD_SHIPPING
	ATerCharacter* Character = Cast<ATerCharacter>(GetOwner());
	if (DebugMode == ETerPlayerDebugMode::Off || !Character || !Character->IsLocallyControlled())
	{
		return;
	}

	const UTerComboComponent* Combo = Character->GetComboComponent();
	const UTerCharacterMovementComponent* Movement = Character->GetTerCharacterMovement();
	const UTerAttackTraceComponent* Trace = Character->GetAttackTraceComponent();
	UAbilitySystemComponent* AbilitySystem = Character->GetAbilitySystemComponent();
	FString Text;
	if (DebugMode == ETerPlayerDebugMode::Charge)
	{
		const APlayerController* Controller = Cast<APlayerController>(Character->GetController());
		Text += FString::Printf(TEXT("Charge Debug\nMouse hold: LMB=%s  RMB=%s\n"),
			Controller && Controller->IsInputKeyDown(EKeys::LeftMouseButton) ? TEXT("Yes") : TEXT("No"),
			Controller && Controller->IsInputKeyDown(EKeys::RightMouseButton) ? TEXT("Yes") : TEXT("No"));

		bool bWeakHeld = false;
		bool bStrongHeld = false;
		if (AbilitySystem)
		{
			bool bFoundWeak = false;
			bool bFoundStrong = false;
			for (const FGameplayAbilitySpec& Spec : AbilitySystem->GetActivatableAbilities())
			{
				if (!Spec.Ability)
				{
					continue;
				}
				if (!bFoundWeak && Spec.GetDynamicSpecSourceTags().HasTagExact(TerPlayerTags::Input_Katana))
				{
					bWeakHeld = Spec.InputPressed;
					bFoundWeak = true;
				}
				if (!bFoundStrong && Spec.GetDynamicSpecSourceTags().HasTagExact(TerPlayerTags::Input_GreatSword))
				{
					bStrongHeld = Spec.InputPressed;
					bFoundStrong = true;
				}
			}
		}
		Text += FString::Printf(TEXT("Attack hold (GAS): Weak=%s  Strong=%s\n"),
			bWeakHeld ? TEXT("Yes") : TEXT("No"), bStrongHeld ? TEXT("Yes") : TEXT("No"));

		const UTerChargeComboComponent* ChargeCombo = Cast<UTerChargeComboComponent>(Combo);
		if (ChargeCombo)
		{
			TArray<FString> CachedInputs;
			for (const ETerAttackInput Input : ChargeCombo->GetCachedAttackInputs())
			{
				CachedInputs.Add(Input == ETerAttackInput::Weak ? TEXT("Weak") : TEXT("Strong"));
			}
			Text += FString::Printf(TEXT("Charge cache: [%s]\n"), *FString::Join(CachedInputs, TEXT(", ")));
			const FGameplayAbilitySpec* PendingSpec = AbilitySystem
				? AbilitySystem->FindAbilitySpecFromHandle(Combo->GetPendingAbility()) : nullptr;
			Text += FString::Printf(TEXT("Input buffer: %s  Transition: %s\nQueued: %s  Queued hold: %s\n"),
				Combo->IsInputBufferOpen() ? TEXT("Open") : TEXT("Closed"),
				Combo->GetActionWindows().HasTagExact(TerPlayerTags::Phase_Attack_Transition) ? TEXT("Open") : TEXT("Closed"),
				PendingSpec ? *GetNameSafe(PendingSpec->Ability.Get()) : TEXT("None"),
				PendingSpec && PendingSpec->InputPressed ? TEXT("Yes") : TEXT("No"));
			const FGameplayTag State = Combo->GetActionState();
			const TCHAR* ChargeState = State == TerPlayerTags::State_Action_ChargeInput ? TEXT("ChargeInput (minimum hold)")
				: State == TerPlayerTags::State_Action_Charge
					? (ChargeCombo->IsChargeComplete() ? TEXT("Charged (waiting for release)") : TEXT("Charging"))
					: TEXT("Idle");
			Text += FString::Printf(TEXT("Charge opportunity: %s\nCharge state: %s\nCharged attack: %s\n"),
				ChargeCombo->IsChargeAvailable() ? TEXT("Available") : TEXT("Unavailable"), ChargeState,
				ChargeCombo->IsCurrentAttackCharged() ? TEXT("Yes") : TEXT("No"));
		}
		else
		{
			Text += TEXT("Charge combo component: Missing\n");
		}
		DrawDebugString(GetWorld(), TextOffset, Text, Character, FColor::White, 0.0f, true);
		return;
	}

	if (Combo)
	{
		Text += FString::Printf(TEXT("Action: %s\nCombo: %s [%d]\n"),
			*Combo->GetActionState().ToString(),
			*StaticEnum<ETerComboState>()->GetNameStringByValue(static_cast<int64>(Combo->GetComboState())),
			Combo->GetComboIndex());
		const FGameplayAbilitySpec* PendingSpec = AbilitySystem
			? AbilitySystem->FindAbilitySpecFromHandle(Combo->GetPendingAbility()) : nullptr;
		Text += FString::Printf(TEXT("Buffer: %s  Pending: %s\n"),
			Combo->IsInputBufferOpen() ? TEXT("Open") : TEXT("Closed"),
			PendingSpec ? *GetNameSafe(PendingSpec->Ability.Get()) : TEXT("None"));
	}
	if (Movement)
	{
		Text += FString::Printf(TEXT("Gait: %s  Speed: %.0f / %.0f\n"),
			*StaticEnum<ETerLocomotionGait>()->GetNameStringByValue(static_cast<int64>(Movement->GetLocomotionGait())),
			Movement->Velocity.Size2D(), Movement->MaxWalkSpeed);
	}
	Text += FString::Printf(TEXT("Last input: %s | %s\n"),
		LastInputTag.IsValid() ? *LastInputTag.ToString() : TEXT("None"),
		LastInputResult.IsEmpty() ? TEXT("None") : *LastInputResult);
	if (Trace)
	{
		Text += FString::Printf(TEXT("Trace: %s  Attack hits: %d  Duplicate exclusions: %d\n%s\n"),
			Trace->IsTracing() ? TEXT("Active") : TEXT("Idle"), Trace->GetDebugHitCount(),
			Trace->GetDebugDuplicateHitCount(), *Trace->GetDebugTraceResult());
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
		if (AbilitySystem)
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
		Text += TEXT("Recent combat events:\n");
		for (const FString& Event : RecentEvents)
		{
			Text += Event + TEXT("\n");
		}
	}

	DrawDebugString(GetWorld(), TextOffset, Text, Character, FColor::White, 0.0f, true);
#endif
}
