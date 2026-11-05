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

	/** 무기의 Attack 역할에서는 공격의 기본 DA입니다. 그 외에는 공격 요청에 기본 DA가 없을 때 사용할 이 컴포넌트의 기본 DA입니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VFX")
	TObjectPtr<UTerAttackVFXProfile> Profile;

	FTerHitVFXSettings ResolveEffect(const FTerHitVFXRequest& Request) const;
	bool IsConfigured(const FTerHitVFXRequest& Request = FTerHitVFXRequest()) const;

	/** False preserves legacy routing. A deliberately empty tag entry still counts as configured. */
	bool PlayHitVFX(const FTerHitVFXRequest& Request, AActor* SourceActor,
		const FHitResult& Hit, const FTransform& ImpactTransform);

	static UTerHitVFXComponent* Find(AActor* Actor, ETerHitVFXRole Role);

	static void PlayEffect(const FTerHitVFXSettings& Effect, AActor* SourceActor,
		const FHitResult& Hit, const FTransform& ImpactTransform);

};
