#include "UI/TargetInfo/TerTargetInfoWidget.h"
#include "UI/TargetInfo/TerArmorInfoWidget.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerTargetHUDUpdateCacheTest,
    "Ter.UI.TargetInfo.TEST.UpdateCaches", EAutomationTestFlags::EditorContext
    | EAutomationTestFlags::EngineFilter)

bool FTerTargetHUDUpdateCacheTest::RunTest(const FString& Parameters)
{
    UTerTargetInfoWidget* HUD = NewObject<UTerArmorInfoWidget>();
    UMaterial* Material = NewObject<UMaterial>();
    HUD->LeaderMID = UMaterialInstanceDynamic::Create(Material, HUD);
    HUD->LeaderBounds = FBox2D(FVector2D(10, 10), FVector2D(210, 110));
    FVector2D Start(20, 20);
    FVector2D Bend(60, 100);
    FVector2D End(200, 100);
    TestEqual(TEXT("New leader MID initializes five inputs"),
        HUD->WriteLeaderMaterialParameters(Start, Bend, End, 1, 1), 5);
    TestEqual(TEXT("Stationary leader resends nothing"),
        HUD->WriteLeaderMaterialParameters(Start, Bend, End, 1, 1), 0);
    Bend.X += 10;
    TestEqual(TEXT("Only changed bend is sent"),
        HUD->WriteLeaderMaterialParameters(Start, Bend, End, 1, 1), 1);
    TestEqual(TEXT("Thickness can change independently"),
        HUD->WriteLeaderMaterialParameters(Start, Bend, End, 1, 0.5f), 1);
    const FVector2D Shift(30, 40);
    HUD->LeaderBounds = FBox2D(HUD->LeaderBounds.Min + Shift, HUD->LeaderBounds.Max + Shift);
    TestEqual(TEXT("Translation of the entire brush does not change shader inputs"),
        HUD->WriteLeaderMaterialParameters(Start + Shift, Bend + Shift, End + Shift, 1, 0.5f), 0);
    HUD->LeaderMID = UMaterialInstanceDynamic::Create(Material, HUD);
    TestEqual(TEXT("Replacement leader MID receives all inputs"),
        HUD->WriteLeaderMaterialParameters(Start, Bend, End, 1, 0.5f), 5);

    UVerticalBox* Panel = NewObject<UVerticalBox>(HUD);
    UTextBlock* Text = NewObject<UTextBlock>(HUD);
    Panel->AddChildToVerticalBox(Text);
    const TSharedRef<SWidget> Slate = Panel->TakeWidget();
    HUD->InfoPanel = Panel;
    HUD->InfoRevealPhase = UTerTargetInfoWidget::EInfoRevealPhase::Complete;
    HUD->bTargetInfoEnabled = true;
    HUD->TextRevealDuration = 0.1f;
    HUD->TextAppearBlinkDuration = 0.1f;
    HUD->TextCompleteBlinkDuration = 0.1f;
    HUD->SetInfoText(Text, FText::FromString(TEXT("ENEMY")), 0);
    HUD->UpdateTextReveal(0);
    HUD->UpdateTextReveal(2);
    TestTrue(TEXT("Completed line records final text application"), HUD->TextLines[0].bFinalTextApplied);
    TestTrue(TEXT("Completed glyph work is stopped"), HUD->TextLines[0].bGlyphAnimationComplete);
    TestTrue(TEXT("Completed glyph layout is released"), !HUD->TextLines[0].GlyphLayout.IsValid());
    HUD->UpdateTextReveal(1);
    TestEqual(TEXT("Completed text stays final"), Text->GetText().ToString(), FString(TEXT("ENEMY")));
    HUD->SetInfoText(Text, FText::FromString(TEXT("NEW HP")), 0);
    HUD->UpdateTextReveal(0);
    TestEqual(TEXT("Data changes after reveal still update"), Text->GetText().ToString(), FString(TEXT("NEW HP")));
    HUD->ResetTextReveal();
    HUD->UpdateTextReveal(0);
    TestFalse(TEXT("New activation restarts glyph animation"), HUD->TextLines[0].bGlyphAnimationComplete);

    HUD->MarkerInfoPanel = Panel;
    HUD->SetInfoText(Text, FText::FromString(TEXT("SCAN")), 0, true);
    HUD->UpdateTextReveal(0);
    HUD->UpdateTextReveal(10);
    TestTrue(TEXT("Scan glyph animation can finish before disappearance"),
        HUD->TextLines[0].bGlyphAnimationComplete);
    HUD->ScanInfoDisappearElapsed = 0.035f;
    HUD->UpdateTextReveal(0);
    TestEqual(TEXT("Completed glyphs still follow row disappearance blinking"),
        Text->GetRenderOpacity(), HUD->GetScanInfoRowDisappearAlpha(0, HUD->TextLines[0].RevealSeed));
    HUD->ScanInfoDisappearElapsed = -1;
    HUD->UpdateTextReveal(0);
    TestEqual(TEXT("Row opacity recovers without restarting completed glyphs"), Text->GetRenderOpacity(), 1.0f);

    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    AActor* Actor = World->SpawnActor<AActor>();
    UStaticMeshComponent* First = NewObject<UStaticMeshComponent>(Actor);
    Actor->AddInstanceComponent(First);
    First->RegisterComponent();
    First->Bounds = FBoxSphereBounds(FBox(FVector(-10), FVector(10)));
    TestEqual(TEXT("Mesh bounds are collected"), HUD->GetVisibleActorBounds(Actor), First->Bounds.GetBox());
    const int32 MeshCapacity = HUD->AvoidanceMeshCaches.FindChecked(Actor).Meshes.Max();
    First->Bounds = FBoxSphereBounds(FBox(FVector(-20), FVector(20)));
    TestEqual(TEXT("Cached meshes still read current animated bounds"),
        HUD->GetVisibleActorBounds(Actor), First->Bounds.GetBox());
    TestEqual(TEXT("Stable topology retains mesh storage"),
        HUD->AvoidanceMeshCaches.FindChecked(Actor).Meshes.Max(), MeshCapacity);
    First->SetVisibility(false);
    TestFalse(TEXT("Visibility changes are observed without rebuilding topology"),
        HUD->GetVisibleActorBounds(Actor).IsValid != 0);
    First->SetVisibility(true);
    First->UnregisterComponent();
    Actor->RemoveInstanceComponent(First);
    Actor->RemoveOwnedComponent(First);
    UStaticMeshComponent* Second = NewObject<UStaticMeshComponent>(Actor);
    Actor->AddInstanceComponent(Second);
    Second->RegisterComponent();
    Second->Bounds = FBoxSphereBounds(FBox(FVector(30), FVector(40)));
    TestEqual(TEXT("Same-count component replacement invalidates mesh cache"),
        HUD->GetVisibleActorBounds(Actor), Second->Bounds.GetBox());
    HUD->RegisterAvoidanceActor(Actor);
    HUD->UnregisterAvoidanceActor(Actor);
    TestTrue(TEXT("Unregister releases cached component lists"), HUD->AvoidanceMeshCaches.IsEmpty());
    GEngine->DestroyWorldContext(World);
    World->DestroyWorld(false);
    return true;
}
#endif
