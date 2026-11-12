#if WITH_DEV_AUTOMATION_TESTS

#include "Common/TerDroneCorpseDissolve.h"
#include "Common/TerDroneCarrierDeathComponent.h"
#include "Character/TerStrafeDrone.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UObject/Package.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDroneCorpseDissolveTest, "Ter.Drone.CorpseDissolve",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDroneCorpseDissolveTest::RunTest(const FString& Parameters)
{
	UClass* DroneClass = LoadClass<ATerStrafeDrone>(nullptr, TEXT("/Game/Ter/Enemy/Drone/Blueprint/BP_Drone02.BP_Drone02_C"));
	if (!TestNotNull(TEXT("Drone Blueprint asset references are available"), DroneClass)) return false;
	UMaterialInterface* Parent = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Ter/Material/MI_DigitalDissolve_Glitch"));
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube"));
	if (!TestNotNull(TEXT("Glitch dissolve is available"), Parent) || !Cube) return false;
	UStaticMeshComponent* Body = NewObject<UStaticMeshComponent>();
	UStaticMeshComponent* Gun = NewObject<UStaticMeshComponent>();
	UStaticMeshComponent* Wing = NewObject<UStaticMeshComponent>();
	UStaticMeshComponent* Hidden = NewObject<UStaticMeshComponent>();
	for (UStaticMeshComponent* Mesh : { Body, Gun, Wing, Hidden }) Mesh->SetStaticMesh(Cube);
	UMaterialInterface* BodyOriginal = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Ter/Enemy/Drone/Material/MI_Drone02_A"));
	UMaterialInterface* GunOriginal = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Ter/Enemy/Drone/Material/MI_Drone02_C"));
	Body->SetMaterial(0, BodyOriginal);
	Gun->SetMaterial(0, GunOriginal);
	Wing->SetMaterial(0, BodyOriginal);
	Hidden->SetVisibility(false);
	UMaterialInterface* Original = Body->GetMaterial(0);
	UMeshComponent* Meshes[] = { Body, Gun, Wing, Hidden };
	FTerDroneCorpseDissolve Dissolve = DroneClass->GetDefaultObject<ATerStrafeDrone>()->CorpseDissolve;
	Dissolve.Begin(GetTransientPackage(), Parent, Meshes);
	UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(Body->GetMaterial(0));
	if (!TestNotNull(TEXT("Corpse receives a dynamic material"), MID)) return false;
	TestTrue(TEXT("Body uses its original surface variant"), MID->Parent->GetName() == TEXT("MI_Drone02_A_CorpseGlitch"));
	TestTrue(TEXT("Gun retains its distinct surface"), Gun->GetMaterial(0) != MID);
	TestTrue(TEXT("Separate pieces still share identical surface MIDs"), Wing->GetMaterial(0) == MID);
	for (UStaticMeshComponent* Piece : { Body, Gun, Wing })
	{
		const float Offset = Piece->GetCustomPrimitiveData().Data[FTerDroneCorpseDissolve::StartOffsetDataIndex];
		TestTrue(TEXT("Each piece receives a bounded start offset"), Offset >= -1.0f && Offset <= 1.0f);
		const float Rate = Piece->GetCustomPrimitiveData().Data[FTerDroneCorpseDissolve::DurationRateDataIndex];
		TestTrue(TEXT("Each piece receives a duration between 70 and 130 percent"), Rate >= 1.0f / 1.3f && Rate <= 1.0f / 0.7f);
	}
	TestTrue(TEXT("Hidden meshes remain unchanged"), Hidden->GetMaterial(0) == Cube->GetMaterial(0));
	TArray<FMaterialParameterInfo> TextureNames;
	TArray<FGuid> TextureIds;
	BodyOriginal->GetAllTextureParameterInfo(TextureNames, TextureIds);
	for (const FMaterialParameterInfo& Info : TextureNames)
	{
		UTexture* Expected = nullptr;
		BodyOriginal->GetTextureParameterValue(FHashedMaterialParameterInfo(Info), Expected);
		TestTrue(TEXT("Original surface textures survive the swap"), MID->K2_GetTextureParameterValue(Info.Name) == Expected);
	}
	TestEqual(TEXT("Starts fully visible"), MID->K2_GetScalarParameterValue(TEXT("DissolveAmount")), 0.0f);
	for (UStaticMeshComponent* Piece : { Body, Gun, Wing }) TestTrue(TEXT("Early-jittered pieces are not hidden by the initial reset"), Piece->IsVisible());
	Dissolve.Update(0.5f);
	TestEqual(TEXT("Progress reaches the shader"), MID->K2_GetScalarParameterValue(TEXT("DissolveAmount")), 0.5f);
	Dissolve.Update(1.0f);
	TestEqual(TEXT("Finishes fully dissolved"), MID->K2_GetScalarParameterValue(TEXT("DissolveAmount")), 1.0f);
	Dissolve.Update(-1.0f);
	TestEqual(TEXT("Early pieces receive the full lead-in"), MID->K2_GetScalarParameterValue(TEXT("DissolveAmount")), -1.0f);
	Dissolve.Update(1.3f);
	TestEqual(TEXT("Late pieces can finish without global progress clamping"), MID->K2_GetScalarParameterValue(TEXT("DissolveAmount")), 1.3f);
	TestTrue(TEXT("Dissolving pieces refresh cached shadows"), Body->ShadowCacheInvalidationBehavior == EShadowCacheInvalidationBehavior::Always);
	Dissolve.Update(1.0f + 1.3f + KINDA_SMALL_NUMBER);
	for (UStaticMeshComponent* Piece : { Body, Gun, Wing })
		TestFalse(TEXT("Fully dissolved pieces leave the scene with their shadows"), Piece->IsVisible());
	Dissolve.Reset();
	for (UStaticMeshComponent* Piece : { Body, Gun, Wing }) TestTrue(TEXT("Pool reset shows pieces again"), Piece->IsVisible());
	TestTrue(TEXT("Pool reset restores shadow caching"), Body->ShadowCacheInvalidationBehavior == EShadowCacheInvalidationBehavior::Auto);
	TestFalse(TEXT("Pool reset ends the effect"), Dissolve.IsActive());
	TestEqual(TEXT("Pool reset clears the piece offset"), Body->GetCustomPrimitiveData().Data[FTerDroneCorpseDissolve::StartOffsetDataIndex], 0.0f);
	TestEqual(TEXT("Pool reset clears the piece speed"), Body->GetCustomPrimitiveData().Data[FTerDroneCorpseDissolve::DurationRateDataIndex], 1.0f);
	TestTrue(TEXT("Body restores original material"), Body->GetMaterial(0) == Original);
	TestTrue(TEXT("Gun restores original material"), Gun->GetMaterial(0) == GunOriginal);
	Dissolve.Begin(GetTransientPackage(), Parent, Meshes);
	TestTrue(TEXT("Next death reuses the MID"), Body->GetMaterial(0) == MID);
	TestEqual(TEXT("Next death restarts visible"), MID->K2_GetScalarParameterValue(TEXT("DissolveAmount")), 0.0f);
	Dissolve.Reset();

	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT
	{
		UPackage* Package = World->GetPackage();
		World->DestroyWorld(false);
		Package->SetDirtyFlag(false);
	};
	ATerStrafeDrone* Drone = World->SpawnActor<ATerStrafeDrone>(DroneClass);
	Drone->CachedDroneMesh = NewObject<USkeletalMeshComponent>(Drone);
	Drone->CachedDroneMesh->SetSkeletalMesh(LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Ter/Enemy/Drone/Mesh/SK_Drone02")));
	Drone->CurrentWreckLifetime = 2.5f;
	Drone->CustomTimeDilation = 10.0f;
	Drone->SetState(ETerStrafeDroneState::Wrecked);
	Drone->WreckStartTime = World->GetTimeSeconds() - 0.4;
	Drone->Tick(100.0f);
	TestFalse(TEXT("Large actor delta does not start the dissolve early"), Drone->CorpseDissolve.IsActive());
	Drone->WreckStartTime = World->GetTimeSeconds() - 1.75;
	Drone->Tick(100.0f);
	UMaterialInstanceDynamic* DroneMID = Cast<UMaterialInstanceDynamic>(Drone->CachedDroneMesh->GetMaterial(0));
	if (!TestNotNull(TEXT("Drone starts the material transition after its hold"), DroneMID)) return false;
	TestTrue(TEXT("Drone uses the carrier's one-second world-time progress"), FMath::IsNearlyEqual(DroneMID->K2_GetScalarParameterValue(TEXT("DissolveAmount")), 0.25f));
	Drone->WreckStartTime = World->GetTimeSeconds() - 2.6;
	Drone->Tick(0.01f);
	TestTrue(TEXT("Late pieces retain the corpse beyond the nominal end"), Drone->State == ETerStrafeDroneState::Wrecked);
	Drone->WreckStartTime = World->GetTimeSeconds() - 2.9;
	Drone->Tick(0.01f);
	TestTrue(TEXT("Long random durations retain the corpse until completion"), Drone->State == ETerStrafeDroneState::Wrecked);
	Drone->WreckStartTime = World->GetTimeSeconds() - 3.2;
	Drone->Tick(0.01f);
	TestTrue(TEXT("One-second late starts keep the corpse until their dissolve finishes"), Drone->State == ETerStrafeDroneState::Wrecked);
	Drone->WreckStartTime = World->GetTimeSeconds() - 3.9;
	Drone->Tick(0.01f);
	TestTrue(TEXT("Pooled drone restores its surface at completion"), Drone->State == ETerStrafeDroneState::Inactive && Drone->CachedDroneMesh->GetMaterial(0) == BodyOriginal);
	return true;
}

#endif
