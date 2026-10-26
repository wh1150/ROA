#pragma once

#include "Animation/AnimNotifies/AnimNotify.h"
#include "Player/Combat/SwordWave/TerSwordWaveTypes.h"
#include "TerAnimNotify_SwordWave.generated.h"

UCLASS(meta=(DisplayName="Ter Sword Wave"))
class TERGAME_API UTerAnimNotify_SwordWave : public UAnimNotify
{
	GENERATED_BODY()

public:
	UTerAnimNotify_SwordWave();

	/** Checked for thrust; unchecked for slash. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sword Wave")
	bool bThrust = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sword Wave")
	ETerSwordWaveStrength Strength = ETerSwordWaveStrength::Medium;

	/** Relative to visible character facing. Roll rotates the slash around its travel direction. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sword Wave")
	FRotator RotationOffset = FRotator::ZeroRotator;

	/** Relative to character location and visible facing, independent of RotationOffset. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sword Wave", meta=(Units="cm"))
	FVector SpawnOffset = FVector(100.0, 0.0, 20.0);

	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
	virtual FString GetNotifyName_Implementation() const override;
};
