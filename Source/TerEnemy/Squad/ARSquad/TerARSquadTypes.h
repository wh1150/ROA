#pragma once

#include "CoreMinimal.h"
#include "TerARSquadTypes.generated.h"

UENUM() 
enum class ETerARFireType : uint8 {
	None,
	Normal, 
	Focused, 
	Perfect
};

// 정책이 정한 사격 지시. FireType은 사격 동작, Accuracy는 탄 1발의 명중 확률(0~1)이다.
struct FTerARFireOrder
{
	ETerARFireType FireType = ETerARFireType::None;
	float Accuracy = 0.f;
	// 이 공격의 Strafe 최대 시간(초). 음수면 제한 없음(기본 Strafe 시간 사용). B안에서 사격권을 받은 개체가 바로 쏘게 할 때 쓴다.
	float MaxStrafeDuration = -1.f;
};

// 사격이 끝난 뒤 GA가 보고하는 결과
struct FTerARFireResult
{
	bool bCompleted = false; // 사격 취소·중단이면 false
	ETerARFireType FireType = ETerARFireType::None;
	int32 Hits = 0; // C안용, A안은 안 씀
};