#pragma once

#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "GameplayTagContainer.h"
#include "TerAttackTraceTypes.h"
#include "TerAnimNotifyState_AttackTrace.generated.h"

class UTerAttackTraceComponent;
class UTerAttackTraceData;
class UMaterialInterface;

UCLASS(meta=(DisplayName="Ter Attack Trace"))
class TERGAME_API UTerAnimNotifyState_AttackTrace : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	UTerAnimNotifyState_AttackTrace();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Trace")
	TObjectPtr<UTerAttackTraceData> TraceData;

	// Empty uses the weapon default. Ignored when the animation has a Ter Weapon Scar state.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Trace|Scar")
	TObjectPtr<UMaterialInterface> ScarMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Trace|Combat", meta=(ClampMin="0.0", ToolTip="Multiplies the attack motion's outgoing Health and Poise damage for this trace interval."))
	float DamageMultiplier = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Trace|Combat", meta=(ClampMin="0.0", ClampMax="1.0", ToolTip="Incoming Poise damage multiplier during this trace interval. The lowest active multiplier applies."))
	float PoiseMultiplier = 1.0f;

	/** Empty or unsupported = inherit the attack motion stage. Explicit Reaction.None suppresses the reaction. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Trace|Combat", meta=(Categories="Ter.Combat.Reaction"))
	FGameplayTag ReactionStageOverride;

	/** 이 판정 구간의 히트스톱입니다. Use Attack Setting이면 공격 모션 DA의 Hit Stop을 따릅니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Trace|Combat")
	ETerHitStopOverride HitStopOverride = ETerHitStopOverride::UseAttack;

	// Offsets are relative to each weapon socket's local transform.
	UPROPERTY(EditAnywhere, Category="Attack Trace|Offsets", meta=(Units="cm"))
	FVector BaseOffset = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, Category="Attack Trace|Offsets", meta=(Units="cm"))
	FVector TipOffset = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, Category="Attack Trace|Preview")
	FName PreviewAttachSocket = TEXT("weapon_rSocket");

	UPROPERTY(EditAnywhere, Category="Attack Trace|Debug")
	FTerAttackTraceDebugSettings DebugSettings;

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
	UTerAttackTraceComponent* FindTraceComponent(USkeletalMeshComponent* MeshComp) const;
};
