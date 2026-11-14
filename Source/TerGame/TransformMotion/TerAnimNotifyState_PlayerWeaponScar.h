#pragma once

#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "TerAnimNotifyState_PlayerWeaponScar.generated.h"

class UMaterialInterface;
class USceneComponent;
class UTerWeaponScarComponent;

UCLASS(meta=(DisplayName="Ter Weapon Scar"))
class TERGAME_API UTerAnimNotifyState_PlayerWeaponScar : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	UTerAnimNotifyState_PlayerWeaponScar();

	// Empty uses the current weapon's default MI. This state replaces attack scars in its animation.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Scar")
	TObjectPtr<UMaterialInterface> ScarMaterial;

	// Uses the attack notify's scar correction (straight line + wall receiver filter) instead of raw contacts.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Scar")
	bool bDirectionCorrection = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Scar", AdvancedDisplay)
	FName TipSocket = TEXT("Blade_Tip");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Scar", AdvancedDisplay, meta=(Units="cm"))
	FVector TipOffset = FVector::ZeroVector;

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
	UTerWeaponScarComponent* FindScarComponent(USkeletalMeshComponent* MeshComp, USceneComponent*& WeaponMesh) const;
};
