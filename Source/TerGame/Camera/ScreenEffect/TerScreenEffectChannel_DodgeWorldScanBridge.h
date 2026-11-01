#pragma once

#include "Camera/ScreenEffect/TerScreenEffectChannel.h"
#include "TerScreenEffectChannel_DodgeWorldScanBridge.generated.h"

class UTerCameraModifier_DodgeWorldScan;

/** Temporary adapter until SE-R2 moves the mask session into its own channel. */
UCLASS()
class TERGAME_API UTerScreenEffectChannel_DodgeWorldScanBridge : public UTerScreenEffectChannel
{
	GENERATED_BODY()

protected:
	virtual bool Start(const FTerScreenEffectContext& Context, const FTerScreenEffectState& State) override;
	virtual void Update(const FTerScreenEffectContext& Context, const FTerScreenEffectState& State) override;
	virtual void Stop() override;

private:
	TWeakObjectPtr<UTerCameraModifier_DodgeWorldScan> Modifier;
	uint64 ModifierSerial = 0;
};
