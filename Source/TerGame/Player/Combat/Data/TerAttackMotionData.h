#pragma once

#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "TerAttackTypes.h"
#include "TerAttackMotionData.generated.h"

class UAnimMontage;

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

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack|Charge", meta=(ClampMin="0.01", EditCondition="BurstType == ETerBurstType::Charge", EditConditionHides))
	float ChargeDuration = 0.6f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack|Charge",
		meta=(EditCondition="BurstType == ETerBurstType::Charge", EditConditionHides))
	TObjectPtr<UAnimMontage> ChargeStartMontage = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack|Charge",
		meta=(EditCondition="BurstType == ETerBurstType::Charge", EditConditionHides))
	TObjectPtr<UAnimMontage> ChargeLoopMontage = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack|Charge",
		meta=(EditCondition="BurstType == ETerBurstType::Charge", EditConditionHides))
	FName ChargeSocketName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack|Charge",
		meta=(EditCondition="BurstType == ETerBurstType::Charge", EditConditionHides,
			ToolTip="Attack played on release after a full charge. Nested charge and follow-up settings are ignored."))
	TObjectPtr<UTerAttackMotionData> ChargedAttack = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack")
	ETerAttackType AttackType = ETerAttackType::Weak;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack|Burst",
		meta=(DisplayName="Attack Mode", EditCondition="AttackType != ETerAttackType::Weak", EditConditionHides))
	ETerBurstType BurstType = ETerBurstType::Normal;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack|Burst",
		meta=(EditCondition="AttackType == ETerAttackType::Burst && BurstType == ETerBurstType::FollowUp", EditConditionHides,
			ToolTip="Attacks are played in array order, one per additional strong input. Follow-up settings on these assets are ignored."))
	TArray<TObjectPtr<UTerAttackMotionData>> FollowUpAttacks;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack", meta=(ClampMin="1"))
	int32 AttackIndex = 1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack|Weapon Presentation")
	FName ActionSocketName;

	UTerAttackMotionData* CreateRuntimeCopy(UObject* Outer) const;
	virtual void PostLoad() override;

private:
	// Serialized only to migrate the previous follow-up checkbox.
	UPROPERTY()
	bool bEnableFollowUpAttack = false;

	// Serialized only to migrate the previous single follow-up slot.
	UPROPERTY()
	TObjectPtr<UTerAttackMotionData> FollowUpAttack = nullptr;
};
