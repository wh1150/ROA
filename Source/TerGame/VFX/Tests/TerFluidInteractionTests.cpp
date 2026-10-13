#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "VFX/TerFluidInteractionProfile.h"
#include "Curves/CurveFloat.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerFluidRecoveryTest, "Ter.VFX.FluidInteraction.Recovery", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerFluidRecoveryTest::RunTest(const FString& Parameters)
{
	auto* Profile = NewObject<UTerFluidInteractionProfile>();
	float Previous = 0;
	for (int32 I = 0; I <= 100; ++I)
	{
		const float Recovery = Profile->GetRecovery(I / 100.f);
		TestTrue(TEXT("Default recovery must contract monotonically"), Recovery >= Previous && Recovery <= 1);
		Previous = Recovery;
	}
	TestEqual(TEXT("Recovery completes exactly; no lingering source blocker"), Profile->GetRecovery(1), 1.f);
	const float EarlyClosure = Profile->GetRecovery(.25f) - Profile->GetRecovery(0);
	const float LateClosure = Profile->GetRecovery(1) - Profile->GetRecovery(.75f);
	TestTrue(TEXT("A small remaining hole contracts more slowly than the initial large hole"), LateClosure < EarlyClosure * .25f);
	Profile->RecoveryCurve = NewObject<UCurveFloat>(Profile);
	Profile->RecoveryCurve->FloatCurve.AddKey(0, .3f);
	Profile->RecoveryCurve->FloatCurve.AddKey(1, .8f);
	TestEqual(TEXT("Artist curve cannot leave a nonzero starting recovery"), Profile->GetRecovery(0), 0.f);
	TestEqual(TEXT("Artist curve cannot leave a permanent hole at the end"), Profile->GetRecovery(1), 1.f);
	Profile->Shape = ETerFluidShape::Semicircle;
	TestEqual(TEXT("Sword arc affects its forward half"), Profile->SampleShape(FVector2D(.5, 0)), 1.f);
	TestEqual(TEXT("Sword arc leaves the rear half unchanged"), Profile->SampleShape(FVector2D(-.5, 0)), 0.f);
	Profile->Shape = ETerFluidShape::MeshFootprint;
	TestFalse(TEXT("Unbaked mesh cannot silently become a circular interaction"), Profile->HasValidFootprint());
	TestEqual(TEXT("Unbaked mesh produces no velocity"), Profile->SampleShape(FVector2D::ZeroVector), 0.f);
	return true;
}
#endif
