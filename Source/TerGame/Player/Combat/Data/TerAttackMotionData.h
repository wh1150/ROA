#pragma once

#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "TerAttackTypes.h"
#include "TerAttackMotionData.generated.h"

class UAnimMontage;
class UTerAttackChargeData;
class UTerAttackFollowUpData;

UCLASS(BlueprintType)
class TERGAME_API UTerAttackMotionData : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack", meta=(Categories="Ter.Item.Equipment"))
	FGameplayTag AttackTag;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack")
	FText Name;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack")
	FText Description;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack", meta=(ClampMin="0"))
	float DamageMultiplier = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack", meta=(ClampMin="0"))
	float PoiseMultiplier = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack", meta=(ClampMin="0"))
	float PoiseDamageMultiplier = 0.0f;

	/** Unspecified = Light. Explicit Reaction.None still damages Poise without a reaction. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Combat|Reaction", meta=(Categories="Ter.Combat.Reaction"))
	FGameplayTag ReactionStage;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack")
	TObjectPtr<UAnimMontage> Montage = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack")
	ETerAttackType AttackType = ETerAttackType::Weak;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack|Burst",
		meta=(DisplayName="Attack Mode", EditCondition="AttackType != ETerAttackType::Weak", EditConditionHides))
	ETerBurstType BurstType = ETerBurstType::Normal;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack|Charge",
		meta=(EditCondition="BurstType == ETerBurstType::Charge", EditConditionHides))
	TObjectPtr<UTerAttackChargeData> ChargeData;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack|Burst",
		meta=(EditCondition="AttackType == ETerAttackType::Burst && BurstType == ETerBurstType::FollowUp", EditConditionHides))
	TObjectPtr<UTerAttackFollowUpData> FollowUpData;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack|Weapon Presentation")
	FName ActionSocketName;

	UTerAttackMotionData* CreateRuntimeCopy(UObject* Outer) const;
};
