#pragma once

#include "Animation/AnimNotifies/AnimNotify.h"
#include "GameplayTagContainer.h"
#include "TerBossAnimNotify.generated.h"

// 원본 애니메이션을 복제한 뒤 이 Notify를 추가한다. 공유 Notify에는 개체 상태를 저장하지 않는다.
UCLASS(meta=(DisplayName="Boss Gameplay Event"))
class TERGAME_API UBossAnimNotify : public UAnimNotify
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Boss")
	FGameplayTag EventTag;

	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
};
