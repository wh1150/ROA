#pragma once

#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "TerAnimNotifyState_ComboInput.generated.h"

// Retained so existing Montages containing the previous reservation notify can still load.
UCLASS(meta=(DisplayName="Ter Combo Input Window (Legacy)"))
class TERGAME_API UTerAnimNotifyState_ComboInput : public UAnimNotifyState
{
	GENERATED_BODY()
};
