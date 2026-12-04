#if WITH_DEV_AUTOMATION_TESTS

#include "Camera/Mode/TerCameraMode_LockOn.h"
#include "Camera/Mode/TerCameraMode_RideShot.h"
#include "Camera/TerCameraComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerExecutionRideShotTest, "Ter.Camera.ExecutionRideShot",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerExecutionRideShotTest::RunTest(const FString& Parameters)
{
	using FMode = UTerCameraMode_RideShot;

	// 시선 스프링: 한 박자 늦게 따라가고, 프레임이 크게 튀어도(0.25초) 발산하지 않는다.
	{
		FVector Position = FVector::ZeroVector;
		FVector Velocity = FVector::ZeroVector;
		const FVector Target(100.0, 0.0, 0.0);
		FMode::StepSpring(Position, Velocity, Target, 2.0f, 0.8f, 1.0f / 60.0f);
		TestTrue(TEXT("The look lags behind a jump in the target"), Position.X > 0.0 && Position.X < 20.0);
		double Peak = Position.X;
		for (int32 Frame = 0; Frame < 120; ++Frame)
		{
			FMode::StepSpring(Position, Velocity, Target, 2.0f, 0.8f, 1.0f / 60.0f);
			Peak = FMath::Max(Peak, Position.X);
		}
		TestTrue(TEXT("The look settles on the target"), FMath::IsNearlyEqual(Position.X, 100.0, 1.0));
		TestTrue(TEXT("Underdamped settle overshoots only slightly"), Peak > 100.0 && Peak < 106.0);
		Position = FVector::ZeroVector;
		Velocity = FVector::ZeroVector;
		for (int32 Frame = 0; Frame < 40; ++Frame)
		{
			FMode::StepSpring(Position, Velocity, Target, 3.0f, 0.8f, 0.25f);
			TestTrue(TEXT("A long hitch never blows the spring up"), FMath::Abs(Position.X) < 150.0 && !Position.ContainsNaN());
		}
		TestTrue(TEXT("Hitches still converge"), FMath::IsNearlyEqual(Position.X, 100.0, 1.0));
		FMode::StepSpring(Position, Velocity, FVector(5.0, 0.0, 0.0), 0.0f, 0.8f, 1.0f / 60.0f);
		TestTrue(TEXT("Zero frequency snaps without lag"), Position.Equals(FVector(5.0, 0.0, 0.0)) && Velocity.IsZero());
	}

	// 핸드헬드: 끄면 0, 켜면 진폭 안에서 계속 움직인다.
	{
		const FTerRideShotHandheld Profile;
		FRotator Rotation;
		FVector Translation;
		FMode::SampleHandheld(Profile, 1.7, 0.0f, Rotation, Translation);
		TestTrue(TEXT("Zero scale is perfectly still"), Rotation.IsZero() && Translation.IsZero());
		const float MaxPitch = Profile.LowRotation.Pitch + Profile.HighRotation.Pitch;
		const float MaxY = Profile.LowTranslation.Y + Profile.HighTranslation.Y;
		FRotator First;
		FVector FirstTranslation;
		FMode::SampleHandheld(Profile, 0.0, 1.0f, First, FirstTranslation);
		bool bMoves = false;
		bool bBounded = true;
		for (int32 Index = 1; Index <= 200; ++Index)
		{
			FMode::SampleHandheld(Profile, Index * 0.05, 1.0f, Rotation, Translation);
			bMoves |= !Rotation.Equals(First, 0.001f);
			bBounded &= FMath::Abs(Rotation.Pitch) <= MaxPitch * 1.05f && FMath::Abs(Translation.Y) <= MaxY * 1.05f;
		}
		TestTrue(TEXT("Handheld noise keeps moving"), bMoves);
		TestTrue(TEXT("Handheld noise stays inside its amplitudes"), bBounded);
		FMode::SampleHandheld(Profile, 3.3, 0.25f, Rotation, Translation);
		FRotator Full;
		FVector FullTranslation;
		FMode::SampleHandheld(Profile, 3.3, 1.0f, Full, FullTranslation);
		TestTrue(TEXT("The hero shot scales the same motion down"), Rotation.Equals(Full * 0.25f, 0.0001f));
	}

	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	ACharacter* Character = World->SpawnActor<ACharacter>();
	UTerCameraComponent* Camera = NewObject<UTerCameraComponent>(Character);
	FMode* Mode = NewObject<FMode>(Camera);

	// 실시간 시계: 슬로우모션 배율과 상관없이 월드 실제 시간 차이로 진행하고, 일시정지면 멈춘다.
	{
		Mode->ActiveShot.bUseRealTime = true;
		Mode->LastRealTimeSeconds = -1.0;
		TestEqual(TEXT("First real-time frame falls back to the frame delta"), Mode->ResolveShotDelta(0.002f, 10.0, false), 0.002f);
		TestTrue(TEXT("Real-time shots ignore the dilated delta"),
			FMath::IsNearlyEqual(Mode->ResolveShotDelta(0.002f, 10.0 + 1.0 / 60.0, false), 1.0f / 60.0f, 1.e-5f));
		TestEqual(TEXT("Paused real-time shots do not advance"), Mode->ResolveShotDelta(0.0f, 10.5, true), 0.0f);
		Mode->ActiveShot.bUseRealTime = false;
		TestEqual(TEXT("Game-time shots keep the dilated delta"), Mode->ResolveShotDelta(0.002f, 11.0, false), 0.002f);
	}

	// 고정 월드 카메라: 시작 때 기준 방향 프레임에서 한 번 정하고, 바닥이 없으면 피벗 높이 + 오프셋.
	{
		FTerRideShot Shot;
		Shot.Reference = ETerRideShotReference::CharacterYaw;
		Shot.bStartFromCurrentView = false;
		Shot.bFixedWorldCamera = true;
		Shot.FixedCameraOffset = FVector(-480.0, -90.0, 60.0);
		FTerRideShotKey Key;
		Key.FieldOfView = 72.0f;
		Shot.Keys = {Key};
		Character->SetActorLocationAndRotation(FVector(100.0, 200.0, 300.0), FRotator(0.0, 90.0, 0.0));
		Mode->ActiveShot = Shot;
		Mode->StartShot(Shot, 7, nullptr);
		const FVector Pivot = Mode->GetPivotLocation();
		const FVector Expected = Pivot + FVector(90.0, -480.0, 60.0);
		TestTrue(TEXT("The fixed camera is placed once in the shot's reference frame"), Mode->FixedCameraLocation.Equals(Expected, 0.01));
		Character->SetActorLocation(FVector(900.0, 200.0, 300.0));
		Mode->StartShot(Shot, 8, nullptr);
		TestFalse(TEXT("A new shot recomputes from the new start"), Mode->FixedCameraLocation.Equals(Expected, 0.01));
	}

	Mode->BlendOutTime = 0.6f;
	TestEqual(TEXT("The execution camera hands back to gameplay with its own blend"), Mode->GetBlendOutTimeOverride(), 0.6f);

	// 복귀 곡선: 연출 카메라 위로 평소 카메라가 다시 올라올 때만 EaseInOut이 붙고, 다음 push에서 지워진다.
	{
		UTerCameraModeStack* Stack = NewObject<UTerCameraModeStack>(Camera);
		const TSubclassOf<UTerCameraMode> Play = UTerCameraMode_LockOn::StaticClass();
		Stack->PushCameraMode(Play);
		Stack->PushCameraMode(FMode::StaticClass());
		FMode* Ride = Cast<FMode>(Stack->FindCameraModeInstance(FMode::StaticClass()));
		UTerCameraMode* PlayMode = Stack->FindCameraModeInstance(Play);
		if (TestNotNull(TEXT("Ride shot instance"), Ride) && TestNotNull(TEXT("Gameplay instance"), PlayMode))
		{
			Ride->BlendOutTime = 1.4f;
			Ride->BlendOutFunction = ETerCameraModeBlendFunction::EaseInOut;
			Stack->PushCameraMode(Play);
			TestTrue(TEXT("Returning over the execution camera uses its time and ease-in-out curve"),
				PlayMode->bTransitionCurveOverride && PlayMode->TransitionBlendFunction == ETerCameraModeBlendFunction::EaseInOut
				&& FMath::IsNearlyEqual(PlayMode->TransitionBlendTimeOverride, 1.4f));
			Stack->PushCameraMode(FMode::StaticClass());
			Ride->BlendOutTime = -1.0f;
			Stack->PushCameraMode(Play);
			TestFalse(TEXT("A ride shot without its own return time leaves the gameplay curve alone"), PlayMode->bTransitionCurveOverride);
		}
	}
	return true;
}

#endif
