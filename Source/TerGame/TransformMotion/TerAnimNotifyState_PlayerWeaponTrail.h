#pragma once

#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "TerAnimNotifyState_PlayerWeaponTrail.generated.h"

class UNiagaraSystem;
class ATerPresentationActor;

UCLASS(meta=(DisplayName="Ter Weapon Trail"))
class TERGAME_API UTerAnimNotifyState_PlayerWeaponTrail : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	UTerAnimNotifyState_PlayerWeaponTrail();

	/** Unset uses the weapon's TrailSystem. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Trail")
	TObjectPtr<UNiagaraSystem> OverrideSystem;

#if WITH_EDITORONLY_DATA
	/** Preview uses this weapon's mesh and TrailComponent settings. */
	UPROPERTY(EditAnywhere, Category="Trail|Preview")
	TSubclassOf<ATerPresentationActor> PreviewWeaponClass;

	UPROPERTY(EditAnywhere, Category="Trail|Preview")
	FName PreviewAttachSocket = TEXT("weapon_rSocket");
#endif

	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		float TotalDuration, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		float FrameDeltaTime, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
	virtual void BranchingPointNotifyBegin(FBranchingPointNotifyPayload& Payload) override;
	virtual void BranchingPointNotifyTick(FBranchingPointNotifyPayload& Payload, float FrameDeltaTime) override;
	virtual void BranchingPointNotifyEnd(FBranchingPointNotifyPayload& Payload) override;
	virtual FString GetNotifyName_Implementation() const override;

};
