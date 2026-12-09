#pragma once

#include "Boss/TerBossBaseCharacter.h"
#include "TerStalkerBossCharacter.generated.h"

class UTerGaitStateComponent;
class UBossGunComponent;
class UStalkerLegBreakComponent;

// 6족 보스 스토커(Etasphera37). BP_BossEtasphera37에서 메시, AnimBP, 패턴 데이터와 초기 수치를 설정한다.
// 피격 박스는 메시 공간 기준으로 뼈 길이에 맞춘다. 액터 스케일 2배가 그대로 곱해진다.
UCLASS(Blueprintable)
class TERGAME_API AStalkerBossCharacter : public ABossBaseCharacter
{
	GENERATED_BODY()

public:
	AStalkerBossCharacter(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	UTerGaitStateComponent* GetGaitState() const { return GaitState; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;

	// 절차적 걸음 노드가 올리는 다리 상태. 공격 GA가 다리 디딤 여부를 묻는다.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Boss|Gait")
	TObjectPtr<UTerGaitStateComponent> GaitState;

	// 포탑 기관총. 몽타주의 Boss Gun Fire 구간이 쏜다.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Boss|Gun")
	TObjectPtr<UBossGunComponent> Gun;

	// 다리 파괴 기믹: 한쪽 다리 3개 = 그쪽으로 넘어짐(포탑 약점 노출), 앞다리 2개 = 발악 패턴.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Boss|LegBreak")
	TObjectPtr<UStalkerLegBreakComponent> LegBreak;

private:
	void HandleHitSound(
		const FTerGameplayEffectContext& EffectContext,
		const FTerCombatHitData& HitData,
		const FTerDamageResolution& Resolution);

	FDelegateHandle HitSoundDelegateHandle;

	// 경직(장갑 파괴, 경직 몽타주) 동안 몸이 타겟 쪽으로 돌지 않게 이동 컴포넌트의 회전을 끄고, 끝나면 되돌린다.
	// 공격 Ability가 취소되며 회전 설정을 되돌려 놓기 때문에, 그대로 두면 쓰러진 채로 플레이어를 따라 돈다.
	// 경직 태그가 Ability 취소/StateTree 종료보다 먼저 붙어 그쪽 복원이 잠금 뒤에 오므로, 잠긴 동안 Tick이 그 복원을
	// 받아 두었다가(저장값 갱신) 끄고, 경직이 끝나면 받아 둔 값으로 되돌린다. Anchored 구간(땅에 박힘)에도 같은 잠금을 건다.
	void OnStaggeredTagChanged(const FGameplayTag Tag, int32 Count);

	// 절차적 걸음으로 들렸던 다리가 땅에 닿으면 그 발 뼈에 붙여 발소리를 낸다. 공격·몽타주가 맡은 다리는 오지 않는다.
	UFUNCTION()
	void HandleLegPlanted(int32 LegIndex);

	bool bStaggerRotationLocked = false;
	bool bSavedOrientRotationToMovement = false;
	bool bSavedUseControllerDesiredRotation = false;
};
