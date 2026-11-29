#pragma once

#include "CoreMinimal.h"
#include "TerWalkerPatrolZone.h"
#include "TerWalkerPatrolBox.generated.h"

class UBoxComponent;

/**
 * 박스 범위 안을 배회하는 스쿼드들. 멤버는 각자 박스 안으로 모인 뒤 각자 배회한다.
 * 인식 전파와 전원 놓침은 스쿼드 단위로 한다.
 */
UCLASS()
class TERENEMY_API ATerWalkerPatrolBox : public ATerWalkerPatrolZone
{
	GENERATED_BODY()

public:
	ATerWalkerPatrolBox();

	// 수평(XY) 범위만 본다. 높이는 내비 메시에 투영할 때만 쓴다.
	virtual bool IsInWanderArea(const FVector& Location) const override;
	virtual bool PickWanderPoint(FVector& OutLocation) const override;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Patrol")
	TObjectPtr<UBoxComponent> Area;
};
