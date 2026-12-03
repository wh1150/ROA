#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "TerSilkTrapAttackGroup.generated.h"

class ATerSilkTrapSpider;
class APawn;

/**
 * 한 모체의 거미들이 공격 순서를 나눠 갖는다.
 * VolleyInterval마다(시작 기준) 연격이 열리고, 한 연격에 최대 MaxAttackers마리가 JoinDelayMin~JoinDelayMax(무작위) 간격으로 차례로 공격을 시작한다.
 * 뒤에 들어오는 거미는 대상을 사거리에 둔 거미 중 이번 연격의 거미들에게서 가장 멀리 떨어진 거미라 여러 방향에서 때린다.
 * 앞 연격의 공격이 끝나지 않았어도 다음 연격은 제때 열린다(공격 중인 거미는 다시 고르지 않는다).
 */
UCLASS(BlueprintType, EditInlineNew, DefaultToInstanced)
class TERENEMY_API UTerSilkTrapAttackGroup : public UObject
{
	GENERATED_BODY()
	friend class FTerMuleCarrierTest;
public:
	virtual UWorld* GetWorld() const override;
	bool TryBeginAttack(ATerSilkTrapSpider* Spider);
	void FinishAttack(ATerSilkTrapSpider* Spider);
	/** 이어 공격할 거미를 고를 후보로 등록한다. */
	void AddMember(ATerSilkTrapSpider* Spider);
	APawn* GetTarget() const;
	void SetTarget(APawn* InTarget);
	/** 대상을 감싸도록 이 거미에게 나눠 준 방위(라디안). 거미들의 현재 방위 순서를 지키며 고르게 나눈다(0.5초마다 다시 정한다). */
	float GetSurroundAngle(const ATerSilkTrapSpider* Spider);

	/** 연격이 열리는 간격(연격 시작부터 다음 연격 시작까지). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SilkTrap|Group", meta=(ClampMin="0.05", Units="s"))
	float VolleyInterval = 1.0f;

	/** 한 번의 연격에서 공격하는 최대 거미 수. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SilkTrap|Group", meta=(ClampMin="1", ClampMax="6"))
	int32 MaxAttackers = 3;

	/** 연격 안에서 앞 거미가 공격을 시작한 뒤 다음 거미가 시작하기까지의 무작위 간격. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SilkTrap|Group", meta=(ClampMin="0", Units="s"))
	float JoinDelayMin = 0.2f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SilkTrap|Group", meta=(ClampMin="0", Units="s"))
	float JoinDelayMax = 0.4f;

private:
	TArray<TWeakObjectPtr<ATerSilkTrapSpider>> Members;
	/** 이번 연격에 들어온 거미들. */
	TArray<TWeakObjectPtr<ATerSilkTrapSpider>, TInlineAllocator<6>> VolleyMembers;
	TWeakObjectPtr<APawn> Target;
	double NextVolleyTime = 0.0;
	double NextJoinTime = 0.0;
	TMap<TWeakObjectPtr<const ATerSilkTrapSpider>, float> SurroundAngles;
	double NextSurroundTime = 0.0;
};
