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
	/** Plays when guard starts. Place the Perfect Guard window notify here. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard")
	TObjectPtr<UAnimMontage> StartMontage = nullptr;

	/** Plays when guard is released. Place the Guard Recovery notify here. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard")
	TObjectPtr<UAnimMontage> EndMontage = nullptr;

	/** Plays after a successful Perfect Guard. Place a Perfect Guard window notify here for chained hits. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard")
	TObjectPtr<UAnimMontage> PerfectGuardMontage = nullptr;

	/** Plays after a normal guarded hit. Guard stun lasts while it plays. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard")
	TObjectPtr<UAnimMontage> GuardHitMontage = nullptr;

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
