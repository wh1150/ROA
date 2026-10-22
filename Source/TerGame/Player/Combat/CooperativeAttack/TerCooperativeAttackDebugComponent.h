#pragma once

#include "Components/ActorComponent.h"
#include "TerCooperativeAttackDebugComponent.generated.h"

UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerCooperativeAttackDebugComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerCooperativeAttackDebugComponent();

	UFUNCTION(BlueprintCallable, Category="Ter|Debug")
	void SetDebugEnabled(bool bEnabled);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, BlueprintSetter=SetDebugEnabled, Category="Ter|Debug")
	bool bShowDebug = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Debug")
	FVector TextOffset = FVector(0.0, 0.0, 200.0);

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
		FActorComponentTickFunction* ThisTickFunction) override;

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif
};
