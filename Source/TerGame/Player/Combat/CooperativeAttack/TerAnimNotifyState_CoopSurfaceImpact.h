#pragma once

#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "TerAnimNotifyState_CoopSurfaceImpact.generated.h"

/** Contact windows are sampled by the cooperative actor independently of trail visibility. */
UCLASS(meta=(DisplayName="Ter Coop Surface Impact"))
class TERGAME_API UTerAnimNotifyState_CoopSurfaceImpact : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Coop Surface Impact", meta=(DisplayName="bit_a"))
	bool bBitA = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Coop Surface Impact", meta=(DisplayName="bit_b"))
	bool bBitB = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Coop Surface Impact", meta=(DisplayName="bit_c"))
	bool bBitC = true;

	/** World-space blade tip radius. Each selected bit produces at most one impact per window. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Coop Surface Impact", meta=(ClampMin="0.1", Units="cm"))
	float Radius = 2.0f;

	uint8 GetBitMask() const { return (bBitA ? 1 : 0) | (bBitB ? 2 : 0) | (bBitC ? 4 : 0); }

	virtual FString GetNotifyName_Implementation() const override;
};
