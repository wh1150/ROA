#if WITH_DEV_AUTOMATION_TESTS

#include "Player/Component/TerRideAimComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/BlendSpace.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UObject/Package.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDroneSteeringTest, "Ter.Animation.DroneSteering",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDroneSteeringTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT
	{
		UPackage* Package = World->GetPackage();
		World->DestroyWorld(false);
		Package->SetDirtyFlag(false);
	};
	AActor* Owner = World->SpawnActor<AActor>();
	UTerRideAimComponent* Ride = NewObject<UTerRideAimComponent>(Owner);
	Owner->AddInstanceComponent(Ride);
	USkeletalMeshComponent* Mesh = NewObject<USkeletalMeshComponent>(Owner);
	UAnimInstance* Animation = NewObject<UAnimInstance>(Mesh);
	bool bActive;
	float Yaw, Pitch;
	UTerRideAimComponent::GetSteeringPose(Animation, bActive, Yaw, Pitch);
	TestFalse(TEXT("Inactive outside steering"), bActive);
	Ride->bRiding = Ride->bSteering = true;
	for (int32 Frame = 0; Frame < 30; ++Frame) Ride->UpdateSteeringPose(FRotator(14, 18, 0), 1.0f / 30.0f);
	UTerRideAimComponent::GetSteeringPose(Animation, bActive, Yaw, Pitch);
	TestTrue(TEXT("Steering activates the pose"), bActive);
	const float At30 = Yaw;
	TestTrue(TEXT("Both axes load in the commanded direction"), Yaw > .99f && Pitch > .99f && Yaw <= 1 && Pitch <= 1);
	Ride->Reset();
	Ride->bRiding = Ride->bSteering = true;
	for (int32 Frame = 0; Frame < 120; ++Frame) Ride->UpdateSteeringPose(FRotator(14, 18, 0), 1.0f / 120.0f);
	UTerRideAimComponent::GetSteeringPose(Animation, bActive, Yaw, Pitch);
	TestTrue(TEXT("Same response at 30 and 120 FPS"), FMath::IsNearlyEqual(Yaw, At30, .0001f));
	for (int32 Frame = 0; Frame < 30; ++Frame) Ride->UpdateSteeringPose(FRotator::ZeroRotator, 1.0f / 30.0f);
	UTerRideAimComponent::GetSteeringPose(Animation, bActive, Yaw, Pitch);
	TestTrue(TEXT("Returns to neutral when drone catches aim"), FMath::Abs(Yaw) < .001f && FMath::Abs(Pitch) < .001f);
	Ride->bThrowing = true;
	UTerRideAimComponent::GetSteeringPose(Animation, bActive, Yaw, Pitch);
	TestFalse(TEXT("Kick releases the steering pose"), bActive);
	UBlendSpace* Blend = LoadObject<UBlendSpace>(nullptr, TEXT("/Game/Ter/Player/Animation/DroneMount/BS_Player_DroneSteer.BS_Player_DroneSteer"));
	if (!TestNotNull(TEXT("Steering blend space"), Blend)) return false;
	TestEqual(TEXT("Neutral and eight directional poses"), Blend->GetBlendSamples().Num(), 9);
	for (const FVector Input : { FVector(-1, -1, 0), FVector(0, 0, 0), FVector(1, 1, 0), FVector(.35, -.6, 0) })
	{
		TArray<FBlendSampleData> Samples;
		int32 CachedIndex = INDEX_NONE;
		TestTrue(TEXT("Saved blend space has valid runtime interpolation"), Blend->GetSamplesFromBlendInput(Input, Samples, CachedIndex, false));
		float Weight = 0;
		for (const FBlendSampleData& Sample : Samples) Weight += Sample.TotalWeight;
		TestTrue(TEXT("Interpolated weights sum to one"), FMath::IsNearlyEqual(Weight, 1.0f, .001f));
	}
	return true;
}

#endif
