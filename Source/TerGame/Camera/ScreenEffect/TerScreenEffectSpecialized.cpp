#include "Camera/ScreenEffect/TerScreenEffectSpecialized.h"

#include "Camera/ScreenEffect/TerScreenEffectRuntime.h"
#include "Camera/Modifier/TerCameraModifier_DashScreen.h"
#include "Camera/Modifier/TerCameraModifier_DodgeWorldScan.h"
#include "Camera/TerPlayerCameraManager.h"
#include "GameFramework/Pawn.h"
#include "Player/Component/TerCharacterMovementComponent.h"

UTerScreenEffectDashScreen::UTerScreenEffectDashScreen()
{
	FixedDuration = 0.35f;
	StopBlendTime = 0.0f;
}

void UTerScreenEffectDashScreen::Apply(FTerScreenEffectContext& Context, FTerScreenEffectState& State) const
{
	Context.ApplyDashScreen(*this, State);
}

void UTerScreenEffectDashScreen::GetCurves(TArray<const UCurveFloat*>& OutCurves) const
{
	OutCurves.Add(Profile.Blur.Curve);
	OutCurves.Add(Profile.Chromatic.Curve);
}

UTerScreenEffectDodgeWorldScan::UTerScreenEffectDodgeWorldScan()
{
	FixedDuration = 1.05f;
	StopBlendTime = 0.0f;
}

void UTerScreenEffectDodgeWorldScan::Apply(FTerScreenEffectContext& Context, FTerScreenEffectState& State) const
{
	Context.ApplyDodgeWorldScan(*this, State);
}

void UTerScreenEffectDodgeWorldScan::GetCurves(TArray<const UCurveFloat*>& OutCurves) const
{
	OutCurves.Add(Settings.ExpandCurve);
	OutCurves.Add(Settings.FadeOutCurve);
}

void FTerScreenEffectContext::ApplyDashScreen(const UTerScreenEffectDashScreen& Definition,
	FTerScreenEffectState& State) const
{
	UTerCameraModifier_DashScreen* Modifier = Camera ? Camera->DashScreenModifier.Get() : nullptr;
	if (!Modifier || !Playback)
	{
		return;
	}
	if (!State.bSpecializedStarted)
	{
		State.bSpecializedStarted = true;
		APawn* Target = Playback->Target.Get();
		const UTerCharacterMovementComponent* Movement = Target
			? Cast<UTerCharacterMovementComponent>(Target->GetMovementComponent()) : nullptr;
		if (!Movement)
		{
			return;
		}
		const uint64 Before = Modifier->ScreenEffectSerial;
		Modifier->Play(Target, Definition.Material, Movement->GetDashWorldDirection(),
			Definition.HorizontalEllipse, Definition.VerticalEllipse, Definition.Profile, Definition.bPerfect);
		if (Modifier->ScreenEffectSerial == Before)
		{
			ReleaseSpecialized(State);
			return;
		}
		State.SpecializedModifier = Modifier;
		State.SpecializedSerial = Modifier->ScreenEffectSerial;
	}
	if (State.SpecializedModifier.Get() != Modifier || State.SpecializedSerial != Modifier->ScreenEffectSerial)
	{
		return;
	}
	Modifier->bScreenEffectDriven = true;
	Modifier->ActiveProfile = Definition.Profile;
	Modifier->ScreenEffectAge = State.Sample * FMath::Max(Definition.Profile.Blur.Duration, Definition.Profile.Chromatic.Duration);
	Modifier->ScreenEffectWeight = Definition.GetOutputWeight(*this, State);
}

void FTerScreenEffectContext::ApplyDodgeWorldScan(const UTerScreenEffectDodgeWorldScan& Definition,
	FTerScreenEffectState& State) const
{
	UTerCameraModifier_DodgeWorldScan* Modifier = Camera ? Camera->DodgeWorldScanModifier.Get() : nullptr;
	if (!Modifier || !Playback)
	{
		return;
	}
	if (!State.bSpecializedStarted)
	{
		State.bSpecializedStarted = true;
		Modifier->Play(Playback->Target.Get(), Definition.Settings);
		if (!Modifier->Material || !Modifier->PlayerPawn.IsValid())
		{
			return;
		}
		State.SpecializedModifier = Modifier;
		State.SpecializedSerial = Modifier->ScreenEffectSerial;
	}
	if (State.SpecializedModifier.Get() != Modifier || State.SpecializedSerial != Modifier->ScreenEffectSerial)
	{
		return;
	}
	Modifier->bScreenEffectDriven = true;
	Modifier->Settings = Definition.Settings;
	Modifier->ScreenEffectAge = State.Sample * Definition.Settings.GetDuration();
	Modifier->ScreenEffectWeight = Definition.GetOutputWeight(*this, State);
}

void FTerScreenEffectContext::ReleaseSpecialized(FTerScreenEffectState& State)
{
	UCameraModifier* Modifier = State.SpecializedModifier.Get();
	const uint64 Serial = State.SpecializedSerial;
	State.SpecializedModifier.Reset();
	State.SpecializedSerial = 0;
	if (UTerCameraModifier_DashScreen* Dash = Cast<UTerCameraModifier_DashScreen>(Modifier))
	{
		if (Dash->ScreenEffectSerial == Serial)
		{
			Dash->Stop();
		}
	}
	else if (UTerCameraModifier_DodgeWorldScan* Scan = Cast<UTerCameraModifier_DodgeWorldScan>(Modifier))
	{
		if (Scan->ScreenEffectSerial == Serial)
		{
			Scan->Stop();
		}
	}
}
