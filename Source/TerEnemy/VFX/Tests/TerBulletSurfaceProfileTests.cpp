#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "VFX/TerBulletSurfaceProfile.h"
#include "PhysicalMaterials/PhysicalMaterial.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerBulletSurfaceProfileTest, "Ter.VFX.BulletSurface.Selection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerBulletSurfaceProfileTest::RunTest(const FString& Parameters)
{
	UTerBulletSurfaceProfile* Profile = NewObject<UTerBulletSurfaceProfile>();
	UPhysicalMaterial* Authored = NewObject<UPhysicalMaterial>();
	Authored->SurfaceType = SurfaceType6;
	UPhysicalMaterial* Equivalent = NewObject<UPhysicalMaterial>();
	Equivalent->SurfaceType = SurfaceType6;
	UPhysicalMaterial* Unmapped = NewObject<UPhysicalMaterial>();
	Unmapped->SurfaceType = SurfaceType7;
	Profile->Surfaces.AddDefaulted(); // Empty authoring rows must not match Default.
	FTerBulletSurfaceEntry& Metal = Profile->Surfaces.AddDefaulted_GetRef();
	Metal.PhysicalMaterial = Authored;
	TestTrue(TEXT("Exact material selects its row"), &Profile->FindEffect(Authored) == &Metal.Effect);
	TestTrue(TEXT("Different material with same surface selects its row"), &Profile->FindEffect(Equivalent) == &Metal.Effect);
	TestTrue(TEXT("Unmapped material uses fallback"), &Profile->FindEffect(Unmapped) == &Profile->DefaultEffect);
	TestTrue(TEXT("No physical material uses fallback"), &Profile->FindEffect(nullptr) == &Profile->DefaultEffect);
	TestTrue(TEXT("An intentionally empty matching effect does not fall through"), Profile->FindEffect(Equivalent).System == nullptr);
	return true;
}
#endif
