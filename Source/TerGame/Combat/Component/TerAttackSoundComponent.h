#pragma once

#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "TerAttackSoundComponent.generated.h"

UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerAttackSoundComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	/** Trace 시작 시 플레이어 사운드 카탈로그에서 재생합니다. 음원 선택과 피치는 Sound Cue에서 설정합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Combat|Attack|Sound", meta=(Categories="Ter.Sound.Weapon.Swing"))
	FGameplayTag SwingSoundTag;

	/** 가드를 포함한 접촉 명중 시 카탈로그에서 재생합니다. 회피 판정에는 재생하지 않습니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Combat|Attack|Sound", meta=(Categories="Ter.Sound.Weapon.Hit"))
	FGameplayTag HitSoundTag;

	void PlaySwingSound(const FVector& Location);
	void PlayHitSound(const FVector& Location);
};
