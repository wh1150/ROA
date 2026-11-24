#if WITH_DEV_AUTOMATION_TESTS
#include "Player/Animation/TerAnimNode_MuleRider.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerMuleRiderInertiaTest, "Ter.Execution.MuleRiderInertia",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerMuleRiderInertiaTest::RunTest(const FString& Parameters)
{
	FTerAnimNode_MuleRider Node;
	FVector Peaks = FVector::ZeroVector;
	FVector Times = FVector::ZeroVector;
	constexpr float Dt = 1.0f / 120.0f;
	for (int32 Frame = 0; Frame < 420; ++Frame)
	{
		const double Time = Frame * Dt;
		const double Angle = Time < 0.3 ? 0.0 : FMath::DegreesToRadians(10.0);
		Node.Advance(FTransform(FQuat(FVector::ForwardVector, Angle)), Dt);
		const FVector Value(Node.Pelvis.Position.Size(), Node.Chest.Position.Size(), Node.Head.Position.Size());
		for (int32 Index = 0; Index < 3; ++Index)
			if (Value[Index] > Peaks[Index]) { Peaks[Index] = Value[Index]; Times[Index] = Time; }
	}
	TestTrue(TEXT("A carrier impulse reaches the pelvis, then the chest, then the head"), Times.X < Times.Y && Times.Y < Times.Z);
	TestTrue(TEXT("Every mass reacts visibly"), Peaks.GetMin() > FMath::DegreesToRadians(0.2));
	TestTrue(TEXT("A stopped carrier settles without residual drifting"), Node.Pelvis.Position.Size() + Node.Chest.Position.Size() + Node.Head.Position.Size() < 0.0001);
	TestTrue(TEXT("Angular limits prevent violent joint bending"), Peaks.X <= FMath::DegreesToRadians(5.51) && Peaks.Y <= FMath::DegreesToRadians(8.01) && Peaks.Z <= FMath::DegreesToRadians(7.01));
	Node.Advance(FTransform(FVector(2000, 0, 0)), Dt);
	TestTrue(TEXT("Teleporting or changing the attachment clears stale inertia"), Node.Pelvis.Position.IsNearlyZero() && Node.Displacement.Position.IsNearlyZero());
	FTerAnimNode_MuleRider SlowFrame;
	SlowFrame.Advance(FTransform::Identity, 0.125f);
	SlowFrame.Advance(FTransform(FQuat(FVector::ForwardVector, FMath::DegreesToRadians(10.0))), 0.125f);
	TestFalse(TEXT("A slow render frame keeps the rider response instead of snapping to the authored pose"), SlowFrame.Chest.Position.IsNearlyZero());
	SlowFrame.Advance(FTransform::Identity, 0.5f);
	TestTrue(TEXT("A long hitch still clears obsolete motion"), SlowFrame.Chest.Position.IsNearlyZero());
	AddInfo(FString::Printf(TEXT("Impulse peaks: pelvis %.3fs, chest %.3fs, head %.3fs"), Times.X, Times.Y, Times.Z));
	return true;
}
#endif
