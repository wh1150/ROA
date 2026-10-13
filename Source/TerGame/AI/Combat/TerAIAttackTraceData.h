#pragma once

#include "Engine/DataAsset.h"
#include "Engine/EngineTypes.h"
#include "Physics/TerPhysics.h"
#include "TerAIAttackTraceData.generated.h"

UENUM(BlueprintType)
enum class EAIAttackTraceShape : uint8 { Sphere, Box };

USTRUCT(BlueprintType)
struct TERGAME_API FAIAttackTracePart
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Attack Trace")
	EAIAttackTraceShape Shape = EAIAttackTraceShape::Sphere;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Attack Trace")
	FName BaseSocket = TEXT("hand_r");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Attack Trace", meta=(EditCondition="Shape == EAIAttackTraceShape::Sphere && SampleCount > 1", EditConditionHides))
	FName TipSocket = TEXT("hand_r");

	// One sample uses BaseSocket. Each part is independent; empty space between parts is not traced.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Attack Trace", meta=(ClampMin="1", ClampMax="32", EditCondition="Shape == EAIAttackTraceShape::Sphere", EditConditionHides))
	int32 SampleCount = 1;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Attack Trace", meta=(ClampMin="0.1", Units="cm", EditCondition="Shape == EAIAttackTraceShape::Sphere", EditConditionHides))
	float TraceRadius = 10.0f;

	// Offsets use the socket's local transform. Shape dimensions are world-space cm.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Attack Trace", meta=(Units="cm"))
	FVector BaseOffset = FVector::ZeroVector;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Attack Trace", meta=(Units="cm", EditCondition="Shape == EAIAttackTraceShape::Sphere && SampleCount > 1", EditConditionHides))
	FVector TipOffset = FVector::ZeroVector;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Attack Trace", meta=(ClampMin="0.1", Units="cm", EditCondition="Shape == EAIAttackTraceShape::Box", EditConditionHides))
	FVector BoxHalfExtent = FVector(30.0f);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Attack Trace", meta=(EditCondition="Shape == EAIAttackTraceShape::Box", EditConditionHides))
	FRotator BoxRotation = FRotator::ZeroRotator;

	bool IsConfigurationValid() const;
	int32 GetQueryCount() const { return Shape == EAIAttackTraceShape::Box ? 1 : SampleCount; }
};

UCLASS(BlueprintType)
class TERGAME_API UAIAttackTraceData : public UDataAsset
{
	GENERATED_BODY()

public:
	// None uses the mesh supplied by SetTraceMesh.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Attack Trace")
	FName MeshComponentName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Attack Trace", meta=(TitleProperty="BaseSocket", ToolTip="Independent attack parts. All parts share one hit per target and the same guard policy."))
	TArray<FAIAttackTracePart> Parts;

	// Retained only to migrate existing single-part assets without changing their serialized names.
	UPROPERTY()
	FName BaseSocket = TEXT("hand_r");

	UPROPERTY()
	FName TipSocket = TEXT("hand_r");

	UPROPERTY()
	int32 SampleCount = 1;

	UPROPERTY()
	float TraceRadius = 10.0f;

	// Retained for assets serialized before attack traces moved to the EnemyAttack profile.
	UPROPERTY(BlueprintReadOnly, Category="Attack Trace", meta=(DeprecatedProperty, DeprecationMessage="Attack traces use the EnemyAttack collision profile."))
	TEnumAsByte<ECollisionChannel> TraceChannel = TerTraceChannel::Combat;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Attack Trace")
	bool bCanBeGuarded = true;

	bool IsTraceConfigurationValid() const;
	virtual void PostLoad() override;
	virtual void PreSave(FObjectPreSaveContext SaveContext) override;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif

private:
	UPROPERTY()
	int32 ProfileVersion = 0;
};
