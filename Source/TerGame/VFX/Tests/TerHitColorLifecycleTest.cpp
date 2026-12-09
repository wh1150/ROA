#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "VFX/Hit/TerHitColorActor.h"
#include "VFX/Hit/TerHitColorProfile.h"
#include "Components/PostProcessComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/World.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "NiagaraComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerHitColorLifecycleTest, "Ter.VFX.HitColor.DodgeLifecycle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerHitColorLifecycleTest::RunTest(const FString& Parameters)
{
	UTerHitColorProfile* Profile = LoadObject<UTerHitColorProfile>(nullptr,
		TEXT("/Game/Ter/VFX/HitColor/DA_HitColorPreservation.DA_HitColorPreservation"));
	if (!TestNotNull(TEXT("Production profile"), Profile)
		|| !TestNotNull(TEXT("Production capture mask collection"), Profile->CaptureSettings.Get())) return false;
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	// A dodge can begin before the first hit creates a capture actor.
	ATerHitColorActor::SetPreservationActive(World, true);
	auto* Capture = World->SpawnActor<ATerHitColorActor>();
	Capture->Initialize(Profile);
	auto* Effect = NewObject<UNiagaraComponent>(Capture);
	Capture->RegisterEffect(Effect);
	TestTrue(TEXT("First hit during dodge uses capture"), Effect->bVisibleInSceneCaptureOnly != 0);
	float Mask = -1.f;
	World->GetParameterCollectionInstance(Profile->CaptureSettings)->GetScalarParameterValue(TEXT("CaptureActive"), Mask);
	TestEqual(TEXT("Capture material depth mask enabled"), Mask, 1.f);
	ATerHitColorActor::SetPreservationActive(World, false);
	TestFalse(TEXT("Surviving hit returns to main scene"), Effect->bVisibleInSceneCaptureOnly != 0);
	TestTrue(TEXT("Surviving hit restores main-pass rendering"), Effect->bRenderInMainPass != 0);
	TestEqual(TEXT("Old render target cannot remain composited"), Capture->Composite->BlendWeight, 0.f);
	World->GetParameterCollectionInstance(Profile->CaptureSettings)->GetScalarParameterValue(TEXT("CaptureActive"), Mask);
	TestEqual(TEXT("Normal rendering bypasses stale depth target"), Mask, 0.f);
	auto* NormalEffect = NewObject<UNiagaraComponent>(Capture);
	Capture->RegisterEffect(NormalEffect);
	TestFalse(TEXT("Hit spawned outside dodge renders normally"), NormalEffect->bVisibleInSceneCaptureOnly != 0);
	ATerHitColorActor::SetPreservationActive(World, true);
	TestTrue(TEXT("An existing hit transitions into dodge without respawn"), NormalEffect->bVisibleInSceneCaptureOnly != 0);
	TestEqual(TEXT("Color capture uses half width and height"), Capture->ColorCapture->MainViewResolutionDivisor, FIntPoint(2, 2));
	TestFalse(TEXT("Color capture does not run TSR"), Capture->ColorCapture->ShowFlags.TemporalAA != 0);
	// A completed component can be returned to a Niagara pool before dodge ends.
	// Its old capture-only flag must not leak into the next use of that component.
	NormalEffect->DeactivateImmediate();
	Capture->Tick(0.f);
	TestFalse(TEXT("Retired pooled effect is no longer capture-only"), NormalEffect->bVisibleInSceneCaptureOnly != 0);
	TestTrue(TEXT("Retired pooled effect restores main-pass rendering"), NormalEffect->bRenderInMainPass != 0);
	TestEqual(TEXT("No live hits disables compositing"), Capture->Composite->BlendWeight, 0.f);
	Capture->EndPlay(EEndPlayReason::EndPlayInEditor);
	TestFalse(TEXT("Teardown restores tracked effects"), NormalEffect->bVisibleInSceneCaptureOnly != 0);
	TestFalse(TEXT("Teardown clears world state"), ATerHitColorActor::PreservationWorlds.Contains(World));
	World->DestroyWorld(false);
	return true;
}
#endif
