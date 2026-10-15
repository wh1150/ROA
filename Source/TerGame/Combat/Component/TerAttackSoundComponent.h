#pragma once

#include "Components/ActorComponent.h"
#include "TerAttackSoundComponent.generated.h"

class USoundBase;

UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerAttackSoundComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Combat|Attack|Sound")
	TObjectPtr<USoundBase> SwingSound = nullptr;
};
