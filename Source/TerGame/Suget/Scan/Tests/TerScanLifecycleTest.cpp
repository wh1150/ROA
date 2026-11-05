#include "Suget/Scan/TerScanComponent.h"

#include "UI/Scan/TerScanMarkerWidget.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Materials/Material.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerScanLifecycleTest, "Ter.Suget.Scan.TEST.Lifecycle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerScanLifecycleTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Transient test world"), World))
	{
		return false;
	}
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT
	{
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	};
	APlayerController* Player = World->SpawnActor<APlayerController>();
	Player->SetAsLocalPlayerController();
	APawn* Pawn = World->SpawnActor<APawn>();
	Player->Possess(Pawn);
	AActor* Owner = World->SpawnActor<AActor>();
	UTerScanComponent* Scan = NewObject<UTerScanComponent>(Owner);
	Owner->AddInstanceComponent(Scan);
	Scan->RegisterComponent();
	Scan->ScanFaceDisplay = ETerScanFaceDisplay::None;

	TestFalse(TEXT("No requesting player is rejected"), Scan->PulseScan(nullptr));
	if (!TestTrue(TEXT("Pulse starts without optional visual assets"), Scan->PulseScan(Player)))
	{
		return false;
	}
	TestFalse(TEXT("A second pulse cannot restart the active scan"), Scan->PulseScan(Player));
	Scan->TickComponent(0.1f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Short tick keeps scan active"), Scan->IsScanActive());
	Scan->TickComponent(5.0f, LEVELTICK_All, nullptr);
	TestFalse(TEXT("Elapsed scan completes"), Scan->IsScanActive());
	TestFalse(TEXT("Completed scan disables component tick"), Scan->IsComponentTickEnabled());
	TestTrue(TEXT("Completed scan can restart"), Scan->PulseScan(Player));
	TestEqual(TEXT("Restart resets elapsed time"), Scan->ScanElapsed, 0.0f);
	Scan->CancelScan();

	Scan->ScanAmbientMaterial = UMaterial::GetDefaultMaterial(MD_Surface);
	Scan->OrbitBandMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	Scan->HologramPanelMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
	Scan->PlayerDotsBlinkStartDelay = 4.0f;
	Scan->PlayerLinesBlinkStartDelay = 2.0f;
	Scan->PlayerBlinkDuration = 0.5f;
	TestEqual(TEXT("Player lifetime follows the later dots/lines start"), Scan->GetPlayerBandExitTime(), 4.5f);
	if (!TestTrue(TEXT("Visual pulse starts"), Scan->PulseScan(Player)))
	{
		return false;
	}
	const FTransform Placement(FQuat::Identity, FVector(0, 0, 100), FVector::OneVector);
	Scan->AddAmbientVisualization(30, UTerScanComponent::EAmbientMode::ProbeDisplay, Placement, 0.5f);
	UStaticMeshComponent* Display = Scan->PooledAmbientMeshes[30];
	TestNotNull(TEXT("Display acquired from pool"), Display);
	Scan->UpdateAmbientVisualization();
	TestFalse(TEXT("Display remains hidden before arrival"), Display->IsVisible());
	Scan->ScanElapsed = 0.6f;
	Scan->UpdateAmbientVisualization();
	TestTrue(TEXT("Display becomes visible after arrival"), Display->IsVisible());
	Scan->ScanElapsed = 3.2f;
	Scan->UpdateAmbientVisualization();
	TestFalse(TEXT("Expired display returns hidden to pool"), Display->IsVisible());
	Scan->CancelScan();
	TestTrue(TEXT("Cancel clears active meshes"), Scan->ActiveAmbientMeshes.IsEmpty());
	TestTrue(TEXT("Cancel retains the pool"), Scan->PooledAmbientMeshes[30] == Display);
	if (!TestTrue(TEXT("Pulse restarts after cancellation"), Scan->PulseScan(Player)))
	{
		return false;
	}
	Scan->AddAmbientVisualization(30, UTerScanComponent::EAmbientMode::ProbeDisplay, Placement);
	TestTrue(TEXT("Restart reuses the same display"), Scan->PooledAmbientMeshes[30] == Display);
	Scan->AddAmbientVisualization(31, UTerScanComponent::EAmbientMode::PlayerBand, Placement, 2.0f);
	TestTrue(TEXT("Delayed player exit extends whole scan lifetime"), Scan->VisualizationEndTime >= 6.5f);
	Scan->CancelScan();
	Scan->ReleaseVisualizationPool();
	TestTrue(TEXT("Explicit pool release clears retained meshes"), Scan->PooledAmbientMeshes.IsEmpty());

	FTerScanMarkerEntry Entry;
	Entry.ExitBlinkDuration = 0.24f;
	Entry.ExitBlinkCount = 3;
	UStaticMeshComponent* Outline = NewObject<UStaticMeshComponent>(Owner);
	Entry.OutlineMeshes.Add(Outline);
	Entry.Remaining = 1.0f;
	UTerScanMarkerWidget::UpdateMarkerOpacity(Entry);
	TestEqual(TEXT("Marker holds opaque before exit"), Entry.Opacity, 1.0f);
	Entry.Remaining = 0.17f;
	UTerScanMarkerWidget::UpdateMarkerOpacity(Entry);
	TestEqual(TEXT("Marker enters unlit phase"), Entry.Opacity, 0.0f);
	TestFalse(TEXT("Outline and marker turn off together"), Outline->IsVisible());
	Entry.Remaining = 0.13f;
	UTerScanMarkerWidget::UpdateMarkerOpacity(Entry);
	TestEqual(TEXT("Marker returns to lit phase"), Entry.Opacity, 1.0f);
	TestTrue(TEXT("Outline follows the lit phase"), Outline->IsVisible());
	return true;
}
#endif
