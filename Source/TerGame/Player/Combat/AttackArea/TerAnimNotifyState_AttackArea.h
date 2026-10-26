#pragma once

#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "Engine/CollisionProfile.h"
#include "Engine/EngineTypes.h"
#include "TerAttackAreaTypes.h"
#include "TerAnimNotifyState_AttackArea.generated.h"

UCLASS(meta=(DisplayName="Ter Attack Area"))
class TERGAME_API UTerAnimNotifyState_AttackArea : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	UTerAnimNotifyState_AttackArea();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Area")
	FTerAttackAreaShapeSettings AreaShape;

	/** 이 판정의 히트스톱입니다. Use Attack Setting이면 공격 쪽 설정(공격 모션 DA, 협공 패턴)을 따릅니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Area|Combat")
	ETerHitStopOverride HitStopOverride = ETerHitStopOverride::UseAttack;

	// Empty uses the character mesh transform; otherwise use a character socket or bone.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Area")
	FName SocketName;

	/** 켜면 구간 동안 판정이 소켓(본)을 따라 움직입니다. 매 틱 이전 위치에서 현재 위치까지 쓸어서 판정하므로 빠르게 움직여도 사이 구간을 놓치지 않습니다. 끄면 구간 시작 위치에 고정됩니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Area")
	bool bFollowSocket = false;

	/** 켜면 구간 동안 같은 적을 여러 번 맞힐 수 있습니다. 끄면 구간 동안 같은 적은 한 번만 맞습니다. 회전 공격처럼 판정이 오래 켜져 있을 때 사용합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Area")
	bool bRepeatHits = false;

	/** 같은 적을 다시 맞히기까지의 최소 간격입니다. 이 노티파이 안에서만 셉니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Area", meta=(ClampMin="0.05", Units="s", EditCondition="bRepeatHits", EditConditionHides))
	float RehitInterval = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Area", meta=(Units="cm"))
	FVector LocalOffset = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Area")
	TEnumAsByte<ECollisionChannel> CollisionChannel = ECC_Visibility;

	/** 판정에 사용할 콜리전 프리셋입니다. 지정하면 프리셋의 오브젝트 타입과 응답으로 판정하고 Collision Channel은 무시합니다. 비워 두면(None) Collision Channel로 판정합니다. 플레이어 공격은 PlayerAttack을 사용합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Area")
	FCollisionProfileName CollisionProfile;

	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		float TotalDuration, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		float FrameDeltaTime, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
	virtual FString GetNotifyName_Implementation() const override;
	virtual void Serialize(FArchive& Ar) override;

#if WITH_EDITOR
	virtual void DrawInEditor(FPrimitiveDrawInterface* PDI, USkeletalMeshComponent* MeshComp,
		const UAnimSequenceBase* Animation, const FAnimNotifyEvent& NotifyEvent) const override;
#endif

private:
	bool GetAreaTransform(USkeletalMeshComponent* MeshComp, FTransform& OutTransform) const;

	// Serialized only to load notifies authored before AreaShape.
	UPROPERTY()
	ETerAttackAreaShape Shape = ETerAttackAreaShape::Sphere;
	UPROPERTY()
	float Radius = 100.0f;
	UPROPERTY()
	FVector BoxSize = FVector(200.0f);
	UPROPERTY()
	FRotator LocalRotation = FRotator::ZeroRotator;
};
