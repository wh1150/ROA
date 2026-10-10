#include "Character/Suget/TerSugetFaceComponent.h"
#include "Character/Suget/TerSugetFaceLibrary.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"
#include "UObject/Package.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerSugetGazeTest, "Ter.SugetFace.Gaze",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerSugetGazeTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    AActor* Actor = World->SpawnActor<AActor>();
    UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Actor);
    Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
    Actor->AddInstanceComponent(Mesh);
    Actor->SetRootComponent(Mesh);
    Mesh->RegisterComponent();
    UTerSugetFaceComponent* Face = NewObject<UTerSugetFaceComponent>(Actor);
    Actor->AddInstanceComponent(Face);
    Face->FaceMesh = Mesh;
    Face->MaterialSlot = Mesh->GetMaterialSlotNames()[0];
    Face->FaceMaterial = LoadObject<UMaterialInterface>(
        nullptr, TEXT("/Game/Ter/Character/Suget/Face/Contour/M_SugetFaceContours"));
    Face->bAutoBlinkEnabled = false;
    Face->GazeDuration = 0.2f;
    Face->GazeBounceDuration = 0.2f;
    UTerSugetFaceLibrary* Library = NewObject<UTerSugetFaceLibrary>(Face);
    FTerSugetFacePreset Base;
    Base.LeftEye = Face->LeftEye;
    Base.RightEye = Face->RightEye;
    for (const TCHAR* Name : {TEXT("Blink_Basic_1"), TEXT("Blink_ClosingDrop_2"), TEXT("Blink_Closed_3"),
             TEXT("Blink_OpeningMound_4"), TEXT("Blink_OpeningDrop_5"), TEXT("Blink_Oval_6")})
        Library->Poses.Add(Name, Base);
    FTerSugetFacePreset Smile = Base;
    Smile.LeftEye.HalfSize.Y *= 0.5;
    Library->Poses.Add(TEXT("Smile"), Smile);
    Face->PoseLibrary = Library;
    Face->PresetName = TEXT("Blink_Basic_1");
    Face->RegisterComponent();
    Face->RegisterAllComponentTickFunctions(true);
    Face->BeginPlay();
    TestNotNull(TEXT("Actual contour MID initialized"), Face->GetFaceMaterial());

    FTerSugetGazeRequest Request;
    Request.Mode = ETerSugetGazeMode::ClockDirection;
    Request.ClockHour = 3;
    TestTrue(TEXT("Clock direction accepted"), Face->SetGaze(Request, ETerSugetFaceEye::Right));
    Face->TickComponent(0.1f, LEVELTICK_All, nullptr);
    TestTrue(TEXT("Right eye interpolates halfway"),
        Face->Gaze[1].Current.Equals(FVector2D(Face->MaxGazeOffset.X * 0.5, 0)));
    TestTrue(TEXT("Left eye unaffected"), Face->Gaze[0].Current.IsNearlyZero());
    Face->SetGaze(Request, ETerSugetFaceEye::Right);
    TestEqual(TEXT("Repeated goal does not restart"), Face->Gaze[1].Elapsed, 0.1f);
    Face->TickComponent(0.1f, LEVELTICK_All, nullptr);
    Face->TickComponent(0.1f, LEVELTICK_All, nullptr);
    TestTrue(TEXT("Arrival starts one squash"), Face->Gaze[1].bBouncing);
    const FTerSugetFacePreset Squashed = Face->GetCurrentPose();
    TestTrue(TEXT("Horizontal arrival widens perpendicular contour"),
        Squashed.RightEye.ContourPoints[0].Position.Y < Base.RightEye.ContourPoints[0].Position.Y);
    TestTrue(TEXT("Contour source is never modified"),
        Face->RightEye.ContourPoints[0].Position.Equals(Base.RightEye.ContourPoints[0].Position));
    Face->TickComponent(0.2f, LEVELTICK_All, nullptr);
    TestFalse(TEXT("Arrival finishes and idle Tick stops"), Face->IsComponentTickEnabled());
    TestTrue(TEXT("Original contour restored"),
        Face->GetCurrentPose().RightEye.ContourPoints[0].Position.Equals(
            Base.RightEye.ContourPoints[0].Position));
    if (Face->GetFaceMaterial())
    {
        const FLinearColor Center
            = Face->GetFaceMaterial()->K2_GetVectorParameterValue(TEXT("RightEyeCenter"));
        TestTrue(TEXT("Gaze reaches actual MID"),
            FMath::IsNearlyEqual(
                double(Center.R), Base.RightEye.Center.X + Face->MaxGazeOffset.X, 0.0001));
    }

    Request.ClockHour = 9;
    Face->SetGaze(Request, ETerSugetFaceEye::Right);
    Request.ClockHour = 12;
    Face->TickComponent(0.05f, LEVELTICK_All, nullptr);
    const FVector2D Interrupted = Face->Gaze[1].Current;
    Face->SetGaze(Request, ETerSugetFaceEye::Right);
    TestTrue(TEXT("Retarget starts from visible offset"), Face->Gaze[1].Start.Equals(Interrupted));
    Face->TickComponent(0.5f, LEVELTICK_All, nullptr);
    TestTrue(TEXT("12 o'clock points upward"),
        Face->Gaze[1].Current.Equals(FVector2D(0, -Face->MaxGazeOffset.Y)));
    Request.ClockHour = 6;
    Face->SetGaze(Request, ETerSugetFaceEye::Left);
    Face->TickComponent(0.5f, LEVELTICK_All, nullptr);
    TestTrue(TEXT("6 o'clock points downward"),
        Face->Gaze[0].Current.Equals(FVector2D(0, Face->MaxGazeOffset.Y)));
    TestTrue(TEXT("Right eye keeps independent gaze"),
        Face->Gaze[1].Current.Equals(FVector2D(0, -Face->MaxGazeOffset.Y)));

    Request.Mode = ETerSugetGazeMode::Converge;
    Face->SetGaze(Request);
    Face->TickComponent(0.5f, LEVELTICK_All, nullptr);
    TestTrue(TEXT("Converge uses opposite inward offsets"),
        Face->Gaze[0].Current.X > 0 && Face->Gaze[1].Current.X < 0);
    Request.Mode = ETerSugetGazeMode::Diverge;
    Face->SetGaze(Request);
    Face->TickComponent(0.5f, LEVELTICK_All, nullptr);
    TestTrue(TEXT("Diverge uses opposite outward offsets"),
        Face->Gaze[0].Current.X < 0 && Face->Gaze[1].Current.X > 0);
    const FVector2D SavedOffset = Face->Gaze[0].Current;
    Face->SetExpressionByName(TEXT("Smile"), false);
    TestTrue(TEXT("Expression changes do not bake gaze twice"),
        Face->GetCurrentPose().LeftEye.Center.Equals(Smile.LeftEye.Center + SavedOffset));
    TestTrue(TEXT("Blink runs with gaze"), Face->Blink());
    Face->TickComponent(0.05f, LEVELTICK_All, nullptr);
    TestTrue(TEXT("Blink preserves gaze"), Face->Gaze[0].Current.Equals(SavedOffset));
    Face->TickComponent(1, LEVELTICK_All, nullptr);
    TestTrue(TEXT("Blink returns to expression with gaze"),
        Face->GetCurrentPose().LeftEye.Center.Equals(Smile.LeftEye.Center + SavedOffset));

    AActor* Target = World->SpawnActor<AActor>();
    Target->SetRootComponent(NewObject<USceneComponent>(Target));
    Target->GetRootComponent()->RegisterComponent();
    Target->SetActorLocation(FVector(100, 100, 0));
    Request.Mode = ETerSugetGazeMode::TrackTarget;
    Request.Target = Target;
    TestTrue(TEXT("Track target accepted"), Face->SetGaze(Request, ETerSugetFaceEye::Left));
    Face->TickComponent(1, LEVELTICK_All, nullptr);
    TestTrue(TEXT("Local +Y target shifts gaze right"), Face->Gaze[0].Current.X > 0);
    TestFalse(TEXT("Tracking never bounces"), Face->Gaze[0].bBouncing);
    Face->StopFaceAnimation();
    TestTrue(TEXT("Other animation API preserves tracking Tick"), Face->IsComponentTickEnabled());
    World->DestroyActor(Target);
    Face->TickComponent(0.5f, LEVELTICK_All, nullptr);
    TestTrue(
        TEXT("Destroyed target returns left eye to front"), Face->Gaze[0].Current.IsNearlyZero());
    TestTrue(TEXT("Target loss leaves right eye unchanged"), Face->Gaze[1].Current.X > 0);
    Request.Mode = ETerSugetGazeMode::Default;
    Face->SetGaze(Request);
    Face->TickComponent(1, LEVELTICK_All, nullptr);
    TestTrue(TEXT("Default returns both eyes to front"), Face->GetGazeOffset().IsNearlyZero());
    TestFalse(TEXT("All motion ends without idle Tick"), Face->IsComponentTickEnabled());
    Request.Mode = ETerSugetGazeMode::Direct;
    Request.Direction = FVector2D(10, 10);
    Face->SetGaze(Request);
    Face->TickComponent(1, LEVELTICK_All, nullptr);
    TestTrue(TEXT("Direct input is bounded"),
        (Face->Gaze[0].Current / Face->MaxGazeOffset).Size() <= 1.00001);
    Face->EndPlay(EEndPlayReason::Destroyed);
    TestFalse(TEXT("EndPlay clears tracking and motion"), Face->HasActiveGaze());
    World->GetOutermost()->SetDirtyFlag(false);
    World->DestroyWorld(false);
    return true;
}
#endif
