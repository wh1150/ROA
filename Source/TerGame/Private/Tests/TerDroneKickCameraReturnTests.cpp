#if WITH_DEV_AUTOMATION_TESTS

#include "Camera/Mode/TerCameraMode_RideShot.h"
#include "Camera/TerCameraComponent.h"
#include "Camera/TerCameraTags.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDroneKickCameraReturnTest, "Ter.Camera.DroneKickReturn",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDroneKickCameraReturnTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	ACharacter* Character = World->SpawnActor<ACharacter>();
	APlayerController* Controller = World->SpawnActor<APlayerController>();
	Controller->Possess(Character);
	UTerCameraComponent* Camera = NewObject<UTerCameraComponent>(Character);
	UTerCameraMode_RideShot* Mode = NewObject<UTerCameraMode_RideShot>(Camera);
	Mode->ActiveShot = UTerCameraMode_RideShot::MakeDefaultShot(TerCameraTags::Profile_Ride_Kick);
	Mode->ActiveRequestId = 1;
	Mode->ReferenceYaw = 37.0f;
	for (const float Time : { 0.7f, 0.95f, 2.3f })
	{
		Mode->Elapsed = Time;
		Controller->SetControlRotation(FRotator(-30.0, -120.0, 0.0));
		Mode->PrepareKickReturn();
		TestTrue(TEXT("Return uses the final authored heading, even when released early"),
			Controller->GetControlRotation().Equals(FRotator(-5.0, 37.0, 0.0), 0.01f));
	}
	Character->SetActorLocation(FVector(2000.0, -1000.0, 400.0));
	Mode->ActiveShot.Keys.Last().OrbitYaw = 450.0f;
	Mode->PrepareKickReturn();
	TestTrue(TEXT("Follow the last key relative to the current character position"),
		Controller->GetControlRotation().Equals(FRotator(-5.0, -53.0, 0.0), 0.01f));
	TestEqual(TEXT("Authored path timing is unchanged"), Mode->ActiveShot.GetDuration(), 2.3f);
	return true;
}

#endif
