#pragma once

#include "Engine/DataAsset.h"
#include "TerGuardMotionData.generated.h"

class UAnimMontage;

/**
 * Weapon-specific guard animations.
 * The guard hold pose and guard locomotion come from the shared AnimBP blend space, not from this asset.
 */
UCLASS(BlueprintType)
class TERGAME_API UTerGuardMotionData : public UDataAsset
{
	GENERATED_BODY()

public:
	/** Plays when guard starts. Perfect Guard timing is controlled by input, not this montage. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard")
	TObjectPtr<UAnimMontage> StartMontage = nullptr;

	/** Plays when guard is released. Place the Guard Recovery notify here. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard")
	TObjectPtr<UAnimMontage> EndMontage = nullptr;

	/** Randomly selected without consecutive repeats after a successful Perfect Guard. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard")
	TArray<TObjectPtr<UAnimMontage>> PerfectGuardMontages;

	/** Randomly selected after a normal guarded hit. Guard stun lasts while it plays. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard")
	TArray<TObjectPtr<UAnimMontage>> GuardHitMontages;

	/** Window measured from the actual guard button press, independent of montage play rate. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard", meta=(ClampMin="0.0", Units="s"))
	float PerfectGuardDuration = 0.2f;

	/** Damage at which pushback reaches its maximum and the reaction plays at its minimum rate. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard|Impact", meta=(ClampMin="0.01"))
	float ImpactReferencePoiseDamage = 100.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard|Impact", meta=(ClampMin="0.01"))
	float MinGuardPlayRate = 0.8f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard|Impact", meta=(ClampMin="0.01"))
	float MaxGuardPlayRate = 1.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard|Impact", meta=(ClampMin="0.0", Units="cm"))
	float MaxGuardPushbackDistance = 60.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard|Impact", meta=(ClampMin="0.0", Units="s"))
	float GuardPushbackDuration = 0.2f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard|Impact", meta=(ClampMin="0.0", ClampMax="1.0"))
	float PerfectGuardPushbackMultiplier = 0.5f;

	/** Hand socket that holds the weapon while guarding. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard|Weapon Presentation")
	FName ActionSocketName;

	/** Additional weapon offset in the selected socket's local space. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard|Weapon Presentation")
	FTransform ActionRelativeTransform = FTransform::Identity;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif
};
