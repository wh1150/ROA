// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "AbilitySystem/TerGameplayAbility.h"
#include "TerGameplayAbility_EquipmentPassive.generated.h"

/** Equipment grants/revokes the spec; the passive owns activation when an authoritative avatar is available. */
UCLASS(Abstract)
class TERGAME_API UTerGameplayAbility_EquipmentPassive : public UTerGameplayAbility
{
	GENERATED_BODY()

public:
	UTerGameplayAbility_EquipmentPassive();
	/** Shared authoring hooks; implementations must not load assets during gameplay. */
	virtual bool ValidateEquipmentData(FName ItemRowName, FGameplayTag SetTag, FString& OutError) const;
	virtual void GetEquipmentInfoRows(FName ItemRowName, FGameplayTag SetTag, TArray<struct FTerItemInfoRow>& OutRows) const;
	virtual void GetPreloadAssets(TArray<FSoftObjectPath>& OutPaths) const;
	static bool ResolveSourceKeys(const UObject* Source, FName& OutItemRowName, FGameplayTag& OutSetTag);

	virtual void OnGiveAbility(const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilitySpec& Spec) override;
	virtual void OnAvatarSet(const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilitySpec& Spec) override;

private:
	void TryActivatePassive(const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilitySpec& Spec) const;

	/** Super::OnGiveAbility calls OnAvatarSet too; defer that attempt to the end of the grant callback. */
	bool bHandlingAbilityGrant = false;
};
