#pragma once

#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "GameplayTagContainer.h"
#include "TerPlayerAttackTypes.h"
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

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Player Attack")
	ETerPlayerAttackShape Shape = ETerPlayerAttackShape::WeaponTrace;

	/** 캐릭터 기준 범위 위치, 회전, 크기 배율입니다. 구간 동안 캐릭터를 따라갑니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Player Attack|Area", meta=(EditCondition="Shape != ETerPlayerAttackShape::WeaponTrace", EditConditionHides))
	FTransform AreaTransform = FTransform::Identity;

	/** 박스의 전체 크기입니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Player Attack|Area", meta=(ClampMin="0.1", Units="cm", EditCondition="Shape == ETerPlayerAttackShape::Box", EditConditionHides))
	FVector BoxSize = FVector(200.0f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Player Attack|Area", meta=(ClampMin="0.1", Units="cm", EditCondition="Shape == ETerPlayerAttackShape::Sphere", EditConditionHides))
	float SphereRadius = 100.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Player Attack|Weapon Trace", meta=(EditCondition="Shape == ETerPlayerAttackShape::WeaponTrace", EditConditionHides))
	TObjectPtr<UTerAttackTraceData> TraceData;

	// Empty uses the weapon default. Ignored when the animation has a Ter Weapon Scar state.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Player Attack|Scar")
	TObjectPtr<UMaterialInterface> ScarMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Player Attack|Combat", meta=(ClampMin="0.0", ToolTip="Multiplies the attack motion's outgoing Health and Poise damage for this trace interval."))
	float DamageMultiplier = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Player Attack|Combat", meta=(ClampMin="0.0", ClampMax="1.0", ToolTip="Incoming Poise damage multiplier during this trace interval. The lowest active multiplier applies."))
	float PoiseMultiplier = 1.0f;

	/** Empty or unsupported = inherit the attack motion stage. Explicit Reaction.None suppresses the reaction. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Player Attack|Combat", meta=(Categories="Ter.Combat.Reaction"))
	FGameplayTag ReactionStageOverride;

	/** 이 판정 구간의 히트스톱입니다. Use Attack Setting이면 공격 모션 DA의 Hit Stop을 따릅니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Player Attack|Combat")
	ETerHitStopOverride HitStopOverride = ETerHitStopOverride::UseAttack;

	// Offsets are relative to each weapon socket's local transform.
	UPROPERTY(EditAnywhere, Category="Player Attack|Weapon Trace|Offsets", meta=(Units="cm", EditCondition="Shape == ETerPlayerAttackShape::WeaponTrace", EditConditionHides))
	FVector BaseOffset = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, Category="Player Attack|Weapon Trace|Offsets", meta=(Units="cm", EditCondition="Shape == ETerPlayerAttackShape::WeaponTrace", EditConditionHides))
	FVector TipOffset = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, Category="Player Attack|Weapon Trace|Preview", meta=(EditCondition="Shape == ETerPlayerAttackShape::WeaponTrace", EditConditionHides))
	FName PreviewAttachSocket = TEXT("weapon_rSocket");

	UPROPERTY(EditAnywhere, Category="Player Attack|Debug")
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
