#include "Camera/ScreenEffect/TerScreenEffectChannel_DodgeWorldScanBridge.h"

#include "Camera/Modifier/TerCameraModifier_DodgeWorldScan.h"
#include "Camera/ScreenEffect/TerScreenEffectRuntime.h"
#include "Camera/ScreenEffect/TerScreenEffectSpecialized.h"

bool UTerScreenEffectChannel_DodgeWorldScanBridge::Start(const FTerScreenEffectContext& Context,
	const FTerScreenEffectState& State)
{
	const UTerScreenEffectDodgeWorldScan* Definition = CastChecked<UTerScreenEffectDodgeWorldScan>(State.Definition);
	UTerCameraModifier_DodgeWorldScan* Scan = Context.GetLegacyWorldScan();
	if (!Scan)
	{
		return false;
	}

	Scan->Play(Context.GetTargetPawn(), Definition->Settings);
	if (!Scan->Material || !Scan->PlayerPawn.IsValid())
	{
		return false;
	}
	Modifier = Scan;
	ModifierSerial = Scan->ScreenEffectSerial;
	return true;
}

void UTerScreenEffectChannel_DodgeWorldScanBridge::Update(const FTerScreenEffectContext& Context,
	const FTerScreenEffectState& State)
{
	UTerCameraModifier_DodgeWorldScan* Scan = Modifier.Get();
	if (!Scan || Scan->ScreenEffectSerial != ModifierSerial)
	{
		return;
	}

	const UTerScreenEffectDodgeWorldScan* Definition = CastChecked<UTerScreenEffectDodgeWorldScan>(State.Definition);
	Scan->bScreenEffectDriven = true;
	Scan->Settings = Definition->Settings;
	Scan->ScreenEffectAge = State.Sample * Definition->Settings.GetDuration();
	Scan->ScreenEffectWeight = Definition->GetOutputWeight(Context, State);
}

void UTerScreenEffectChannel_DodgeWorldScanBridge::Stop()
{
	UTerCameraModifier_DodgeWorldScan* Scan = Modifier.Get();
	if (Scan && Scan->ScreenEffectSerial == ModifierSerial)
	{
		Scan->Stop();
	}
	Modifier.Reset();
	ModifierSerial = 0;
}
