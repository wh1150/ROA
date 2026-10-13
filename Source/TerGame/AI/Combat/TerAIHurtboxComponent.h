#pragma once

#include "Components/BoxComponent.h"
#include "Engine/HitResult.h"
#include "TerAIHitRegionTypes.h"
#include "TerAIHurtboxComponent.generated.h"

UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class TERGAME_API UAIHurtboxComponent : public UBoxComponent
{
	GENERATED_BODY()

public:
	UAIHurtboxComponent(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Hurtbox")
	EAIHitRegion Region = EAIHitRegion::Unknown;

	// Hits on components other than an AI hurtbox have no configured region.
	UFUNCTION(BlueprintPure, Category="Combat|Hurtbox")
	static EAIHitRegion GetHitRegion(const FHitResult& Hit);
};
