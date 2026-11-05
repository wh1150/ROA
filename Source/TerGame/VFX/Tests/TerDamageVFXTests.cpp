#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "VFX/TerDamageVFXComponent.h"
#include "VFX/TerDamageVFXProfile.h"
#include "AI/Combat/TerAIHurtboxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDamageVFXTest, "Ter.VFX.DamageStages",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDamageVFXTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	AActor* Owner = World->SpawnActor<AActor>();
	auto* Mesh = NewObject<USkeletalMeshComponent>(Owner);
	Owner->SetRootComponent(Mesh);
	Mesh->SetSkeletalMeshAsset(LoadObject<USkeletalMesh>(nullptr,
		TEXT("/Game/ParagonCrunch/Characters/Heroes/Crunch/Skins/Teir_1/Military/Meshes/Crunch_Military.Crunch_Military")));
	Mesh->RegisterComponent();
	auto* VFX = NewObject<UTerDamageVFXComponent>(Owner);
	VFX->Profile = NewObject<UTerDamageVFXProfile>();
	VFX->RegisterComponent();
	FTerDamageVFXSite Body;
	Body.SiteId = TEXT("Body"); Body.SocketName = TEXT("root"); Body.Region = EAIHitRegion::Body;
	FTerDamageVFXSite Arm = Body;
	Arm.SiteId = TEXT("Arm"); Arm.Region = EAIHitRegion::LeftArm;
	Arm.Offset.SetLocation(FVector(500, 0, 0));
	FTerDamageVFXSite Invalid = Body;
	Invalid.SocketName = TEXT("MissingSocket");
	VFX->Profile->Sites = { Invalid, Body, Arm };
	// Deliberately unordered, to catch reliance on the editor's array order.
	for (float Ratio : { 0.25f, 0.65f, 0.15f, 0.5f })
	{
		FTerDamageVFXStage Stage; Stage.HealthRatio = Ratio;
		VFX->Profile->Stages.Add(Stage);
	}
	VFX->Initialize(Mesh);
	auto* Hurtbox = NewObject<UAIHurtboxComponent>(Owner);
	Hurtbox->Region = EAIHitRegion::LeftArm;
	FHitResult Hit; Hit.Component = Hurtbox; Hit.ImpactPoint = FVector::ZeroVector;
	VFX->ProcessHealthDamage(100, 65, 100, &Hit);
	auto States = VFX->GetDamageVFXStates();
	TestEqual(TEXT("Exact 65% boundary starts one site"), States.Num(), 1);
	if (States.Num() == 1)
	{
		TestEqual(TEXT("Hit region wins over closer body; invalid socket ignored"), States[0].SiteIndex, 2);
		TestEqual(TEXT("65% stage selected despite unordered array"), States[0].StageIndex, 1);
	}
	VFX->ProcessHealthDamage(65, 70, 100, &Hit);
	VFX->ProcessHealthDamage(70, 64, 100, &Hit);
	TestEqual(TEXT("Healing then recrossing does not duplicate"), VFX->GetDamageVFXStates().Num(), 1);
	VFX->ProcessHealthDamage(64, 20, 100, &Hit);
	States = VFX->GetDamageVFXStates();
	if (States.Num() == 1) TestEqual(TEXT("Large hit upgrades once to strongest crossed stage"), States[0].StageIndex, 0);
	Hurtbox->Region = EAIHitRegion::Body;
	VFX->ProcessHealthDamage(20, 15, 100, &Hit);
	TestEqual(TEXT("New damaged site preserves the previous site"), VFX->GetDamageVFXStates().Num(), 2);
	const auto StatesBeforeDeath = VFX->GetDamageVFXStates();
	VFX->ProcessHealthDamage(15, 0, 100, &Hit);
	States = VFX->GetDamageVFXStates();
	if (TestEqual(TEXT("Death preserves persistent effects"), States.Num(), StatesBeforeDeath.Num()))
	{
		for (int32 Index = 0; Index < States.Num(); ++Index)
		{
			TestEqual(TEXT("Death preserves the damaged socket"), States[Index].SiteIndex, StatesBeforeDeath[Index].SiteIndex);
			TestEqual(TEXT("Death preserves the active stage"), States[Index].StageIndex, StatesBeforeDeath[Index].StageIndex);
			TestTrue(TEXT("Death marks every existing site for corpse presentation"), States[Index].bOwnerDead);
		}
	}
	VFX->ResetDamageVFX();
	TestEqual(TEXT("Explicit reset still clears corpse effects"), VFX->GetDamageVFXStates().Num(), 0);
	VFX->ProcessHealthDamage(100, 10, 100, nullptr);
	States = VFX->GetDamageVFXStates();
	TestEqual(TEXT("Reset rearms thresholds and missing hit uses nearest valid site"), States.Num(), 1);
	if (States.Num() == 1) TestFalse(TEXT("Reset starts living presentation again"), States[0].bOwnerDead);
	if (States.Num() == 1) TestEqual(TEXT("All thresholds crossed picks 15% only"), States[0].StageIndex, 2);
	TestFalse(TEXT("No component tick"), VFX->PrimaryComponentTick.bCanEverTick);
	VFX->ResetDamageVFX();
	VFX->Profile->Stages[2].bSpreadToUnusedSites = true;
	VFX->ProcessHealthDamage(100, 25, 100, &Hit);
	VFX->ProcessHealthDamage(25, 15, 100, &Hit);
	States = VFX->GetDamageVFXStates();
	TestEqual(TEXT("Additional stage preserves the first site even with repeated hits"), States.Num(), 2);
	if (States.Num() == 2)
	{
		TestNotEqual(TEXT("Additional stage selects a different valid socket"), States[0].SiteIndex, States[1].SiteIndex);
		TestEqual(TEXT("Previous burning stage remains"), States[0].StageIndex, 0);
	}
	VFX->ResetDamageVFX();
	VFX->Profile->Sites = { Body };
	VFX->ProcessHealthDamage(100, 25, 100, &Hit);
	VFX->ProcessHealthDamage(25, 15, 100, &Hit);
	States = VFX->GetDamageVFXStates();
	TestEqual(TEXT("Full site list falls back without losing the final stage"), States.Num(), 1);
	if (States.Num() == 1) TestEqual(TEXT("Fallback upgrades existing site"), States[0].StageIndex, 2);
	VFX->ResetDamageVFX();
	FTerDamageVFXSite Far = Body;
	Far.SiteId = TEXT("Far"); Far.Offset.SetLocation(FVector(1000, 0, 0));
	VFX->Profile->Sites = { Body, Arm, Far };
	VFX->ProcessHealthDamage(100, 25, 100, &Hit);
	VFX->ProcessHealthDamage(25, 15, 100, &Hit);
	States = VFX->GetDamageVFXStates();
	TestEqual(TEXT("Spread retains both stages"), States.Num(), 2);
	if (States.Num() == 2) TestEqual(TEXT("Additional fire chooses the farthest unused site"), States[1].SiteIndex, 2);
	VFX->ResetDamageVFX();
	VFX->Profile->Stages[1].bSpreadToUnusedSites = true;
	VFX->ProcessHealthDamage(100, 65, 100, &Hit);
	States = VFX->GetDamageVFXStates();
	TestEqual(TEXT("Random first spread stage creates one site"), States.Num(), 1);
	if (States.Num() == 1) TestTrue(TEXT("Random first site is valid"), VFX->Profile->Sites.IsValidIndex(States[0].SiteIndex));
	VFX->ResetDamageVFX();
	VFX->Profile->Stages[0].AllowedSiteIds = { Arm.SiteId };
	VFX->Profile->Stages[2].AllowedSiteIds = { Arm.SiteId };
	VFX->ProcessHealthDamage(100, 25, 100, &Hit);
	States = VFX->GetDamageVFXStates();
	if (TestEqual(TEXT("Restricted stage produces one site"), States.Num(), 1))
		TestEqual(TEXT("Fire excludes closer body and distant disallowed site"), States[0].SiteIndex, 1);
	VFX->ProcessHealthDamage(25, 15, 100, &Hit);
	States = VFX->GetDamageVFXStates();
	if (TestEqual(TEXT("Occupied allowed site stays restricted during fallback"), States.Num(), 1))
		TestEqual(TEXT("Fallback never selects torso"), States[0].SiteIndex, 1);
	VFX->ResetDamageVFX();
	VFX->Profile->Stages[0].AllowedSiteIds = { FName(TEXT("MissingSite")) };
	VFX->ProcessHealthDamage(100, 25, 100, &Hit);
	TestEqual(TEXT("Invalid allowlist does not silently permit torso"), VFX->GetDamageVFXStates().Num(), 0);
	World->DestroyWorld(false);
	return true;
}
#endif
