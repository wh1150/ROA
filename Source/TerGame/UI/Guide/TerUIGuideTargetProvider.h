#pragma once

#include "UObject/Interface.h"
#include "TerUIGuideTargetProvider.generated.h"

class UWidget;

UINTERFACE(MinimalAPI, meta=(CannotImplementInterfaceInBlueprint))
class UTerUIGuideTargetProvider : public UInterface
{
	GENERATED_BODY()
};

/**
 * 가이드가 붙을 런타임 생성 위젯을 ID로 돌려주는 화면. WBP 이름 경로보다 먼저 묻는다.
 * 예: 스킬 화면은 스킬 태그 이름으로 노드 위젯을 찾는다.
 */
class TERGAME_API ITerUIGuideTargetProvider
{
	GENERATED_BODY()

public:
	virtual UWidget* FindGuideTarget(FName TargetId) const = 0;
};
