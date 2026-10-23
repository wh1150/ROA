// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/TerPlayerCheatExtension.h"

#include "AbilitySystem/TerCharacterAttributeSet.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Combat/Component/TerPlayerCombatComponent.h"
#include "Combat/TerCombatGameplayTags.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameplayTagsManager.h"
#include "Player/Combat/Data/TerAttackMotionData.h"
#include "Player/Combat/Data/TerBurstSlotUpgradeModuleData.h"
#include "Player/TerPlayerState.h"
#include "TerLogChannels.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerPlayerCheatExtension)

void UTerPlayerCheatExtension::TerPlayerCheatMode(const int32 Mode)
{
#if !UE_BUILD_SHIPPING
	if (UTerPlayerCombatComponent* Combat = GetPlayerCombat())
	{
		if (Combat->SetCheatMode(Mode))
		{
			UE_LOG(LogTer, Log, TEXT("PLAYER CHEAT: mode=%d (0 normal, 1 Health protected, 2 invincible + super armor). Resets on pawn/ASC teardown."), Mode);
		}
		else
		{
			UE_LOG(LogTer, Warning, TEXT("PLAYER CHEAT: mode must be 0, 1 or 2; an initialized AbilitySystem is required."));
		}
	}
#endif
}

void UTerPlayerCheatExtension::TerPlayerHeal()
{
#if !UE_BUILD_SHIPPING
	UTerPlayerCombatComponent* Combat = GetPlayerCombat();
	UAbilitySystemComponent* AbilitySystem = Combat
		? UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Combat->GetOwner()) : nullptr;
	if (!AbilitySystem || Combat->IsDead()
		|| !AbilitySystem->HasAttributeSetForAttribute(UTerCharacterAttributeSet::GetHealthAttribute())
		|| AbilitySystem->GetNumericAttribute(UTerCharacterAttributeSet::GetHealthAttribute()) <= 0.0f)
	{
		UE_LOG(LogTer, Warning, TEXT("PLAYER CHEAT: heal requires a living player and initialized Health attributes; it does not revive."));
		return;
	}
	AbilitySystem->SetNumericAttributeBase(UTerCharacterAttributeSet::GetHealthAttribute(),
		AbilitySystem->GetNumericAttribute(UTerCharacterAttributeSet::GetMaxHealthAttribute()));
	UE_LOG(LogTer, Log, TEXT("PLAYER CHEAT: Health=%g/%g."),
		AbilitySystem->GetNumericAttribute(UTerCharacterAttributeSet::GetHealthAttribute()),
		AbilitySystem->GetNumericAttribute(UTerCharacterAttributeSet::GetMaxHealthAttribute()));
#endif
}

void UTerPlayerCheatExtension::TerPlayerHitSmall(const float DirectionDegrees)
{
	RequestReaction({ ETerCombatReaction::PoiseBroken, TerCombatGameplayTags::Reaction_Light }, DirectionDegrees);
}

void UTerPlayerCheatExtension::TerPlayerHitMiddle(const float DirectionDegrees)
{
	RequestReaction({ ETerCombatReaction::PoiseBroken, TerCombatGameplayTags::Reaction_Medium }, DirectionDegrees);
}

void UTerPlayerCheatExtension::TerPlayerHitLarge(const float DirectionDegrees)
{
	RequestReaction({ ETerCombatReaction::PoiseBroken, TerCombatGameplayTags::Reaction_Heavy }, DirectionDegrees);
}

void UTerPlayerCheatExtension::TerPlayerGuardBreak(const float DirectionDegrees)
{
	RequestReaction(ETerCombatReaction::GuardBroken, DirectionDegrees);
}

UTerPlayerCombatComponent* UTerPlayerCheatExtension::GetPlayerCombat() const
{
	const APlayerController* Controller = GetPlayerController();
	APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	UTerPlayerCombatComponent* Combat = Pawn ? Pawn->FindComponentByClass<UTerPlayerCombatComponent>() : nullptr;
	if (!Pawn || !Pawn->HasAuthority() || !Combat)
	{
		UE_LOG(LogTer, Warning, TEXT("PLAYER CHEAT: current pawn requires authority and PlayerCombat. Run on standalone or the server player."));
		return nullptr;
	}
	return Combat;
}

void UTerPlayerCheatExtension::RequestReaction(const FTerCombatReactionResult& Result, const float DirectionDegrees)
{
#if !UE_BUILD_SHIPPING
	UTerPlayerCombatComponent* Combat = GetPlayerCombat();
	if (!Combat || !FMath::IsFinite(DirectionDegrees))
	{
		return;
	}
	// Combat montage selection uses the attack's travel direction, opposite the attacker's side.
	const FVector Direction = -Combat->GetOwner()->GetActorForwardVector().RotateAngleAxis(
		FMath::Fmod(DirectionDegrees, 360.0f), FVector::UpVector);
	const bool bRequested = Combat->CheatRequestReaction(Result, Direction);
	UE_LOG(LogTer, Log, TEXT("PLAYER CHEAT: %s [%s] %s (normal priority applies; a missing montage may finish immediately)."),
		*UEnum::GetValueAsString(Result.Reaction), *Result.ReactionStage.ToString(), bRequested ? TEXT("requested") : TEXT("rejected: priority, death, initialization or a synchronous callback"));
#endif
}

