#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Boss/Projectile/TerBossMissileActor.h"
#include "Boss/Crunch/TerCrunchBossCharacter.h"
#include "Boss/TerBossAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Physics/TerPhysics.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBossMissileDamageTest, "Ter.Boss.MissileDamage",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBossMissileDamageTest::RunTest(const FString& Parameters)
{
	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr,
		TEXT("/Game/ParagonCrunch/Characters/Heroes/Crunch/Meshes/Crunch.Crunch"));
	if (!TestNotNull(TEXT("Crunch mesh exists"), Mesh)) { return false; }
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();
	const auto SpawnTarget = [World, Mesh](FVector Location)
	{
		const FTransform Transform(Location);
		ACrunchBossCharacter* Actor = World->SpawnActorDeferred<ACrunchBossCharacter>(
			ACrunchBossCharacter::StaticClass(), Transform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		Actor->GetMesh()->SetSkeletalMesh(Mesh);
		Actor->FinishSpawning(Transform);
		if (!Actor->HasActorBegunPlay()) { Actor->DispatchBeginPlay(); }
		Actor->GetAbilitySystemComponent()->InitAbilityActorInfo(Actor, Actor);
		Actor->GetCharacterMovement()->DisableMovement();
		Actor->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Actor->GetCapsuleComponent()->SetCollisionObjectType(TerObjectType::Player);
		Actor->GetCapsuleComponent()->SetCollisionResponseToAllChannels(ECR_Overlap);
		return Actor;
	};
	const FVector Origin(0, 0, 100);
	ACrunchBossCharacter* Source = SpawnTarget(Origin);
	ACrunchBossCharacter* Target = SpawnTarget(Origin + FVector(100, 0, 0));
	ACrunchBossCharacter* Outside = SpawnTarget(Origin + FVector(500, 0, 0));
	USphereComponent* ExtraHurtbox = NewObject<USphereComponent>(Target);
	ExtraHurtbox->InitSphereRadius(50);
	ExtraHurtbox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	ExtraHurtbox->SetCollisionObjectType(TerObjectType::Player);
	ExtraHurtbox->SetCollisionResponseToAllChannels(ECR_Overlap);
	ExtraHurtbox->SetupAttachment(Target->GetRootComponent());
	ExtraHurtbox->RegisterComponent();
	const float HealthBefore = Target->Attributes->GetHealth();
	const float PoiseBefore = Target->Attributes->GetPoise();
	const float SourceHealth = Source->Attributes->GetHealth();
	const float OutsideHealth = Outside->Attributes->GetHealth();
	const auto SpawnMissile = [World, Source, Origin]()
	{
		FActorSpawnParameters Params;
		Params.Owner = Source;
		Params.Instigator = Source;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ABossMissileActor* Missile = World->SpawnActor<ABossMissileActor>(Origin + FVector(0, 0, 500), FRotator::ZeroRotator, Params);
		Missile->ExplosionRadius = 200;
		Missile->ExplosionDamage = 15;
		Missile->ExplosionPoiseDamage = 50;
		Missile->Launch(Origin);
		return Missile;
	};
	ABossMissileActor* Missile = SpawnMissile();
	TestEqual(TEXT("Launch alone does not deal damage"), Target->Attributes->GetHealth(), HealthBefore);
	Missile->Tick(Missile->FlightDuration);
	TestEqual(TEXT("Impact deals one hit despite multiple hurtboxes"), Target->Attributes->GetHealth(), HealthBefore - 15);
	TestEqual(TEXT("Impact applies poise damage"), Target->Attributes->GetPoise(), PoiseBefore - 50);
	TestEqual(TEXT("Source is excluded from its own blast"), Source->Attributes->GetHealth(), SourceHealth);
	TestEqual(TEXT("Targets outside the radius are unharmed"), Outside->Attributes->GetHealth(), OutsideHealth);
	Missile->Tick(Missile->FlightDuration);
	TestEqual(TEXT("The same missile cannot explode twice"), Target->Attributes->GetHealth(), HealthBefore - 15);
	ABossMissileActor* Removed = SpawnMissile();
	Removed->Destroy();
	TestEqual(TEXT("Removing a flying missile does not explode it"), Target->Attributes->GetHealth(), HealthBefore - 15);
	ABossMissileActor* Second = SpawnMissile();
	Second->Tick(Second->FlightDuration);
	TestEqual(TEXT("Another missile can deal its own hit"), Target->Attributes->GetHealth(), HealthBefore - 30);
	World->EndPlay(EEndPlayReason::Quit);
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#endif
