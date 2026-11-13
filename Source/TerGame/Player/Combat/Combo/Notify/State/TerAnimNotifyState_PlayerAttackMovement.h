#pragma once

#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "TerAnimNotifyState_PlayerAttackMovement.generated.h"

UENUM(BlueprintType)
enum class ETerAttackMovementType : uint8
{
	Airborne,
	Move
};

UCLASS(meta=(DisplayName="Ter Attack Movement"))
class TERGAME_API UTerAnimNotifyState_PlayerAttackMovement : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	UTerAnimNotifyState_PlayerAttackMovement();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Movement")
	ETerAttackMovementType MovementType = ETerAttackMovementType::Airborne;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Movement",
		meta=(Units="cm", EditCondition="MovementType == ETerAttackMovementType::Move", EditConditionHides,
			ToolTip="Local movement offset in cm: X forward/backward, Y right/left."))
	FVector2D MoveOffset = FVector2D::ZeroVector;

	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		float TotalDuration, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
};