namespace TerPlayerCheatPrivate
{
	UTerBurstSlotUpgradeModuleData* FindBurstSlotUpgradeModule(const FString& Selector)
	{
		if (Selector.Contains(TEXT("/")))
		{
			return LoadObject<UTerBurstSlotUpgradeModuleData>(nullptr, *Selector);
		}
		IAssetRegistry* Registry = IAssetRegistry::Get();
		TArray<FAssetData> Assets;
		if (Registry)
		{
			Registry->GetAssetsByClass(UTerBurstSlotUpgradeModuleData::StaticClass()->GetClassPathName(), Assets, true);
		}
		for (const FAssetData& Asset : Assets)
		{
			if (Asset.AssetName.ToString().Equals(Selector, ESearchCase::IgnoreCase))
			{
				return Cast<UTerBurstSlotUpgradeModuleData>(Asset.GetAsset());
			}
		}
		return nullptr;
	}
}

ATerPlayerState* UTerPlayerCheatExtension::GetAuthorityPlayerState() const
{
	const APlayerController* Controller = GetPlayerController();
	ATerPlayerState* PlayerState = Controller ? Controller->GetPlayerState<ATerPlayerState>() : nullptr;
	if (!PlayerState || !PlayerState->HasAuthority())
	{
		UE_LOG(LogTer, Warning, TEXT("PLAYER CHEAT: requires an authoritative Ter player state. Run on standalone or the server player."));
		return nullptr;
	}
	return PlayerState;
}

void UTerPlayerCheatExtension::TerBurstModuleEquip(const FString& BurstAttackTag, const FString& Module)
{
#if !UE_BUILD_SHIPPING
	ATerPlayerState* PlayerState = GetAuthorityPlayerState();
	if (!PlayerState)
	{
		return;
	}
	const FGameplayTag Tag = UGameplayTagsManager::Get().RequestGameplayTag(FName(*BurstAttackTag), false);
	UTerBurstSlotUpgradeModuleData* ModuleData = TerPlayerCheatPrivate::FindBurstSlotUpgradeModule(Module);
	FString Error;
	if (!ModuleData)
	{
		UE_LOG(LogTer, Warning, TEXT("BURST MODULE CHEAT: no Burst Slot Upgrade Module named '%s'."), *Module);
	}
	else if (PlayerState->TryEquipBurstSlotUpgradeModule(Tag, ModuleData, Error))
	{
		UE_LOG(LogTer, Log, TEXT("BURST MODULE CHEAT: %s <- %s"), *Tag.ToString(), *GetNameSafe(ModuleData));
	}
	else
	{
		UE_LOG(LogTer, Warning, TEXT("BURST MODULE CHEAT: cannot equip on '%s': %s"), *BurstAttackTag, *Error);
	}
#endif
}

void UTerPlayerCheatExtension::TerBurstModuleClear(const FString& BurstAttackTag)
{
#if !UE_BUILD_SHIPPING
	if (ATerPlayerState* PlayerState = GetAuthorityPlayerState())
	{
		const FGameplayTag Tag = UGameplayTagsManager::Get().RequestGameplayTag(FName(*BurstAttackTag), false);
		UE_LOG(LogTer, Log, TEXT("BURST MODULE CHEAT: %s %s"), *BurstAttackTag,
			PlayerState->UnequipBurstSlotUpgradeModule(Tag) ? TEXT("cleared") : TEXT("had no module"));
	}
#endif
}

void UTerPlayerCheatExtension::TerBurstModuleDump()
{
#if !UE_BUILD_SHIPPING
	const ATerPlayerState* PlayerState = GetAuthorityPlayerState();
	const UTerAttackMotionPreset* Preset = PlayerState ? PlayerState->GetCurrentAttackPreset() : nullptr;
	if (!Preset)
	{
		UE_LOG(LogTer, Warning, TEXT("BURST MODULE CHEAT: no current attack preset."));
		return;
	}
	TSet<FGameplayTag> Tags;
	for (const TPair<FGameplayTag, TObjectPtr<UTerBurstSlotUpgradeModuleData>>& Pair :
		PlayerState->GetPlayerSpec().GetEquippedBurstSlotUpgradeModules())
	{
		Tags.Add(Pair.Key);
	}
	FGameplayTagContainer AllTags;
	UGameplayTagsManager::Get().RequestAllGameplayTags(AllTags, true);
	for (const FGameplayTag& Tag : AllTags)
	{
		const UTerAttackMotionData* Data = PlayerState->GetAttackData(Tag);
		if (Data && Data->AttackType == ETerAttackType::Burst)
		{
			Tags.Add(Tag);
		}
	}
	for (const FGameplayTag& Tag : Tags)
	{
		const UTerAttackMotionData* Data = PlayerState->GetAttackData(Tag);
		UE_LOG(LogTer, Log, TEXT("BURST MODULE CHEAT: %s (%s) : %s"), *Tag.ToString(), *GetNameSafe(Data),
			*GetNameSafe(PlayerState->GetEquippedBurstSlotUpgradeModule(Tag)));
	}
#endif
}
