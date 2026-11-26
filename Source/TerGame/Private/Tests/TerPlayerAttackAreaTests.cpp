#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Player/Combat/PlayerAttack/TerAnimNotifyState_PlayerAttack.h"
#include "Player/Combat/PlayerAttack/TerPlayerAttackComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerPlayerAttackAreaTest,
	"Ter.Combat.PlayerAttack.AreaShapes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerPlayerAttackAreaTest::RunTest(const FString& Parameters)
{
	const UWorld::InitializationValues Values = UWorld::InitializationValues().AllowAudioPlayback(false)
		.CreatePhysicsScene(true).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
	if (!TestNotNull(TEXT("Test world exists"), World)) return false;
	AActor* Owner = World->SpawnActor<AActor>();
	USceneComponent* Root = NewObject<USceneComponent>(Owner);
	Owner->SetRootComponent(Root);
	Root->RegisterComponent();
	USkeletalMeshComponent* AnimationMesh = NewObject<USkeletalMeshComponent>(Owner);
	AnimationMesh->SetupAttachment(Root);
	AnimationMesh->SetRelativeLocation(FVector(0.0, 0.0, -88.0));
	AnimationMesh->SetRelativeRotation(FRotator(0.0, -90.0, 0.0));
	AnimationMesh->RegisterComponent();
	UTerPlayerAttackComponent* Attack = NewObject<UTerPlayerAttackComponent>(Owner);
	Attack->RegisterComponent();
	Attack->DebugSettings.bShowTrace = false;
	for (const FVector& Location : { FVector(150.0, 0.0, 0.0), FVector(100.0, 60.0, 0.0), FVector(400.0, 0.0, 0.0) })
	{
		AActor* Target = World->SpawnActor<AActor>();
		UBoxComponent* Collision = NewObject<UBoxComponent>(Target);
		Target->SetRootComponent(Collision);
		Collision->SetBoxExtent(FVector(10.0));
		Collision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Collision->SetCollisionObjectType(ECC_WorldDynamic);
		Collision->SetCollisionResponseToAllChannels(ECR_Overlap);
		Target->SetActorLocation(Location);
		Collision->RegisterComponent();
	}
	int32 BladeSamples = 0;
	Attack->OnBladeSampled.AddLambda([&BladeSamples](const FVector&, const FVector&) { ++BladeSamples; });
	UTerAnimNotifyState_PlayerAttack* Source = NewObject<UTerAnimNotifyState_PlayerAttack>(Owner);
	FTerPlayerAttackRequest Request;
	Request.Source = Source;
	Request.AnimationMesh = AnimationMesh;
	Request.AreaTransform = FTransform(FVector(0.0, 100.0, 88.0));
	Request.SphereRadius = 80.0f;
	Request.BoxSize = FVector(140.0, 40.0, 40.0);
	for (const ETerPlayerAttackShape Shape : { ETerPlayerAttackShape::Sphere, ETerPlayerAttackShape::Box })
	{
		Owner->SetActorLocation(FVector::ZeroVector);
		Request.Shape = Shape;
		TestTrue(TEXT("Area starts without a weapon or TraceData"), Attack->StartTrace(Request));
		const int32 InitialHits = Shape == ETerPlayerAttackShape::Sphere ? 2 : 1;
		TestEqual(TEXT("Initial overlap respects the selected shape"), Attack->GetDebugHitCount(), InitialHits);
		Attack->UpdateTrace(Source, Request.EventReference);
		TestEqual(TEXT("The same target is hit once per interval"), Attack->GetDebugHitCount(), InitialHits);
		Owner->SetActorLocation(FVector(600.0, 0.0, 0.0));
		Attack->UpdateTrace(Source, Request.EventReference);
		TestEqual(TEXT("A fast move hits a target between frames"), Attack->GetDebugHitCount(), InitialHits + 1);
		TestEqual(TEXT("Area does not generate blade scar samples"), BladeSamples, 0);
		Attack->EndTrace(Source);
		TestFalse(TEXT("The interval is closed"), Attack->IsTracing());
	}
	Request.Shape = ETerPlayerAttackShape::Box;
	Request.BoxSize.X = -1.0;
	TestFalse(TEXT("Invalid box dimensions are rejected"), Attack->StartTrace(Request));
	Request.Shape = ETerPlayerAttackShape::Sphere;
	Request.SphereRadius = 0.0f;
	TestFalse(TEXT("Invalid sphere radius is rejected"), Attack->StartTrace(Request));
	World->DestroyWorld(false);
	return true;
}

#endif
