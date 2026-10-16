#pragma once

#include "Components/ActorComponent.h"
#include "TerAttackSoundComponent.generated.h"

class USoundBase;

UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerAttackSoundComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	/** 서로 다른 사운드 3개를 지정합니다. Trace 시작마다 1, 2, 3 순서로 반복하며 피치는 랜덤입니다. */
	UPROPERTY(EditAnywhere, EditFixedSize, BlueprintReadOnly, Category="Ter|Combat|Attack|Sound")
	TArray<TObjectPtr<USoundBase>> SwingSounds = { nullptr, nullptr, nullptr };

	/** 가드를 포함한 접촉 명중 시 1, 2, 3 순서로 반복합니다. 회피 판정에는 재생하지 않습니다. */
	UPROPERTY(EditAnywhere, EditFixedSize, BlueprintReadOnly, Category="Ter|Combat|Attack|Sound")
	TArray<TObjectPtr<USoundBase>> HitSounds = { nullptr, nullptr, nullptr };

	void PlaySwingSound(const FVector& Location);
	void PlayHitSound(const FVector& Location);

private:
	int32 NextSwingIndex = 0;
	int32 NextHitIndex = 0;
};
