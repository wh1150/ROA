#pragma once

#include "CoreMinimal.h"
#include "Character/SilkTrap/TerSilkTrap.h"
#include "TerSilkTrapSpiderMine.generated.h"

/**
 * 스파이더마인: 묻혀 있다가 넓은 범위에 플레이어가 들어오면 땅에서 일어나 빠르게 달려들어 접촉 시 폭발한다.
 * 달려드는 중 플레이어 공격에 맞으면 폭발 없이 쓰러진다.
 */
UCLASS()
class TERENEMY_API ATerSilkTrapSpiderMine : public ATerSilkTrap
{
	GENERATED_BODY()

public:
	ATerSilkTrapSpiderMine(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

protected:
	virtual void BeginPlay() override;
	virtual void TickTrap(float DeltaSeconds, APawn* Player) override;
	virtual bool HandleCombatHit(const FVector& HitDirection, AActor* Attacker) override;

	UPROPERTY(EditAnywhere, Category="SilkTrap|SpiderMine", meta=(ClampMin="0"))
	float DetectRadius = 700.0f;

	UPROPERTY(EditAnywhere, Category="SilkTrap|SpiderMine", meta=(ClampMin="0"))
	float ChaseSpeed = 950.0f;

	/** 플레이어와 이 거리 안이면 폭발한다. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|SpiderMine", meta=(ClampMin="0"))
	float ExplodeDistance = 120.0f;

	/** 땅에서 튀어나오는 애니메이션(Anim_Bury_Step_3). 음수 재생 속도면 끝 프레임부터 역재생한다. */
	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Animation")
	TObjectPtr<UAnimSequence> UnburrowAnim;

	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Animation")
	float UnburrowPlayRate = 1.0f;

	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Animation")
	TObjectPtr<UAnimSequence> ChaseAnim;

private:
	void Unburrow();
	void StartChase();

	FTimerHandle UnburrowTimer;
};
