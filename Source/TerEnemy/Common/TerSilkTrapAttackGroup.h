#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "TerSilkTrapAttackGroup.generated.h"

class ATerSilkTrapSpider;
class APawn;

/** 한 모체의 거미들이 공격권과 공격 후 휴식 시간을 공유한다. */
UCLASS(BlueprintType, EditInlineNew, DefaultToInstanced)
class TERENEMY_API UTerSilkTrapAttackGroup : public UObject
{
	GENERATED_BODY()
public:
	virtual UWorld* GetWorld() const override;
	bool TryBeginAttack(ATerSilkTrapSpider* Spider);
	void FinishAttack(ATerSilkTrapSpider* Spider);
	APawn* GetTarget() const;
	void SetTarget(APawn* InTarget);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SilkTrap|Group", meta=(ClampMin="0"))
	float SharedAttackCooldown = 1.2f;

private:
	TWeakObjectPtr<ATerSilkTrapSpider> Attacker;
	TWeakObjectPtr<APawn> Target;
	double NextAttackTime = 0.0;
};
