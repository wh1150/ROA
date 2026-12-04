#pragma once

#include "Kismet/BlueprintFunctionLibrary.h"
#include "TerAnimSlotLayerLibrary.generated.h"

class UAnimBlueprint;
class UBlueprint;

// 시네마틱 에셋 생성용 에디터 유틸리티 (ue_bridge/ue_make_cine_ellie.py에서 호출). Python에서 할 수 없는 부분만 C++로 둔다.
// AnimBP의 최종 포즈 앞에 시퀀서/몽타주용 상·하체 슬롯 레이어를 끼워 넣는다. (애님 그래프 노드는 Python에서 만들 수 없다.)
UCLASS()
class UTerAnimSlotLayerLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	// [기존 포즈] -> Slot(DefaultSlot) -> 캐시 -> Layered Blend Per Bone(Base=캐시, Blend=Slot(UpperSlot, 캐시), BlendBone 이상) -> Output.
	// 스켈레톤(슬롯 그룹)은 수정하지 않는다. 이미 UpperSlot 노드가 있으면 아무것도 하지 않는다.
	UFUNCTION(BlueprintCallable, Category="Ter|Animation", meta=(DevelopmentOnly))
	static FString AddUpperBodySlotLayer(UAnimBlueprint* AnimBlueprint, FName UpperSlot = TEXT("UpperBody"), FName BlendBone = TEXT("spine_01"), bool bMeshSpaceRotationBlend = true);

	// 블루프린트 컴포넌트(SCS 노드)의 부착 소켓을 설정한다. (SCS_Node::AttachToName은 Python에 노출되지 않는다.)
	UFUNCTION(BlueprintCallable, Category="Ter|Animation", meta=(DevelopmentOnly))
	static bool SetBlueprintComponentSocket(UBlueprint* Blueprint, FName ComponentName, FName SocketName);
};
