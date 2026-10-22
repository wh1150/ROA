#pragma once

#include "Engine/DataAsset.h"
#include "Player/Combat/AttackArea/TerAnimNotifyState_AttackArea.h"
#include "TerCooperativeAttackPattern.generated.h"

class ULevelSequence;

namespace TerCooperativeAttack
{
	inline constexpr int32 BitCount = 3;
	inline const FName BitBindingTags[BitCount] = {TEXT("Bit0"), TEXT("Bit1"), TEXT("Bit2")};
}

USTRUCT(BlueprintType)
struct FTerCooperativeAttackHit
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.0", Units="s"))
	float Time = 0.35f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	ETerAttackAreaShape Shape = ETerAttackAreaShape::Sphere;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FVector Location = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FRotator Rotation = FRotator::ZeroRotator;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.1", Units="cm", EditCondition="Shape == ETerAttackAreaShape::Sphere", EditConditionHides))
	float Radius = 120.0f;

	/** Full dimensions. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.1", Units="cm", EditCondition="Shape == ETerAttackAreaShape::Box", EditConditionHides))
	FVector BoxSize = FVector(200.0);
};

UCLASS(BlueprintType)
class TERGAME_API UTerCooperativeAttackPattern : public UDataAsset
{
	GENERATED_BODY()

public:
	UTerCooperativeAttackPattern();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cooperative Attack")
	TObjectPtr<ULevelSequence> Sequence;

	/** Player-relative origin; it stops following the player when the attack starts. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cooperative Attack")
	FVector OriginOffset = FVector(180.0, 0.0, 20.0);

	/** Sequence-origin-relative poses, in Bit0, Bit1, Bit2 order. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, EditFixedSize, Category="Cooperative Attack")
	TArray<FTransform> PreparationTransforms;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cooperative Attack", meta=(ClampMin="0.0", Units="s"))
	float PreparationDuration = 0.15f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cooperative Attack", meta=(ClampMin="0.0"))
	float FixedDamage = 20.0f;

	/** Times are seconds from the sequence playback start. Each entry is a separate hit. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cooperative Attack")
	TArray<FTerCooperativeAttackHit> Hits;

	bool IsUsable() const;
};
