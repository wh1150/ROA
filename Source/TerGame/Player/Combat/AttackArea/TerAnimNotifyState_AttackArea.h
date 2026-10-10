#pragma once

#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "Engine/EngineTypes.h"
#include "TerAnimNotifyState_AttackArea.generated.h"

UENUM(BlueprintType)
enum class ETerAttackAreaShape : uint8
{
	Sphere,
	Box
};

UCLASS(meta=(DisplayName="Ter Attack Area"))
class TERGAME_API UTerAnimNotifyState_AttackArea : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	UTerAnimNotifyState_AttackArea();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Area")
	ETerAttackAreaShape Shape = ETerAttackAreaShape::Sphere;

	// Empty uses the character mesh transform; otherwise use a character socket or bone.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Area")
	FName SocketName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Area", meta=(Units="cm"))
	FVector LocalOffset = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Area", meta=(ClampMin="0.1", Units="cm", EditCondition="Shape == ETerAttackAreaShape::Sphere", EditConditionHides))
	float Radius = 100.0f;

	// Full dimensions, rather than half extents.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Area", meta=(ClampMin="0.1", Units="cm", EditCondition="Shape == ETerAttackAreaShape::Box", EditConditionHides))
	FVector BoxSize = FVector(200.0f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Area", meta=(EditCondition="Shape == ETerAttackAreaShape::Box", EditConditionHides))
	FRotator LocalRotation = FRotator::ZeroRotator;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Area")
	TEnumAsByte<ECollisionChannel> CollisionChannel = ECC_Visibility;

	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		float TotalDuration, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		float FrameDeltaTime, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
	virtual FString GetNotifyName_Implementation() const override;

#if WITH_EDITOR
	virtual void DrawInEditor(FPrimitiveDrawInterface* PDI, USkeletalMeshComponent* MeshComp,
		const UAnimSequenceBase* Animation, const FAnimNotifyEvent& NotifyEvent) const override;
#endif

private:
	bool GetAreaTransform(USkeletalMeshComponent* MeshComp, FTransform& OutTransform) const;
};
