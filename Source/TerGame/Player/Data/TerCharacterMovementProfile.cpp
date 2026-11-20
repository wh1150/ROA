#include "Player/Data/TerCharacterMovementProfile.h"

#include "Curves/CurveFloat.h"
#include "NiagaraSystem.h"
#include "UObject/ConstructorHelpers.h"
#include "VFX/TerAfterimagePreset.h"

const FTerDirectionalSpeeds UTerCharacterMovementProfile::WalkAnimSpeeds(200.0f, 180.0f, 150.0f);
const FTerDirectionalSpeeds UTerCharacterMovementProfile::RunAnimSpeeds(500.0f, 350.0f, 300.0f);
const FTerDirectionalSpeeds UTerCharacterMovementProfile::SprintAnimSpeeds(700.0f, 700.0f, 700.0f);
const FTerDirectionalSpeeds UTerCharacterMovementProfile::CrouchAnimSpeeds(225.0f, 200.0f, 180.0f);

UTerCharacterMovementProfile::UTerCharacterMovementProfile()
{
	FRichCurveKey RiseStart(0.0f, 0.0f, 2.0f, 2.0f, RCIM_Cubic);
	FRichCurveKey RiseEnd(1.0f, 1.0f, 0.0f, 0.0f, RCIM_Cubic);
	RiseStart.TangentMode = RCTM_User;
	RiseEnd.TangentMode = RCTM_User;
	JumpAttackRiseCurve.GetRichCurve()->SetKeys({RiseStart, RiseEnd});

	FRichCurve* JustDodgeCurve = JustDodgeSlowMotionCurve.GetRichCurve();
	JustDodgeCurve->AddKey(0.0f, 0.2f);
	JustDodgeCurve->AddKey(0.4f, 0.2f);
	JustDodgeCurve->AddKey(1.0f, 1.0f);

	static ConstructorHelpers::FObjectFinder<UCurveFloat> StrafeSpeedCurve(
		TEXT("/Game/GASP/Blueprints/Data/Curve_StrafeSpeedMap.Curve_StrafeSpeedMap"));
	StrafeSpeedMapCurve = StrafeSpeedCurve.Object;
}

void UTerCharacterMovementProfile::PostLoad()
{
	Super::PostLoad();
	RefreshAnimSpeedMatchPreview();
}

#if WITH_EDITOR
void UTerCharacterMovementProfile::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);
	RefreshAnimSpeedMatchPreview();
}
#endif

FTerAnimSpeedMatch UTerCharacterMovementProfile::CalculateAnimSpeedMatch(float MoveSpeed, float AnimSpeed) const
{
	if (MoveSpeed <= UE_KINDA_SMALL_NUMBER || AnimSpeed <= UE_KINDA_SMALL_NUMBER)
	{
		return FTerAnimSpeedMatch();
	}
	// 보폭은 다리 한계(MaxStrideScale)까지 쓰고 나머지는 재생 속도로 보정합니다. 느려지는 경우에는 재생 속도로만 보정합니다.
	const float SpeedRatio = MoveSpeed / AnimSpeed;
	const float StrideScale = SpeedRatio > 1.0f ? FMath::Min(SpeedRatio, FMath::Max(MaxStrideScale, 1.0f)) : 1.0f;
	return FTerAnimSpeedMatch(SpeedRatio, StrideScale, MaxPlayRateMultiplier);
}

void UTerCharacterMovementProfile::RefreshAnimSpeedMatchPreview()
{
	AnimSpeedMatchPreview.Reset();
	const auto AddRow = [this](const TCHAR* Label, float MoveSpeed, float AnimSpeed)
	{
		FTerAnimSpeedMatchPreview& Row = AnimSpeedMatchPreview.AddDefaulted_GetRef();
		Row.Label = Label;
		Row.MoveSpeed = MoveSpeed;
		Row.AnimSpeed = AnimSpeed;
		Row.Match = CalculateAnimSpeedMatch(MoveSpeed, AnimSpeed);
	};

	AddRow(TEXT("Run Forward"), RunSpeeds.ForwardSpeed, RunAnimSpeeds.ForwardSpeed);
	AddRow(TEXT("Run Side"), RunSpeeds.SideSpeed, RunAnimSpeeds.SideSpeed);
	AddRow(TEXT("Run Backward"), RunSpeeds.BackwardSpeed, RunAnimSpeeds.BackwardSpeed);
	AddRow(TEXT("Sprint Forward"), SprintSpeeds.ForwardSpeed, SprintAnimSpeeds.ForwardSpeed);
	AddRow(TEXT("Walk Forward"), WalkSpeeds.ForwardSpeed, WalkAnimSpeeds.ForwardSpeed);
	AddRow(TEXT("Walk Side"), WalkSpeeds.SideSpeed, WalkAnimSpeeds.SideSpeed);
	AddRow(TEXT("Walk Backward"), WalkSpeeds.BackwardSpeed, WalkAnimSpeeds.BackwardSpeed);
	AddRow(TEXT("Crouch Forward"), CrouchSpeeds.ForwardSpeed, CrouchAnimSpeeds.ForwardSpeed);
}

FTerAfterimageSettings UTerCharacterMovementProfile::GetDashAfterimageSettings() const
{
	if (DashAfterimagePreset)
	{
		return DashAfterimagePreset->Settings;
	}
	FTerAfterimageSettings Settings;
	Settings.Type = DashAfterimageType;
	Settings.SpawnTiming = DashAfterimageSpawnTiming;
	Settings.LifetimeTiming = DashAfterimageLifetimeTiming;
	Settings.DissolveNiagara = DashAfterimageDissolveNiagara;
	Settings.DissolveStartTime = DashAfterimageDissolveStartTime;
	return Settings;
}
