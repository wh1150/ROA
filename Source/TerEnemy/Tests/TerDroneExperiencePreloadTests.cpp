#if WITH_DEV_AUTOMATION_TESTS

#include "Common/TerGameFeatureAction_PreloadDroneAssets.h"
#include "Character/TerStrafeDrone.h"
#include "Character/TerDroneCarrierSphere.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SplineMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameModes/TerExperienceDefinition.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UObject/Package.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDroneExperiencePreloadTest, "Ter.Drone.ExperiencePreload",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDroneExperiencePreloadTest::RunTest(const FString& Parameters)
{
	UClass* MainClass = LoadClass<UTerExperienceDefinition>(nullptr, TEXT("/Game/Ter/Experiences/B_MainExperience.B_MainExperience_C"));
	if (!TestNotNull(TEXT("Main Experience is available"), MainClass)) return false;
	const UTerGameFeatureAction_PreloadDroneAssets* Preload = nullptr;
	for (const UGameFeatureAction* Action : MainClass->GetDefaultObject<UTerExperienceDefinition>()->Actions)
		if (const auto* DroneAction = Cast<UTerGameFeatureAction_PreloadDroneAssets>(Action)) Preload = DroneAction;
	if (!TestNotNull(TEXT("Main Experience owns drone preload"), Preload)) return false;
	UClass* Drone = LoadClass<ATerStrafeDrone>(nullptr, TEXT("/Game/Ter/Enemy/Drone/Blueprint/BP_Drone02.BP_Drone02_C"));
	UClass* Carrier = LoadClass<ATerDroneCarrierSphere>(nullptr, TEXT("/Game/Ter/Enemy/DroneCarrier/Blueprint/BP_DroneCarrierSphere.BP_DroneCarrierSphere_C"));
	if (!Drone || !Carrier) return false;
	TestTrue(TEXT("Drone BP is preloaded"), Preload->IncludesEnemyClass(TSoftClassPtr<APawn>(Drone)));
	TestTrue(TEXT("Carrier BP is preloaded"), Preload->IncludesEnemyClass(TSoftClassPtr<APawn>(Carrier)));
	TArray<UNiagaraSystem*> Systems;
	Preload->CollectNiagaraWarmupSystems(Systems);
	TestTrue(TEXT("Authored drone and corpse VFX are prepared"), Systems.Num() > 0);
	TArray<UNiagaraSystem*> Again = Systems;
	Preload->CollectNiagaraWarmupSystems(Again);
	TestEqual(TEXT("Shared systems warm once"), Again.Num(), Systems.Num());
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	TArray<TObjectPtr<UPrimitiveComponent>> Components;
	TArray<TObjectPtr<UMaterialInterface>> Materials;
	ON_SCOPE_EXIT
	{
		for (UPrimitiveComponent* Component : Components) Component->DestroyComponent();
		UPackage* Package = World->GetPackage();
		World->DestroyWorld(false);
		Package->SetDirtyFlag(false);
	};
	AActor* Owner = World->SpawnActor<AActor>();
	UTexture2D* DissolvePattern = LoadObject<UTexture2D>(nullptr, TEXT("/Game/Ter/Material/Textures/T_DigitalPixels.T_DigitalPixels"));
	UTexture2D* DroneColor = LoadObject<UTexture2D>(nullptr, TEXT("/Game/Ter/Enemy/Drone/Texture/SF_Drone_02_A_001_BaseColor.SF_Drone_02_A_001_BaseColor"));
	if (!TestTrue(TEXT("Dissolve and drone textures exist"), DissolvePattern && DroneColor)) return false;
	const bool bPatternWasForced = DissolvePattern->bForceMiplevelsToBeResident;
	ON_SCOPE_EXIT { DissolvePattern->bForceMiplevelsToBeResident = bPatternWasForced; };
	Preload->CollectRenderWarmup(Owner, Components, Materials);
	TestTrue(TEXT("Dissolve-only pattern stays fully resident although only hidden warmup meshes use it"), DissolvePattern->bForceMiplevelsToBeResident);
	TestFalse(TEXT("Textures shared with the living drone are left to normal streaming"), DroneColor->bForceMiplevelsToBeResident);
	int32 Skeletal = 0, Instanced = 0, Spline = 0;
	for (UPrimitiveComponent* Component : Components)
	{
		Skeletal += Component->IsA<USkeletalMeshComponent>();
		Instanced += Component->IsA<UInstancedStaticMeshComponent>();
		Spline += Component->IsA<USplineMeshComponent>();
		TestFalse(TEXT("Warmup meshes stay invisible"), Component->IsVisible());
		TestTrue(TEXT("Warmup meshes cannot collide"), Component->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
	}
	TestTrue(TEXT("Original and dissolving skeletal drone meshes warm"), Skeletal >= 4);
	TestTrue(TEXT("Lidar warms with an instanced vertex factory"), Instanced > 0);
	TestTrue(TEXT("Lightning warms with a spline vertex factory"), Spline > 0);
	TestTrue(TEXT("Carrier child actor meshes (hatch ring) warm"), Components.ContainsByPredicate([](const UPrimitiveComponent* Component)
	{
		const UStaticMeshComponent* Mesh = Cast<UStaticMeshComponent>(Component);
		return Mesh && Mesh->GetStaticMesh() && Mesh->GetStaticMesh()->GetName() == TEXT("SM_KettleHard");
	}));
	TestTrue(TEXT("Dissolve-capable carrier surface is prepared"), Materials.ContainsByPredicate([](const UMaterialInterface* Material)
	{
		return Material && Material->GetName() == TEXT("M_DC_Hull_CorpseGlitch");
	}));
	TestTrue(TEXT("Power core and its dissolve variant are prepared"), Materials.ContainsByPredicate([](const UMaterialInterface* Material)
	{
		return Material && Material->GetName() == TEXT("M_DC_PowerCore_CorpseGlitch");
	}) && Materials.ContainsByPredicate([](const UMaterialInterface* Material)
	{
		return Material && Material->GetName() == TEXT("MI_DC_PowerCore_Glow");
	}));
	return true;
}

#endif
