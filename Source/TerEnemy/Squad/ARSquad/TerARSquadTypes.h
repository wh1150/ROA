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

struct FTerARFireOrder
{
	bool bPerfectDesignated = false; // 정책이 필중을 지정했는지 여부
	ETerARFireType FireType = ETerARFireType::Normal;
	float Accuracy = 0.f;
};

// 사격이 끝난 뒤 GA가 보고하는 결과
struct FTerARFireResult
{
	bool bCompleted = false; // 사격 취소·중단이면 false
	ETerARFireType FireType = ETerARFireType::Normal;
	int32 Hits = 0; // C안용, A안은 안 씀
};