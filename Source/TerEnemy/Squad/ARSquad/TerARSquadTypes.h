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
};

// 사격이 끝난 뒤 GA가 보고하는 결과
struct FTerARFireResult
{
	bool bCompleted = false; // 사격 취소·중단이면 false
	ETerARFireType FireType = ETerARFireType::None;
	int32 Hits = 0; // C안용, A안은 안 씀
};