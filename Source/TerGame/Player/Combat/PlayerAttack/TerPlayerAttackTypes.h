#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifyQueue.h"
#include "GameplayTagContainer.h"
#include "Player/Combat/Data/TerAttackTypes.h"
#include "VFX/Hit/TerHitVFXTypes.h"
#include "TerPlayerAttackTypes.generated.h"

class UAnimNotifyState;
class UTerAttackTraceData;
class USkeletalMeshComponent;
class UAnimSequenceBase;
class UMaterialInterface;

UENUM(BlueprintType)
enum class ETerPlayerAttackShape : uint8
{
	WeaponTrace,
	Box,
	Sphere
};

struct FTerPlayerAttackRequest
{
	ETerPlayerAttackShape Shape = ETerPlayerAttackShape::WeaponTrace;
	FTransform AreaTransform = FTransform::Identity;
	FVector BoxSize = FVector(200.0f);
	float SphereRadius = 100.0f;
	UTerAttackTraceData* TraceData = nullptr;
	UAnimNotifyState* Source = nullptr;
	USkeletalMeshComponent* AnimationMesh = nullptr;
	UAnimSequenceBase* Animation = nullptr;
	FAnimNotifyEventReference EventReference;
	FVector BaseOffset = FVector::ZeroVector;
	FVector TipOffset = FVector::ZeroVector;
	float DamageMultiplier = 1.0f;
	float PoiseMultiplier = 1.0f;
	FGameplayTag ReactionStageOverride;
	ETerHitStopOverride HitStopOverride = ETerHitStopOverride::UseAttack;
	FTerHitVFXRequest HitVFX;
	UMaterialInterface* ScarMaterial = nullptr;
	bool bSuppressScar = false;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerPlayerAttackDebugSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Debug")
	bool bShowTrace = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Debug", meta=(ClampMin="1", ClampMax="32", EditCondition="bShowTrace"))
	int32 SurfaceDetail = 1;
};
