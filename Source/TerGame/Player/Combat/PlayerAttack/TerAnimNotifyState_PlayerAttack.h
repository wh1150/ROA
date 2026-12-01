#pragma once

#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "GameplayTagContainer.h"
#include "TerPlayerAttackTypes.h"
#include "VFX/Hit/TerHitVFXTypes.h"
#include "TerAnimNotifyState_PlayerAttack.generated.h"

class UTerPlayerAttackComponent;
class UTerAttackTraceData;
class UMaterialInterface;

UCLASS(meta=(DisplayName="Ter Player Attack"))
class TERGAME_API UTerAnimNotifyState_PlayerAttack : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	UTerAnimNotifyState_PlayerAttack();

	/** 이 공격 판정 구간에서 사용할 타격 효과 설정입니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Player Attack|VFX", meta=(ToolTip="무기 기본 DA, 오버라이드 DA, 직접 입력 중 효과 설정 방식을 선택합니다. 직접 입력한 묶음의 빈 필드는 DA에서 보충하지 않습니다."))
	FTerHitVFXRequest HitVFX;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Player Attack", meta=(ToolTip="공격 판정 형태입니다. WeaponTrace는 검의 이동 궤적을, Box와 Sphere는 애니메이션 메시 기준의 범위를 사용합니다."))
	ETerPlayerAttackShape Shape = ETerPlayerAttackShape::WeaponTrace;

	/** 애니메이션 메시 기준 범위 위치, 회전, 크기 배율입니다. 구간 동안 메시를 따라갑니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Player Attack|Area", meta=(ToolTip="애니메이션 메시 기준 공격 범위의 위치, 회전, 크기 배율입니다. 판정 구간 동안 메시를 따라갑니다.", EditCondition="Shape != ETerPlayerAttackShape::WeaponTrace", EditConditionHides))
	FTransform AreaTransform = FTransform::Identity;

	/** 박스의 전체 크기입니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Player Attack|Area", meta=(ToolTip="박스 판정의 축별 전체 크기입니다. 단위는 cm이며, 범위 변환의 크기 배율이 추가로 적용됩니다.", ClampMin="0.1", Units="cm", EditCondition="Shape == ETerPlayerAttackShape::Box", EditConditionHides))
	FVector BoxSize = FVector(200.0f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Player Attack|Area", meta=(ToolTip="구체 판정의 반지름입니다. 단위는 cm이며, 범위 변환의 가장 큰 축 배율이 추가로 적용됩니다.", ClampMin="0.1", Units="cm", EditCondition="Shape == ETerPlayerAttackShape::Sphere", EditConditionHides))
	float SphereRadius = 100.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Player Attack|Weapon Trace", meta=(ToolTip="검 궤적 판정에 사용할 데이터 에셋입니다. 무기의 시작·끝 소켓, 검을 따라 배치할 샘플 수와 판정 반지름을 설정합니다.", EditCondition="Shape == ETerPlayerAttackShape::WeaponTrace", EditConditionHides))
	TObjectPtr<UTerAttackTraceData> TraceData;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Player Attack|Scar", meta=(ToolTip="이 공격 구간의 무기 자국에 사용할 머티리얼입니다. 비워 두면 무기 기본값을 사용하며, 애니메이션에 Ter Weapon Scar 상태가 있으면 이 설정은 무시됩니다."))
	TObjectPtr<UMaterialInterface> ScarMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Player Attack|Combat", meta=(ClampMin="0.0", ToolTip="이 판정 구간에서 공격 모션의 체력 피해와 강인도 피해에 곱할 배율입니다. 1이면 원래 값을 사용합니다."))
	float DamageMultiplier = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Player Attack|Combat", meta=(ClampMin="0.0", ClampMax="1.0", ToolTip="이 판정 구간에서 자신이 받는 강인도 피해에 곱할 배율입니다. 0이면 강인도 피해를 받지 않고, 1이면 감소시키지 않습니다. 여러 설정이 겹치면 가장 낮은 배율을 적용합니다."))
	float PoiseMultiplier = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Player Attack|Combat", meta=(ToolTip="이 판정 구간의 피격 반응 단계를 덮어씁니다. 비어 있거나 지원하지 않는 태그이면 공격 모션 설정을 따릅니다. Reaction.None을 지정하면 피격 반응을 억제합니다.", Categories="Ter.Combat.Reaction"))
	FGameplayTag ReactionStageOverride;

	/** 이 판정 구간의 히트스톱입니다. Use Attack Setting이면 공격 모션 DA의 Hit Stop을 따릅니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Player Attack|Combat", meta=(ToolTip="이 판정 구간의 히트스톱 적용 여부입니다. Use Attack Setting이면 공격 모션 데이터 에셋의 Hit Stop 설정을 따릅니다."))
	ETerHitStopOverride HitStopOverride = ETerHitStopOverride::UseAttack;

	UPROPERTY(EditAnywhere, Category="Player Attack|Weapon Trace|Offsets", meta=(ToolTip="검 시작 소켓의 로컬 좌표계 기준 판정 위치 보정값입니다. 단위는 cm입니다.", Units="cm", EditCondition="Shape == ETerPlayerAttackShape::WeaponTrace", EditConditionHides))
	FVector BaseOffset = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, Category="Player Attack|Weapon Trace|Offsets", meta=(ToolTip="검 끝 소켓의 로컬 좌표계 기준 판정 위치 보정값입니다. 단위는 cm입니다.", Units="cm", EditCondition="Shape == ETerPlayerAttackShape::WeaponTrace", EditConditionHides))
	FVector TipOffset = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, Category="Player Attack|Weapon Trace|Preview", meta=(ToolTip="애니메이션 에디터 미리보기에서 무기를 찾을 부착 소켓 이름입니다.", EditCondition="Shape == ETerPlayerAttackShape::WeaponTrace", EditConditionHides))
	FName PreviewAttachSocket = TEXT("weapon_rSocket");

	UPROPERTY(EditAnywhere, Category="Player Attack|Debug", meta=(ToolTip="공격 판정의 디버그 표시 여부와 표면 표시 상세도를 설정합니다."))
	FTerPlayerAttackDebugSettings DebugSettings;

	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		float TotalDuration, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		float FrameDeltaTime, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
	virtual void BranchingPointNotifyBegin(FBranchingPointNotifyPayload& Payload) override;
	virtual void BranchingPointNotifyTick(FBranchingPointNotifyPayload& Payload, float FrameDeltaTime) override;
	virtual void BranchingPointNotifyEnd(FBranchingPointNotifyPayload& Payload) override;

private:
	UTerPlayerAttackComponent* FindTraceComponent(USkeletalMeshComponent* MeshComp) const;
};
