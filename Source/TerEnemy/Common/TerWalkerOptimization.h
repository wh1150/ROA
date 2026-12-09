#pragma once

#include "CoreMinimal.h"

/**
 * 워커 성능 개선 전후 측정용 토글. 콘솔 변수 ter.Walker.Optimization (1 = 개선 적용, 0 = 개선 전 동작).
 * BeginPlay에서 읽는 항목(무기 충돌)은 레벨/PIE를 다시 시작해야 반영된다.
 */
namespace TerWalkerOptimization
{
	TERENEMY_API bool IsEnabled();
}
