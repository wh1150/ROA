#pragma once

#include "Components/ActorComponent.h"
#include "VFX/Hit/TerHitVFXTypes.h"
#include "TerHitVFXComponent.generated.h"

class UTerAttackVFXProfile;
struct FHitResult;

UCLASS(ClassGroup=(VFX), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerHitVFXComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerHitVFXComponent();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VFX")
	ETerHitVFXRole Role = ETerHitVFXRole::Receive;

	/** 공격 요청에 기본 프로필이 지정되지 않았을 때 이 컴포넌트가 사용하는 VFX 프로필입니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VFX", meta=(DisplayName="Attack VFX Profile"))
	TObjectPtr<UTerAttackVFXProfile> Profile;

	FTerHitVFXSettings ResolveEffect(const FTerHitVFXRequest& Request) const;
	bool IsConfigured(const FTerHitVFXRequest& Request = FTerHitVFXRequest()) const;

	/** False preserves legacy routing. A deliberately empty tag entry still counts as configured. */
	bool PlayHitVFX(const FTerHitVFXRequest& Request, AActor* SourceActor,
		const FHitResult& Hit, const FTransform& ImpactTransform);

	static UTerHitVFXComponent* Find(AActor* Actor, ETerHitVFXRole Role);

	static void PlayEffect(const FTerHitVFXSettings& Effect, AActor* SourceActor,
		const FHitResult& Hit, const FTransform& ImpactTransform,
		const FVector& WeaponTraceDirection = FVector::ZeroVector);

};
