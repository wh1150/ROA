#pragma once

#include "Animation/AnimNotifies/AnimNotify.h"
#include "TerAnimNotify_PlayerWeaponStow.generated.h"

/**
 * Puts the character's Action weapon away from this point, for example near the end of a guard release motion, so it is
 * gone by the time the motion ends. Without the notify the weapon still leaves when the action ends.
 */
UCLASS(meta=(DisplayName="Ter Weapon Stow"))
class TERGAME_API UTerAnimNotify_PlayerWeaponStow : public UAnimNotify
{
	GENERATED_BODY()

public:
	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
	virtual FString GetNotifyName_Implementation() const override;
};
