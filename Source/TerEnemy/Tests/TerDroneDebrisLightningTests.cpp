#if WITH_DEV_AUTOMATION_TESTS

#include "Common/TerDroneCarrierDeathComponent.h"
#include "Character/TerDroneCarrierSphere.h"
#include "Components/SplineMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UObject/Package.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDroneDebrisLightningTest, "Ter.Drone.DebrisLightning",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDroneDebrisLightningTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT
	{
		UPackage* Package = World->GetPackage();
		World->DestroyWorld(false);
		Package->SetDirtyFlag(false);
	};
	AActor* Owner = World->SpawnActor<AActor>();
	UClass* CarrierClass = LoadClass<ATerDroneCarrierSphere>(nullptr, TEXT("/Game/Ter/Enemy/DroneCarrier/Blueprint/BP_DroneCarrierSphere.BP_DroneCarrierSphere_C"));
	if (!TestNotNull(TEXT("Carrier Blueprint is available"), CarrierClass)) return false;
	UTerDroneCarrierDeathComponent* Template = CarrierClass->GetDefaultObject<AActor>()->FindComponentByClass<UTerDroneCarrierDeathComponent>();
	UTerDroneCarrierDeathComponent* Death = NewObject<UTerDroneCarrierDeathComponent>(Owner, NAME_None, RF_Transient, Template);
	Death->RegisterComponent();
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube"));
	for (int32 Index = 0; Index < 3; ++Index)
	{
		UStaticMeshComponent* Piece = NewObject<UStaticMeshComponent>(Owner);
		Piece->SetStaticMesh(Cube);
		Piece->SetMobility(EComponentMobility::Movable);
		Piece->RegisterComponent();
		Piece->SetWorldLocation(FVector(Index * 200.0f, 0.0f, 200.0f));
		Death->Chunks.Add(Piece);
	}
	Death->InitializeDebrisLightning();
	if (!TestEqual(TEXT("LightningFast renderers are bounded and precreated"), Death->DebrisArcs.Num(), 10)) return false;
	TestTrue(TEXT("Carrier uses its own recolored LightningFast material"), Death->DebrisLightningMaterial->GetName() == TEXT("MI_DC_DebrisLightning_Electric"));
	Death->Phase = ETerDroneCarrierDeathPhase::Shaking;
	Death->SpawnDebrisLightning();
	TestFalse(TEXT("Intact armor does not hide lightning inside the sphere"), Death->DebrisArcs[0].Source.IsValid());
	Death->Chunks[0]->SetSimulatePhysics(true);
	Death->SpawnDebrisLightning();
	Death->UpdateDebrisLightning();
	FTerDroneDebrisArc& Arc = Death->DebrisArcs[0];
	if (!TestTrue(TEXT("An arc connects two different real pieces"), Arc.Source.IsValid() && Arc.Target.IsValid() && Arc.Source != Arc.Target)) return false;
	TestTrue(TEXT("Lightning starts on detached armor before ground explosion"), Arc.Source->IsSimulatingPhysics());
	USplineMeshComponent* Renderer = Arc.Mesh;
	TArray<FMaterialParameterInfo> WidthParameters;
	TArray<FGuid> WidthIds;
	Death->DebrisLightningMaterial->GetAllScalarParameterInfo(WidthParameters, WidthIds);
	TestTrue(TEXT("Width controls a parameter that actually exists in the parent shader"),
		WidthParameters.ContainsByPredicate([](const FMaterialParameterInfo& Info) { return Info.Name == TEXT("MeshWidthScale"); }));
	const float OriginalWidth = Death->DebrisLightningWidth;
	TestEqual(TEXT("Initial width reaches the real billboard shader"), Arc.Material->K2_GetScalarParameterValue(TEXT("MeshWidthScale")), OriginalWidth);
	Death->DebrisLightningWidth = 2.0f;
	Death->UpdateDebrisLightning();
	TestEqual(TEXT("Existing active beam becomes thin without recreating it"), Arc.Material->K2_GetScalarParameterValue(TEXT("MeshWidthScale")), 2.0f);
	Death->DebrisLightningWidth = 100.0f;
	Death->UpdateDebrisLightning();
	TestEqual(TEXT("Same active beam receives a dramatically larger width"), Arc.Material->K2_GetScalarParameterValue(TEXT("MeshWidthScale")), 100.0f);
	TestTrue(TEXT("Mesh width remains neutral while the shader sets visible width"), Renderer->GetStartScale().Equals(FVector2D(1.0f)) && Renderer->GetEndScale().Equals(FVector2D(1.0f)));
	Death->DebrisLightningWidth = OriginalWidth;
	Death->UpdateDebrisLightning();
	TestTrue(TEXT("Arc is rendered without collision"), Renderer->IsVisible() && Renderer->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
	TestTrue(TEXT("Endpoints hit actual cube surfaces instead of bounds centers"),
		FMath::IsNearlyEqual(FMath::Abs(Arc.SourceLocal.X), 50.0) && FMath::IsNearlyEqual(FMath::Abs(Arc.TargetLocal.X), 50.0));
	UStaticMeshComponent* Target = Arc.Target.Get();
	Target->AddWorldOffset(FVector(0.0, 80.0, 10.0));
	Target->SetWorldRotation(FRotator(0.0, 30.0, 0.0));
	Death->UpdateDebrisLightning();
	TestTrue(TEXT("Arc follows the moving and rotating piece surface"),
		Renderer->GetEndPosition().Equals(Target->GetComponentTransform().TransformPosition(Arc.TargetLocal), 0.01));
	Death->DebrisLightningWidth = 0.0f;
	Death->UpdateDebrisLightning();
	TestFalse(TEXT("Setting width to zero immediately hides an already active beam"), Renderer->IsVisible() || Arc.Source.IsValid());
	Death->DebrisLightningWidth = OriginalWidth;
	Death->SpawnDebrisLightning();
	Death->UpdateDebrisLightning();
	TestTrue(TEXT("Restoring width reuses the same beam"), Arc.Mesh == Renderer && Renderer->IsVisible());
	Death->Elapsed = Arc.EndTime + 0.01f;
	Death->UpdateDebrisLightning();
	TestFalse(TEXT("Expired arc hides and releases its endpoints"), Renderer->IsVisible() || Arc.Source.IsValid() || Arc.Target.IsValid());
	Death->SpawnDebrisLightning();
	Death->UpdateDebrisLightning();
	TestTrue(TEXT("Next burst reuses the same renderer"), Arc.Mesh == Renderer && Renderer->IsVisible());
	Arc.Target->AddWorldOffset(FVector(5000.0, 0.0, 0.0));
	Death->UpdateDebrisLightning();
	TestFalse(TEXT("Separated debris cannot leave a stretched beam"), Renderer->IsVisible());
	Death->DebrisLifetime = 0.0f;
	Death->CorpseCount = 0;
	Death->Explode(FVector::ZeroVector);
	TestTrue(TEXT("Ground explosion reuses the airborne lightning pool"), Arc.Mesh == Renderer && Death->DebrisArcs.Num() == 10);
	TestFalse(TEXT("Explosion does not hide the lightning with body attachments"), Renderer->bHiddenInGame);
	Death->BeginCorpseDissolve();
	TestTrue(TEXT("Dissolve destroys all lightning and releases piece references"), Death->DebrisArcs.IsEmpty() && Death->LightningPieces.IsEmpty());
	TestFalse(TEXT("Renderer is unregistered on cleanup"), Renderer->IsRegistered());
	return true;
}

#endif
