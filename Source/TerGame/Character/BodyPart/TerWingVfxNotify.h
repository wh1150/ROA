#pragma once

#include "Animation/AnimNotifies/AnimNotify.h"
#include "GameplayTagContainer.h"
#include "TerWingVfxNotify.generated.h"

/**
 * 날개 VFX 노티파이(사용자 2026-12-02): VFX 태그의 효과를 날개 블레이드(Wing Fx Point)마다 만든다. 효과는 MotionData의 Vfx 표에서 고른다.
 * - Once.* : 한 번 나오고 스스로 끝난다(끊지 않음).
 * - Loop.* : 노티파이가 실행될 때의 상태(적용 규칙)를 벗어나면 끈다. Stop With Montage면 몽타주가 끝나거나 끊길 때도 끈다
 *   (적용 규칙이 없으면 항상 몽타주와 함께 끔). 몽타주 차단 규칙(가드·피격 등)이 오면 끈다.
 * - Off : 켜진 날개 VFX(Loop·Once)를 파티클까지 바로 모두 없앤다. 몽타주가 아닌 상태 머신 클립(예: 접힘)에도 달 수 있다.
 * 에디터 미리보기(Persona, 날개 액터 없음): MotionData의 Preview Wing Actor BP에서 Fx Point가 붙은 뼈·오프셋을 읽어 미리보기 메시에
 * 직접 효과를 만든다(게임과 같은 위치·효과). 미리보기의 Loop는 애니메이션이 끝나는 시점에 끈다.
 */
UCLASS(meta=(DisplayName="Ter Wing VFX"))
class TERGAME_API UTerWingVfxNotify : public UAnimNotify
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Wing", meta=(Categories="Ter.BodyParts.Wing.VFX", ToolTip="재생할 날개 VFX 태그입니다(MotionData Vfx 표에서 효과를 찾음). Once.* 는 한 번, Loop.* 는 상태를 벗어날 때까지 유지합니다. Off는 켜진 날개 VFX를 파티클까지 바로 모두 없앱니다."))
	FGameplayTag VfxTag;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Wing", meta=(DisplayName="몽타주 끝나면 끄기", ToolTip="Loop 태그만: 켜면 이 몽타주가 블렌드 아웃되거나 끊길 때도 끕니다. 끄면 몽타주가 끝나도 상태(노티파이 때의 적용 규칙)가 유지되는 동안 남습니다."))
	bool bStopWithMontage = true;

	virtual FString GetNotifyName_Implementation() const override;
	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
};
