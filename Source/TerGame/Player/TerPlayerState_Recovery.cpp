#include "Player/TerPlayerState.h"

#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "AbilitySystem/TerPlayerAttributeSet.h"
#include "Combat/Component/TerPlayerCombatComponent.h"
#include "GameFramework/Pawn.h"
#include "GameModes/TerPhaseParticipantComponent.h"
#include "GameplayEffect.h"
#include "Items/Fragment/TerItemFragment_Rechargeable.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemInstance.h"
#include "Player/Component/TerEquipmentManagerComponent.h"
#include "Player/Component/TerInventoryManagerComponent.h"
#include "TerLogChannels.h"

bool ATerPlayerState::SettleAbilitySystem()
{
	if (!HasAuthority() || !AbilitySystemComponent || !PlayerAttributes)
	{
		UE_LOG(LogTer, Warning, TEXT("Player ASC settlement requires authority, an ASC, and player attributes."));
		return false;
	}

	APawn* Avatar = GetPawn();
	if (AbilitySystemComponent->GetAvatarActor() != Avatar)
	{
		UE_LOG(LogTer, Warning, TEXT("Player ASC settlement requires the ASC avatar to match the player pawn."));
		return false;
	}

	if (Avatar)
	{
		UTerPlayerCombatComponent* Combat = Avatar->FindComponentByClass<UTerPlayerCombatComponent>();
		if (!IsValid(Combat) || !Combat->IsInitializedWithAbilitySystem(AbilitySystemComponent) || Combat->IsDead())
		{
			UE_LOG(LogTer, Warning, TEXT("Player ASC settlement requires a living avatar with initialized combat."));
			return false;
		}

		Combat->ResetRegenerativeArmorRecovery();
	}

	AbilitySystemComponent->SetNumericAttributeBase(
		UTerPlayerAttributeSet::GetHealthAttribute(), PlayerAttributes->GetMaxHealth());
	AbilitySystemComponent->SetNumericAttributeBase(
		UTerPlayerAttributeSet::GetPoiseAttribute(), PlayerAttributes->GetMaxPoise());
	AbilitySystemComponent->SetNumericAttributeBase(
		UTerPlayerAttributeSet::GetRegenerativeArmorAttribute(), PlayerAttributes->GetMaxRegenerativeArmor());
	return true;
}

bool ATerPlayerState::RestoreForRestOrRespawn()
{
	if (!HasAuthority() || bRestoringForRestOrRespawn || !AbilitySystemComponent || !PlayerAttributes
		|| !EquipmentManagerComponent || !InventoryManagerComponent)
	{
		return false;
	}
	APawn* Avatar = GetPawn();
	UTerPlayerCombatComponent* Combat = Avatar ? Avatar->FindComponentByClass<UTerPlayerCombatComponent>() : nullptr;
	if (AbilitySystemComponent->GetAvatarActor() != Avatar
		|| (Combat && (Combat->IsDead() || !Combat->IsInitializedWithAbilitySystem(AbilitySystemComponent))))
	{
		UE_LOG(LogTer, Warning, TEXT("Player recovery requires an initialized, living avatar (or no avatar)."));
		return false;
	}
	TGuardValue<bool> RecoveryGuard(bRestoringForRestOrRespawn, true);
	const auto RemoveTemporaryEffects = [this, Avatar]()
	{
		TInlineComponentArray<UTerPhaseParticipantComponent*> Participants(this);
		if (Avatar)
		{
			TInlineComponentArray<UTerPhaseParticipantComponent*> AvatarParticipants(Avatar);
			Participants.Append(AvatarParticipants);
		}
		const TArray<FActiveGameplayEffectHandle> Handles = AbilitySystemComponent->GetActiveEffects(FGameplayEffectQuery());
		for (const FActiveGameplayEffectHandle Handle : Handles)
		{
			const bool bPhaseOwned = Participants.ContainsByPredicate([Handle](const auto* Participant)
			{
				return IsValid(Participant) && Participant->OwnsActiveGameplayEffect(Handle);
			});
			const FActiveGameplayEffect* Effect = AbilitySystemComponent->GetActiveGameplayEffect(Handle);
			// Use the applied duration: equipment event specs can override an Infinite GE definition.
			if (!bPhaseOwned && Effect && Effect->Spec.GetDuration() > 0.0f && FMath::IsFinite(Effect->Spec.GetDuration()))
			{
				AbilitySystemComponent->RemoveActiveGameplayEffect(Handle);
			}
		}
	};
	const bool bEquipmentRestored = EquipmentManagerComponent->RestoreEquipmentForRecovery(RemoveTemporaryEffects);
	if (!bEquipmentRestored)
	{
		UE_LOG(LogTer, Warning, TEXT("Player recovery could not fully restore equipment; continuing resource and charge recovery."));
	}
	if (GetPawn() != Avatar || (Avatar && !IsValid(Avatar)) || (Combat && (!IsValid(Combat) || Combat->IsDead())))
	{
		UE_LOG(LogTer, Warning, TEXT("Player recovery interrupted: the living avatar changed or became invalid."));
		return false;
	}

	// Reapplication and passive activation must finish before reading the final maximum values.
	SettleAbilitySystem();

	// Charge messages may mutate inventory, so iterate a snapshot and recheck membership.
	TArray<TObjectPtr<UTerItemInstance>> Items;
	for (const FTerInventoryEntry& Entry : InventoryManagerComponent->GetInventoryEntries()) Items.Add(Entry.GetItemInstance());
	bool bRefilled = true;
	for (UTerItemInstance* Item : Items)
	{
		if (!IsValid(Item) || !InventoryManagerComponent->ContainsItem(Item)) continue;
		const UTerItemDefinition* Definition = Item->GetDefinition();
		const auto* Rechargeable = Definition ? Definition->FindFragment<UTerItemFragment_Rechargeable>() : nullptr;
		if (Rechargeable && !Rechargeable->RefillCharges(InventoryManagerComponent, Item))
		{
			bRefilled = false;
			UE_LOG(LogTer, Warning, TEXT("Recovery could not refill '%s'; check its charge state and stage data."), *GetNameSafe(Definition));
		}
	}
	return bEquipmentRestored && bRefilled;
}
