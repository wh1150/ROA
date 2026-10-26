#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "VFX/TerFluidInteractionProfile.h"
#include "Curves/CurveFloat.h"
#include "VFX/TerFluidInteractionSubsystem.h"
#include "VFX/TerFluidInteractionReceiverComponent.h"
#include "VFX/TerFluidInteractionComponent.h"
#include "NiagaraDataChannelAsset.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "VFX/TerFluidTrailPath.h"
#include "Animation/AnimMontage.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/SceneComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerFluidReceiverCacheTest, "Ter.VFX.FluidInteraction.ReceiverCache", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerFluidReceiverCacheTest::RunTest(const FString& Parameters)
{
	auto* Receiver = NewObject<UTerFluidInteractionReceiverComponent>();
	auto* Component = NewObject<USceneComponent>();
	FProperty* Property = Receiver->FluidProperty(Component, TEXT("bAutoActivate"));
	TestNotNull(TEXT("Reflected component field is available"), Property);
	TestEqual(TEXT("Repeated lookup resolves the cached field"), Receiver->FluidProperty(Component, TEXT("bAutoActivate")), Property);
	TestEqual(TEXT("The class cache contains one entry"), Receiver->FluidProperties.Num(), 1);
	TestNull(TEXT("Missing optional fields remain supported"), Receiver->FluidProperty(Component, TEXT("TerMissingField")));
	Receiver->FluidProperty(Receiver, TEXT("bAutoActivate"));
	TestEqual(TEXT("Changing the component class invalidates old entries"), Receiver->FluidProperties.Num(), 1);

	auto* Material = UMaterialInstanceDynamic::Create(UMaterial::GetDefaultMaterial(MD_Surface), Receiver);
	Receiver->PreviousTrailMaterial = Material;
	Receiver->PreviousTrailSlots = 2;
	Material->SetVectorParameterValue(TEXT("TerTrailStartRadius0"), FLinearColor(1, 2, 3, 100));
	Material->SetVectorParameterValue(TEXT("TerTrailStartRadius1"), FLinearColor(1, 2, 3, 100));
	Receiver->UpdateTrailMasks();
	FLinearColor Value;
	Material->GetVectorParameterValue(TEXT("TerTrailStartRadius1"), Value);
	TestTrue(TEXT("Disabling/changing the volume material clears old trail slots"), Value == FLinearColor::Transparent);
	TestEqual(TEXT("No old trail slots remain active"), Receiver->PreviousTrailSlots, 0);
	Receiver->PreviousDomeMaterial = Material;
	Receiver->PreviousDomeSlots = 1;
	Material->SetVectorParameterValue(TEXT("TerDomeCenterRadius0"), FLinearColor(1, 2, 3, 100));
	Receiver->UpdateHemisphereMasks(nullptr, {}, 0);
	Material->GetVectorParameterValue(TEXT("TerDomeCenterRadius0"), Value);
	TestTrue(TEXT("Disabling/changing the volume material clears old dome slots"), Value == FLinearColor::Transparent);
	TestEqual(TEXT("No old dome slots remain active"), Receiver->PreviousDomeSlots, 0);
	Receiver->StopInteractions();
	TestFalse(TEXT("An empty receiver stays unticked"), Receiver->IsComponentTickEnabled());
	return true;
}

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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerFluidRegistryTest, "Ter.VFX.FluidInteraction.RuntimeRegistry", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerFluidRegistryTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();
	auto* Registry = World->GetSubsystem<UTerFluidInteractionSubsystem>();
	AActor* Smoke = World->SpawnActor<AActor>();
	if (!Smoke->HasActorBegunPlay()) { Smoke->DispatchBeginPlay(); }
	auto* Receiver = NewObject<UTerFluidInteractionReceiverComponent>(Smoke);
	Receiver->RegisterComponent();
	TestEqual(TEXT("Runtime component registers without any placed manager"), Registry->GetReceiverCount(), 1);
	Registry->RegisterReceiver(Receiver);
	TestEqual(TEXT("Repeated registration is idempotent"), Registry->GetReceiverCount(), 1);
	AActor* Attacker = World->SpawnActor<AActor>();
	auto* Attack = NewObject<UTerFluidInteractionComponent>(Attacker);
	Attack->RegisterComponent();
	TestFalse(TEXT("No profile safely does nothing"), Attack->TriggerInteraction(FTransform::Identity));
	Attack->DefaultProfile = NewObject<UTerFluidInteractionProfile>();
	TestFalse(TEXT("Unready smoke does not allocate a mask or accept an attack"), Attack->TriggerInteraction(FTransform::Identity));
	TestNull(TEXT("Unready receiver has no mask RT"), Receiver->GetMaskRenderTarget());
	auto* Channel = NewObject<UNiagaraDataChannelAsset>();
	const FGuid Impulse = FGuid::NewGuid();
	TestTrue(TEXT("First container can publish a shared-channel impulse"), Registry->ClaimVelocityWrite(Impulse, Channel));
	TestFalse(TEXT("Another container cannot double the same impulse"), Registry->ClaimVelocityWrite(Impulse, Channel));
	TestTrue(TEXT("Independent simultaneous attack is not suppressed"), Registry->ClaimVelocityWrite(FGuid::NewGuid(), Channel));
	TestTrue(TEXT("Different channels each receive the impulse"), Registry->ClaimVelocityWrite(Impulse, NewObject<UNiagaraDataChannelAsset>()));
	Smoke->Destroy();
	TestEqual(TEXT("Destroying runtime smoke unregisters the receiver"), Registry->GetReceiverCount(), 0);
	TestFalse(TEXT("Attacking after smoke removal is safe"), Attack->TriggerInteraction(FTransform::Identity));
	World->EndPlay(EEndPlayReason::Quit);
	GEngine->DestroyWorldContext(World);
	World->GetOutermost()->SetDirtyFlag(false);
	World->DestroyWorld(false);
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerFluidTrailPathTest, "Ter.VFX.FluidInteraction.AuthoredPath", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerFluidTrailPathTest::RunTest(const FString& Parameters)
{
	auto* Path = NewObject<UTerFluidTrailPath>();
	TestFalse(TEXT("Empty path cannot replace a working trail"), Path->IsValidPath());
	Path->Montage = NewObject<UAnimMontage>();
	Path->Profile = NewObject<UTerFluidInteractionProfile>();
	Path->SocketName = TEXT("hand_l");
	for (int32 I = 0; I < 3; ++I)
	{
		FTerFluidTrailPoint Point;
		Point.Position = FVector(I * 100, I == 1 ? 100 : 0, 100);
		Point.Time = I * .5f;
		Path->Points.Add(Point);
	}
	TestTrue(TEXT("A curved, timed path is accepted"), Path->IsValidPath());
	TestTrue(TEXT("Beginning fills before the end"), Path->GetSegmentStrength(0, .1f) < Path->GetSegmentStrength(1, .1f));
	Path->bRecoverFromEnd = true;
	TestTrue(TEXT("Recovery direction is reversible"), Path->GetSegmentStrength(1, .1f) < Path->GetSegmentStrength(0, .1f));
	TestEqual(TEXT("Every segment starts fully cleared"), Path->GetSegmentStrength(1, 0), 1.f);
	TestEqual(TEXT("Every segment fully recovers"), Path->GetSegmentStrength(0, 1), 0.f);
	Path->Points[1].Time = 0;
	TestFalse(TEXT("Duplicate sample times cannot cause division by zero"), Path->IsValidPath());
	Path->Points[1].Time = .5f;
	Path->Points[1].Radius = 0;
	TestFalse(TEXT("Zero radius is rejected"), Path->IsValidPath());
	return true;
}
#endif
