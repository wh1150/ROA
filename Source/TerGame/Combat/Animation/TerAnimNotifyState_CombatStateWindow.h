#pragma once

#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "GameplayTagContainer.h"
#include "Misc/Guid.h"
#include "TerAnimNotifyState_CombatStateWindow.generated.h"

/** Opens a UTerCombatComponent state window for exactly this animation window. */
UCLASS(Abstract)
class TERGAME_API UTerAnimNotifyState_CombatStateWindow : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	virtual void NotifyBegin(
		USkeletalMeshComponent* MeshComp,
		UAnimSequenceBase* Animation,
		float TotalDuration,
		const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyEnd(
		USkeletalMeshComponent* MeshComp,
		UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;

protected:
	virtual FGameplayTag GetStateTag() const PURE_VIRTUAL(UTerAnimNotifyState_CombatStateWindow::GetStateTag, return FGameplayTag(););

private:
	TMap<TWeakObjectPtr<USkeletalMeshComponent>, FGuid> ActiveHandles;
};

/** Legacy montage notify retained for existing assets. Perfect Guard windows now come from input. */
UCLASS(meta=(DisplayName="Ter Perfect Guard Window"))
class TERGAME_API UTerAnimNotifyState_PerfectGuardWindow : public UTerAnimNotifyState_CombatStateWindow
{
	GENERATED_BODY()

protected:
	virtual FGameplayTag GetStateTag() const override;
};

/** Legacy guard recovery notify, scheduled for removal. */
UCLASS(meta=(DisplayName="Ter Guard Recovery (Deprecated)",
	ToolTip="Deprecated: Guard recovery no longer uses this notify. Remove it from montages."))
class TERGAME_API UTerAnimNotifyState_GuardRecovery : public UTerAnimNotifyState_CombatStateWindow
{
	GENERATED_BODY()

protected:
	virtual FGameplayTag GetStateTag() const override;
};
