#pragma once

#include "CollisionShape.h"
#include "Engine/EngineTypes.h"
#include "GameplayTagContainer.h"
#include "Player/Combat/Data/TerAttackTypes.h"
#include "TerAttackAreaTypes.generated.h"

class UAnimNotifyState;

UENUM(BlueprintType)
enum class ETerAttackAreaShape : uint8
{
	Sphere,
	Box
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerAttackAreaShapeSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Area")
	ETerAttackAreaShape Shape = ETerAttackAreaShape::Sphere;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Area", meta=(ClampMin="0.1", Units="cm", EditCondition="Shape == ETerAttackAreaShape::Sphere", EditConditionHides))
	float Radius = 100.0f;

	/** Full dimensions, rather than half extents. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Area", meta=(ClampMin="0.1", Units="cm", EditCondition="Shape == ETerAttackAreaShape::Box", EditConditionHides))
	FVector BoxSize = FVector(200.0f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Area", meta=(EditCondition="Shape == ETerAttackAreaShape::Box", EditConditionHides))
	FRotator LocalRotation = FRotator::ZeroRotator;
};

struct FTerAttackAreaRequest
{
	FTransform Transform;
	FCollisionShape Shape;
	ECollisionChannel Channel = ECC_Visibility;
	UAnimNotifyState* Source = nullptr;
	FName ProfileName;
	float RehitInterval = 0.0f;
	ETerHitStopOverride HitStopOverride = ETerHitStopOverride::UseAttack;
};
