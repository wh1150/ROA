#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Boss/Projectile/TerBossMissileActor.h"
#include "Boss/Crunch/TerCrunchBossCharacter.h"
#include "Boss/TerBossAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystem/TerPlayerAttributeSet.h"
#include "Character/TerCharacter.h"
#include "Player/TerPlayerState.h"
#include "Combat/Component/TerPlayerCombatComponent.h"
#include "Combat/Component/TerDamageReceiverComponent.h"
#include "Combat/Component/TerPoiseComponent.h"
#include "Combat/TerCombatGameplayTags.h"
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

	FActorSpawnParameters PlayerSpawn;
	PlayerSpawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ATerCharacter* Player = World->SpawnActor<ATerCharacter>(Origin + FVector(0, 100, 0), FRotator(0, -90, 0), PlayerSpawn);
	ATerPlayerState* PlayerState = World->SpawnActor<ATerPlayerState>();
	UAbilitySystemComponent* PlayerASC = PlayerState->GetAbilitySystemComponent();
	PlayerASC->InitAbilityActorInfo(PlayerState, Player);
	PlayerASC->AddAttributeSetSubobject(PlayerState->GetPlayerAttributes());
	PlayerASC->SetNumericAttributeBase(UTerPlayerAttributeSet::GetMaxHealthAttribute(), 1000);
	PlayerASC->SetNumericAttributeBase(UTerPlayerAttributeSet::GetHealthAttribute(), 1000);
	PlayerASC->SetNumericAttributeBase(UTerPlayerAttributeSet::GetMaxPoiseAttribute(), 1000);
	PlayerASC->SetNumericAttributeBase(UTerPlayerAttributeSet::GetPoiseAttribute(), 1000);
	PlayerASC->SetNumericAttributeBase(UTerPlayerAttributeSet::GetMaxRegenerativeArmorAttribute(), 1000);
	PlayerASC->SetNumericAttributeBase(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute(), 1000);
	Player->GetPoiseComponent()->InitializeWithAbilitySystem(PlayerASC);
	Player->GetPlayerCombatComponent()->InitializeWithAbilitySystem(PlayerASC);
	Player->GetDamageReceiverComponent()->InitializeWithAbilitySystem(PlayerASC);
	Player->GetCapsuleComponent()->SetCollisionObjectType(TerObjectType::Player);
	Player->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Player->GetCapsuleComponent()->SetCollisionResponseToAllChannels(ECR_Overlap);
	const auto Explode = [&SpawnMissile]()
	{
		ABossMissileActor* Shot = SpawnMissile();
		Shot->Tick(Shot->FlightDuration);
	};
	PlayerASC->AddLooseGameplayTag(TerCombatGameplayTags::State_Guarding);
	Explode();
	TestTrue(TEXT("Ordinary guard cannot stop missile health damage"), PlayerState->GetPlayerAttributes()->GetHealth() < 1000);
	TestEqual(TEXT("Ordinary guard cannot suppress missile poise damage"), PlayerState->GetPlayerAttributes()->GetPoise(), 950.0f);
	PlayerASC->AddLooseGameplayTag(TerCombatGameplayTags::State_PerfectGuard);
	const float BeforePerfectGuard = PlayerState->GetPlayerAttributes()->GetHealth();
	const float SourcePoise = Source->Attributes->GetPoise();
	Explode();
	TestTrue(TEXT("Perfect guard cannot stop missile damage"), PlayerState->GetPlayerAttributes()->GetHealth() < BeforePerfectGuard);
	TestEqual(TEXT("Missiles do not trigger a perfect guard counter"), Source->Attributes->GetPoise(), SourcePoise);
	Player->GetPlayerCombatComponent()->BeginDodgeInvulnerability(10.0f, 0.0f, 1.0f);
	TestTrue(TEXT("The real dodge window opens"), Player->GetPlayerCombatComponent()->IsDodgeInvulnerable());
	const float DodgeHealth = PlayerState->GetPlayerAttributes()->GetHealth();
	const float DodgePoise = PlayerState->GetPlayerAttributes()->GetPoise();
	const float DodgeArmor = PlayerState->GetPlayerAttributes()->GetRegenerativeArmor();
	Explode();
	TestEqual(TEXT("Dodge invulnerability prevents health damage"), PlayerState->GetPlayerAttributes()->GetHealth(), DodgeHealth);
	TestEqual(TEXT("Dodge invulnerability prevents poise damage"), PlayerState->GetPlayerAttributes()->GetPoise(), DodgePoise);
	TestEqual(TEXT("Dodge invulnerability prevents armor damage"), PlayerState->GetPlayerAttributes()->GetRegenerativeArmor(), DodgeArmor);
	Player->GetPlayerCombatComponent()->EndDodgeInvulnerability();
	Explode();
	TestTrue(TEXT("Damage resumes after the dodge window closes"), PlayerState->GetPlayerAttributes()->GetHealth() < DodgeHealth);
	World->EndPlay(EEndPlayReason::Quit);
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#endif
