#pragma once

#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "TerAnimNotifyState_CoopTrail.generated.h"

/**
 * 협공 공격 몽타주에서 이 구간 동안 고른 비트의 트레일을 켭니다.
 * 시작/끝 이벤트를 쓰지 않고, 협공 액터가 매 프레임 현재 재생 위치가 구간 안인지로 판단합니다.
 * 그래서 애니메이션이 바뀌거나 끊겨도 이전 몽타주의 구간이 섞이지 않습니다.
 * 몽타주에 이 노티파이가 없으면 공격 중 트레일은 켜지지 않습니다.
 */
UCLASS(meta=(DisplayName="Ter Coop Trail"))
class TERGAME_API UTerAnimNotifyState_CoopTrail : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Coop Trail", meta=(DisplayName="bit_a"))
	bool bBitA = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Coop Trail", meta=(DisplayName="bit_b"))
	bool bBitB = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Coop Trail", meta=(DisplayName="bit_c"))
	bool bBitC = true;

	/** Bit flags in bone order: 1 = bit_a, 2 = bit_b, 4 = bit_c. */
	uint8 GetBitMask() const { return (bBitA ? 1 : 0) | (bBitB ? 2 : 0) | (bBitC ? 4 : 0); }

	virtual FString GetNotifyName_Implementation() const override;
};
