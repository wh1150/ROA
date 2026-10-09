#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Boss/Crunch/CrunchBossCharacter.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Physics/TerPhysics.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCrunchPawnPushTest, "Ter.Boss.CrunchPawnPush",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCrunchPawnPushTest::RunTest(const FString& Parameters)
{
	UClass* BossClass = LoadClass<ACrunchBossCharacter>(nullptr,
		TEXT("/Game/Ter/Boss/Crunch/BP_BossCrunch.BP_BossCrunch_C"));
	if (!TestNotNull(TEXT("Crunch Blueprint"), BossClass)) return false;
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT
	{
		World->EndPlay(EEndPlayReason::Quit);
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	};
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();
	ACrunchBossCharacter* Boss = World->SpawnActor<ACrunchBossCharacter>(BossClass);
	ACharacter* Player = World->SpawnActor<ACharacter>(FVector(1000.0f, 0.0f, 0.0f), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Crunch spawned"), Boss) || !TestNotNull(TEXT("Contact character spawned"), Player)) return false;
	if (!Boss->HasActorBegunPlay()) Boss->DispatchBeginPlay();
	Player->GetCapsuleComponent()->SetCollisionObjectType(TerObjectType::Player);
	Player->GetCapsuleComponent()->SetCollisionResponseToAllChannels(ECR_Block);
	UCharacterMovementComponent* Movement = Boss->GetCharacterMovement();
	const FVector Start = Boss->GetActorLocation();
	const float ContactDistance = Boss->GetCapsuleComponent()->GetScaledCapsuleRadius()
		+ Player->GetCapsuleComponent()->GetScaledCapsuleRadius() - 10.0f;
	Player->SetActorLocation(Start + FVector(ContactDistance, 0.0f, 0.0f));
	FHitResult Hit;
	Movement->SafeMoveUpdatedComponent(FVector(0.0f, 0.0f, -1.0f), Boss->GetActorQuat(), true, Hit);
	TestTrue(TEXT("Contact reproduces initial pawn penetration"), Hit.bStartPenetrating && Hit.GetActor() == Player);
	const float BossPushDistance = FVector::Dist2D(Start, Boss->GetActorLocation());
	AddInfo(FString::Printf(TEXT("Crunch pawn depenetration displacement: %.4f cm"), BossPushDistance));
	TestTrue(TEXT("Pawn contact does not displace Crunch"), BossPushDistance < 0.01f);

	FHitResult PlayerHit;
	Player->GetCharacterMovement()->SafeMoveUpdatedComponent(FVector(0.0f, 0.0f, -1.0f), Player->GetActorQuat(), true, PlayerHit);
	TestTrue(TEXT("Player can resolve the overlap instead"), Player->GetActorLocation().X > Start.X + ContactDistance + 1.0f);
	Player->SetActorLocation(Start + FVector(1000.0f, 0.0f, 0.0f));
	Boss->SetActorLocation(Start);
	Movement->SafeMoveUpdatedComponent(FVector(0.0f, 20.0f, 0.0f), Boss->GetActorQuat(), true, Hit);
	TestTrue(TEXT("Crunch retains its own movement"), FMath::IsNearlyEqual(Boss->GetActorLocation().Y, Start.Y + 20.0f, 0.01f));

	Boss->SetActorLocation(Start);
	AActor* Wall = World->SpawnActor<AActor>();
	UBoxComponent* WallBox = NewObject<UBoxComponent>(Wall);
	Wall->SetRootComponent(WallBox);
	WallBox->SetBoxExtent(FVector(50.0f, 500.0f, 500.0f));
	WallBox->SetCollisionProfileName(TEXT("BlockAll"));
	WallBox->RegisterComponent();
	Wall->SetActorLocation(Start + FVector(Boss->GetCapsuleComponent()->GetScaledCapsuleRadius() + 40.0f, 0.0f, 0.0f));
	Movement->SafeMoveUpdatedComponent(FVector(0.0f, 0.0f, -1.0f), Boss->GetActorQuat(), true, Hit);
	TestTrue(TEXT("World geometry still resolves penetration"), Boss->GetActorLocation().X < Start.X - 1.0f);
	return true;
}

#endif
