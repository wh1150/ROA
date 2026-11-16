#pragma once

#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "GameplayTagContainer.h"
#include "VFX/Hit/TerHitVFXTypes.h"
#include "TerAIAnimNotifyState_AttackTrace.generated.h"

class UAIAttackTraceComponent;
class UAIAttackTraceData;

UCLASS(meta=(DisplayName="AI Attack Trace"))
class TERGAME_API UAIAnimNotifyState_AttackTrace : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	UAIAnimNotifyState_AttackTrace();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Trace|VFX")
	FTerHitVFXRequest HitVFX;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Trace")
	TObjectPtr<UAIAttackTraceData> TraceData;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Trace")
	FName HitId;

	// 0: each actor is hit once per window. > 0: the same actor can be hit again after this many seconds,
	// for long windows that strike repeatedly (spinning attacks).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Trace", meta=(ClampMin="0", Units="s"))
	float RehitInterval = 0.0f;

	/** Overrides the attack default for this notify interval. Unspecified inherits; explicit Reaction.None suppresses the Poise reaction. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Trace", meta=(Categories="Ter.Combat.Reaction"))
	FGameplayTag ReactionStageOverride;
	// Identifies this attack for receiver-side presentation (e.g. Ter.Attack.Crunch.Punch). Empty uses defaults.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Trace", meta=(Categories="Ter.Attack"))
	FGameplayTag AttackTag;

	// Override the pattern's damage for this notify interval (e.g. an explosion inside a punch pattern). Unchecked inherits.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Trace", meta=(InlineEditConditionToggle))
	bool bOverrideDamage = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Trace", meta=(EditCondition="bOverrideDamage", ClampMin="0"))
	float DamageOverride = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Trace", meta=(InlineEditConditionToggle))
	bool bOverridePoiseDamage = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Trace", meta=(EditCondition="bOverridePoiseDamage", ClampMin="0"))
	float PoiseDamageOverride = 0.0f;

	// Legacy notify offsets are added to every part. New profiles should put offsets in Parts.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, AdvancedDisplay, Category="Attack Trace|Offsets", meta=(Units="cm"))
	FVector BaseOffset = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, AdvancedDisplay, Category="Attack Trace|Offsets", meta=(Units="cm"))
	FVector TipOffset = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Trace|Debug")
	bool bShowDebug = false;

	virtual FString GetNotifyName_Implementation() const override;
	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		float TotalDuration, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		float FrameDeltaTime, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif

private:
	UAIAttackTraceComponent* FindTraceComponent(USkeletalMeshComponent* MeshComp) const;
	void DrawPreview(USkeletalMeshComponent* MeshComp) const;
};
