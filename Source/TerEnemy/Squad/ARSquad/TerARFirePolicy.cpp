#include "TerARFirePolicy.h"
#include "TerARSquadSubsystem.h"
#include "TerARSquadTypes.h"

void UTerARFirePolicy::Initialize(UTerARSquadSubsystem* InSquad) { Squad = InSquad; }

// 하위 정책이 구현하지 않으면 정책이 없을 때와 같은 일반 사격
void UTerARFirePolicy::FillFireOrder(const ATerAssaultRifleWalkerCharacter* Walker, FTerARFireOrder& InOutOrder)
{
	InOutOrder.FireType = ETerARFireType::Normal;
	InOutOrder.Accuracy = 1.f;
}
