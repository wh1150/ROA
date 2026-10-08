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
	float PoiseDamage = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack")
	TObjectPtr<UAnimMontage> Montage = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack|Charge", meta=(ClampMin="0.01"))
	float ChargeDuration = 0.6f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack")
	ETerAttackType AttackType = ETerAttackType::Weak;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack", meta=(ClampMin="1"))
	int32 AttackIndex = 1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack|Weapon Presentation")
	FName ActionSocketName;

	/** Additional weapon offset in the selected socket's local space. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack|Weapon Presentation")
	FTransform ActionRelativeTransform = FTransform::Identity;

	UTerAttackMotionData* CreateRuntimeCopy(UObject* Outer) const;
};
