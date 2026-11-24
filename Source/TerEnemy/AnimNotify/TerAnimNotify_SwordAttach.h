#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "TerAnimNotify_SwordAttach.generated.h"

/* 칼 Walker 의 칼 메시를 손 소켓 또는 검집 소켓으로 옮긴다. 발도는 칼이 검집을 떠나기 직전, 납도는 칼이 다 꽂힌 직후에 둔다. */
UCLASS(meta = (DisplayName = "Sword Attach"))
class TERENEMY_API UTerAnimNotify_SwordAttach : public UAnimNotify
{
	GENERATED_BODY()

public:
	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
	virtual FString GetNotifyName_Implementation() const override;

	/* true: 손 소켓(발도), false: 검집 소켓(납도) */
	UPROPERTY(EditAnywhere, Category = "Sword")
	bool bAttachToHand = true;
};
