#pragma once

#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "TerAnimNotifyState_PlayerAttackAimGuide.generated.h"

class UAnimMontage;

// 공격 시작 때 자동 보정으로 선정된 대상의 현재 위치를 향해 이 구간 동안 회전한다. 타격이 시작돼도 계속 유도한다.
// 루트 모션은 캐릭터 정면 기준으로 적용되므로 돌진 공격의 이동 방향도 함께 따라간다. 수동 락온이 있으면 락온 회전이 우선한다.
UCLASS(meta=(DisplayName="Ter Attack Aim Guide"))
class TERGAME_API UTerAnimNotifyState_PlayerAttackAimGuide : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	UTerAnimNotifyState_PlayerAttackAimGuide();

	/** 몽타주에 깔린 첫 번째 Aim Guide를 찾는다. 대상 탐색은 공격 시작 때 실행되므로 Notify 시작 전에 값을 읽는다. */
	static const UTerAnimNotifyState_PlayerAttackAimGuide* FindInMontage(const UAnimMontage* Montage);

	/** 공격 시작 때 대상을 고르는 거리. 0이면 이동 프로필의 AttackAimAssistSearchDistance를 쓴다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Target Search", meta=(ClampMin="0", Units="cm"))
	float TargetSearchDistance = 0.0f;

	/** 공격 시작 때 대상을 고르는 한쪽 각도. 30이면 정면(입력 방향) 기준 좌우 30°씩, 총 60° 부채꼴이다.
	 *  0이면 이동 프로필의 AttackAimAssistSearchHalfAngle을 쓴다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Target Search", meta=(ClampMin="0", ClampMax="90", Units="deg"))
	float TargetSearchSideAngle = 0.0f;

	/** 구간 동안 대상 쪽으로 도는 최대 속도. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Aim Guide", meta=(ClampMin="0", Units="deg/s"))
	float TurnSpeed = 270.0f;

	/** 플레이어와 대상 충돌 실린더 표면 사이 간격이 이 값 이하가 되면 유도를 끝낸다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Aim Guide", meta=(ClampMin="0", Units="cm"))
	float EndGuideDistance = 30.0f;

	/** 캐릭터 정면과 대상 방향의 각도가 이 값을 넘으면(대상을 지나침) 유도를 끝낸다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Aim Guide", meta=(ClampMin="0", ClampMax="180", Units="deg"))
	float EndGuideAngle = 90.0f;

	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		float TotalDuration, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
};
