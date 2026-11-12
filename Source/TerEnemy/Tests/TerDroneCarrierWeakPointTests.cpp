#if WITH_DEV_AUTOMATION_TESTS

#include "Character/TerDroneCarrierSphere.h"
#include "Character/TerStrafeDrone.h"
#include "Common/TerDroneCarrierDeathComponent.h"
#include "AbilitySystem/TerAbilitySystemComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/ChildActorComponent.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Data/TerEnemyAttributeSet.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UObject/Package.h"
#include "UObject/Script.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDroneCarrierWeakPointTest, "Ter.Drone.CarrierWeakPoint",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDroneCarrierWeakPointTest::RunTest(const FString& Parameters)
{
	// This isolated world does not run BeginPlay; allow the native dynamic death delegate to execute.
	FEditorScriptExecutionGuard ScriptGuard;
	UClass* BP = LoadClass<ATerDroneCarrierSphere>(nullptr, TEXT("/Game/Ter/Enemy/DroneCarrier/Blueprint/BP_DroneCarrierSphere.BP_DroneCarrierSphere_C"));
	if (!TestNotNull(TEXT("Sphere blueprint"), BP)) return false;
	UTerDroneCarrierDeathComponent* Template = BP->GetDefaultObject<AActor>()->FindComponentByClass<UTerDroneCarrierDeathComponent>();
	if (!TestNotNull(TEXT("Authored shell configuration"), Template)) return false;
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT
	{
		UPackage* Package = World->GetPackage();
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
		Package->SetDirtyFlag(false);
	};
	ATerDroneCarrierSphere* Sphere = World->SpawnActor<ATerDroneCarrierSphere>();
	UStaticMeshComponent* Body = NewObject<UStaticMeshComponent>(Sphere, TEXT("Body"));
	Body->SetupAttachment(Sphere->HoverPivot);
	Body->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
	Body->SetRelativeScale3D(FVector(5.12));
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->RegisterComponent();
	Sphere->DeathComponent = NewObject<UTerDroneCarrierDeathComponent>(Sphere, NAME_None, RF_Transient, Template);
	Sphere->DeathComponent->RegisterComponent();
	UTerDroneCarrierDeathComponent* Armor = Sphere->DeathComponent;
	if (!TestTrue(TEXT("Prepare real armor geometry"), Armor->PrepareArmorPieces())) return false;
	Sphere->InitialHealth = 10000;
	Sphere->GetAbilitySystemComponent()->AddAttributeSetSubobject(Sphere->AttributeSet.Get());
	Sphere->InitAbilitySystemComponent();
	Sphere->CombatComponent->SetFinishReactionWithoutMontage(true);
	Sphere->CombatComponent->OnReactionRequested.AddUniqueDynamic(Sphere, &ATerDroneCarrierSphere::HandleCombatReaction);
	UAbilitySystemComponent* ASC = Sphere->GetAbilitySystemComponent();
	if (!TestEqual(TEXT("Fixture starts with full sphere health"), ASC->GetNumericAttribute(UTerEnemyAttributeSet::GetHealthAttribute()), 10000.0f)) return false;
	const FVector Point = Armor->Panels[0]->Bounds.Origin;
	const FVector Direction = (Armor->GetCenter() - Point).GetSafeNormal();
	// Decorative child actors must not seal a real armor hole with an unrelated Visibility collider.
	UChildActorComponent* Hatch = NewObject<UChildActorComponent>(Sphere);
	Hatch->SetupAttachment(Sphere->HoverPivot);
	Hatch->SetChildActorClass(AStaticMeshActor::StaticClass());
	Hatch->RegisterComponent();
	UStaticMeshComponent* HatchMesh = CastChecked<AStaticMeshActor>(Hatch->GetChildActor())->GetStaticMeshComponent();
	HatchMesh->SetMobility(EComponentMobility::Movable);
	HatchMesh->SetStaticMesh(Body->GetStaticMesh());
	HatchMesh->SetWorldLocation(Point);
	HatchMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HatchMesh->SetCollisionResponseToAllChannels(ECR_Block);
	auto ThrowAtShell = [&]()
	{
		ATerStrafeDrone* Drone = World->SpawnActor<ATerStrafeDrone>();
		Drone->GetAbilitySystemComponent()->InitAbilityActorInfo(Drone, Drone);
		Drone->SetActorLocation(Point - Direction * 500.0f);
		Drone->ThrowDirection = Direction;
		Drone->SetState(ETerStrafeDroneState::Thrown);
		Drone->TickThrown(1000.0f / Drone->ThrowSpeed);
		return Drone;
	};
	FVector ShotDirection = Direction;
	auto Shoot = [&](FName HitId, const FVector& At)
	{
		FTerCombatHitDispatchParams Hit;
		Hit.SourceAbilitySystem = ASC;
		Hit.Target = Sphere;
		Hit.HitId = HitId;
		Hit.FixedDamage = HitId == TEXT("DroneRideMinigun") ? 18 : 3000;
		Hit.PoiseDamage = 40;
		Hit.HitResult.HitObjectHandle = FActorInstanceHandle(Sphere);
		Hit.HitResult.ImpactPoint = At;
		Hit.AttackDirection = ShotDirection;
		return FTerCombatHitDispatcher::Dispatch(Hit);
	};
	TestTrue(TEXT("Ordinary drone explosion is consumed"), Shoot(TEXT("DroneThrowExplosion"), Point));
	TestEqual(TEXT("Explosion does not reduce sphere HP"), ASC->GetNumericAttribute(UTerEnemyAttributeSet::GetHealthAttribute()), 10000.0f);
	ATerStrafeDrone* Blocked = ThrowAtShell();
	TestTrue(TEXT("Intact shell detonates an incoming drone"), Blocked->State == ETerStrafeDroneState::Wrecked);
	TestEqual(TEXT("Direct intact armor impact still has no HP damage"), ASC->GetNumericAttribute(UTerEnemyAttributeSet::GetHealthAttribute()), 10000.0f);
	TestEqual(TEXT("Kicked drone strips the armor it hits in one impact"), Armor->HoleLocal.Num(), 1);
	TestTrue(TEXT("Stripped armor flies off"), Armor->IsReleased(Armor->Panels[0]));
	TestFalse(TEXT("Armor-stripping impact does not destroy the sphere"), Armor->IsDying());
	Blocked->SetActorEnableCollision(false);
	const FVector OtherPoint = Armor->Panels[6]->Bounds.Origin;
	ShotDirection = (Armor->GetCenter() - OtherPoint).GetSafeNormal();
	for (int32 Hit = 0; Hit < 5; ++Hit) TestTrue(TEXT("Minigun is routed to armor"), Shoot(TEXT("DroneRideMinigun"), OtherPoint));
	ShotDirection = Direction;
	TestEqual(TEXT("Five bullets open another armor hole"), Armor->HoleLocal.Num(), 2);
	TestEqual(TEXT("Minigun never reduces sphere HP"), ASC->GetNumericAttribute(UTerEnemyAttributeSet::GetHealthAttribute()), 10000.0f);
	TestEqual(TEXT("Neither source reduces poise"), ASC->GetNumericAttribute(UTerEnemyAttributeSet::GetPoiseAttribute()), Sphere->InitialPoise);
	TestTrue(TEXT("Explosion beside an open hole still has no HP damage"), Shoot(TEXT("DroneThrowExplosion"), Point));
	TestEqual(TEXT("Proximity alone is not a core hit"), ASC->GetNumericAttribute(UTerEnemyAttributeSet::GetHealthAttribute()), 10000.0f);
	ATerStrafeDrone* Unconfirmed = ThrowAtShell();
	TestTrue(TEXT("A drone flying into the exposed area still detonates"), Unconfirmed->State == ETerStrafeDroneState::Wrecked);
	TestEqual(TEXT("Only a finisher confirmed at the kick destroys the sphere"), ASC->GetNumericAttribute(UTerEnemyAttributeSet::GetHealthAttribute()), 10000.0f);
	TestFalse(TEXT("An unconfirmed kick never starts the death sequence"), Armor->IsDying());
	return true;
}

#endif
