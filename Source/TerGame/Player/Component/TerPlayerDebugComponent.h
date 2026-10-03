#pragma once

#include "Components/ActorComponent.h"
#include "TerPlayerDebugComponent.generated.h"

UENUM(BlueprintType)
enum class ETerPlayerDebugMode : uint8
{
	Off,
	Simple,
	Full
};

/** Draws the owning player's action, combo, locomotion and ability state above its head. */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerPlayerDebugComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerPlayerDebugComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Debug")
	ETerPlayerDebugMode DebugMode = ETerPlayerDebugMode::Simple;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Debug")
	FVector TextOffset = FVector(0.0, 0.0, 120.0);

protected:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
		FActorComponentTickFunction* ThisTickFunction) override;
};
