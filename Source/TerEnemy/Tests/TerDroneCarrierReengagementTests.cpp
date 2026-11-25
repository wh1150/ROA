#if WITH_DEV_AUTOMATION_TESTS

#include "Character/TerDroneCarrierSphere.h"
#include "Character/TerStrafeDrone.h"
#include "Common/TerDroneSquadComponent.h"
#include "AbilitySystemComponent.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "TimerManager.h"
#include "UObject/Package.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDroneCarrierReengagementTest, "Ter.Drone.CarrierReengagement",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDroneCarrierReengagementTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT
	{
		UPackage* Package = World->GetPackage();
		World->DestroyWorld(false);
		Package->SetDirtyFlag(false);
	};
	ATerDroneCarrierSphere* Carrier = World->SpawnActor<ATerDroneCarrierSphere>();
	UStaticMeshComponent* Body = NewObject<UStaticMeshComponent>(Carrier, TEXT("Body"));
	Body->SetupAttachment(Carrier->HoverPivot);
	Body->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere")));
	Body->SetWorldScale3D(FVector(4.0));
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->RegisterComponent();
	UTerDroneSquadComponent* Squad = Carrier->DroneSquad;
	Squad->DroneClass = ATerStrafeDrone::StaticClass();
	Squad->TotalDrones = -1;
	Carrier->HologramAlertDuration = 0.0f;
	Carrier->PerceptionRadius = 2000.0f;
	UClass* CarrierBP = LoadClass<ATerDroneCarrierSphere>(nullptr, TEXT("/Game/Ter/Enemy/DroneCarrier/Blueprint/BP_DroneCarrierSphere.BP_DroneCarrierSphere_C"));
	if (!TestNotNull(TEXT("Carrier presentation is available"), CarrierBP)) return false;
	Carrier->HologramMID = UMaterialInstanceDynamic::Create(CarrierBP->GetDefaultObject<ATerDroneCarrierSphere>()->HologramMaterial, Carrier);
	if (!TestNotNull(TEXT("Carrier status material is available"), Carrier->HologramMID.Get())) return false;
	auto MakePlayer = [World]()
	{
		APawn* Pawn = World->SpawnActor<APawn>();
		USceneComponent* Root = NewObject<USceneComponent>(Pawn);
		Pawn->SetRootComponent(Root);
		Root->RegisterComponent();
		Pawn->SetActorLocation(FVector(500.0, 0.0, 0.0));
		UAbilitySystemComponent* ASC = NewObject<UAbilitySystemComponent>(Pawn);
		Pawn->AddInstanceComponent(ASC);
		ASC->RegisterComponent();
		ASC->InitAbilityActorInfo(Pawn, Pawn);
		return Pawn;
	};
	APlayerController* Controller = World->SpawnActor<APlayerController>();
	// This isolated world has not initialized actors, so register the controller explicitly.
	World->AddController(Controller);
	APawn* First = MakePlayer();
	Controller->Possess(First);
	UAbilitySystemComponent* FirstASC = First->FindComponentByClass<UAbilitySystemComponent>();
	Carrier->CheckPerception();
	if (!TestTrue(TEXT("First living player is detected"), Carrier->bAlerting && Carrier->PerceivedTarget.Get() == First)) return false;
	Carrier->UpdateAlert(0.0f);
	TestTrue(TEXT("First encounter starts the squad"), Carrier->bInCombat && Squad->bActive);
	for (int32 Index = 0; Index < 2; ++Index)
	{
		ATerStrafeDrone* Drone = Squad->AcquireDrone();
		Drone->SetActorLocation(FVector(Index == 0 ? -1000.0 : 1000.0, 300.0, 100.0));
		Drone->SetState(Index == 0 ? ETerStrafeDroneState::Strafing : ETerStrafeDroneState::AimBurst);
		Drone->bFiring = true;
		Squad->DroneSlots[Index] = Index;
	}
	const int32 OriginalPoolSize = Squad->Drones.Num();
	Squad->PendingStrafeDrone = Squad->Drones[0];
	Squad->AimedAttacker = Squad->Drones[1];
	FirstASC->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Dead, 1);
	TestFalse(TEXT("Death immediately clears combat"), Carrier->bInCombat || Carrier->bAlerting);
	TestFalse(TEXT("Attack scheduling stops immediately"), Squad->bActive || Squad->PendingStrafeDrone.IsValid() || Squad->AimedAttacker.IsValid());
	TestTrue(TEXT("Carrier stays powered and airborne"), Carrier->PowerState == ETerDroneCarrierPowerState::Active && Carrier->IsActorTickEnabled());
	TestTrue(TEXT("Blue idle status is restored"), Carrier->HologramMID->K2_GetVectorParameterValue(TEXT("Color")).Equals(Carrier->HologramIdleColor));
	TestTrue(TEXT("Perception resumes after death"), World->GetTimerManager().IsTimerActive(Carrier->PerceptionTimer));
	for (ATerStrafeDrone* Drone : Squad->Drones)
	{
		TestTrue(TEXT("Flying drones return without crashing"), Drone->GetState() == ETerStrafeDroneState::Returning);
		TestFalse(TEXT("Returning drones stop firing"), Drone->bFiring);
	}
	Carrier->CheckPerception();
	TestFalse(TEXT("Dead pawn cannot immediately retrigger alert"), Carrier->bAlerting);
	Controller->UnPossess();
	APawn* Respawned = MakePlayer();
	Controller->Possess(Respawned);
	Carrier->CheckPerception();
	TestTrue(TEXT("Respawned pawn is detected"), Carrier->bAlerting && Carrier->PerceivedTarget.Get() == Respawned);
	FirstASC->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Dead, 0);
	FirstASC->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Dead, 1);
	TestTrue(TEXT("Old pawn events no longer clear the new target"), Carrier->bAlerting);
	Carrier->UpdateAlert(0.0f);
	TestTrue(TEXT("New encounter turns red and restarts combat"), Carrier->bInCombat && Squad->bActive
		&& Carrier->HologramMID->K2_GetVectorParameterValue(TEXT("Color")).Equals(Carrier->HologramCombatColor));
	bool bApproachStayedOutside = true;
	for (int32 Frame = 0; Frame < 1800 && Squad->bRecalling; ++Frame)
	{
		Squad->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
		for (ATerStrafeDrone* Drone : Squad->Drones)
		{
			if (Drone->GetState() != ETerStrafeDroneState::Returning) continue;
			const bool bEntering = Drone->bReturnEntering;
			Drone->Tick(1.0f / 60.0f);
			if (!bEntering && !Drone->bReturnEntering)
			{
				bApproachStayedOutside &= FVector::Dist(Drone->GetActorLocation(), Squad->GetBodyCenter()) >= Squad->BodyHalfHeight;
			}
		}
	}
	TestTrue(TEXT("Approach paths stay outside the carrier"), bApproachStayedOutside);
	TestFalse(TEXT("All drones finish their hatch approach"), Squad->bRecalling);
	TestFalse(TEXT("All returning drones are recycled"), Squad->Drones.ContainsByPredicate([](const ATerStrafeDrone* Drone) { return !Drone->IsInactive(); }));
	Squad->TickComponent(0.0f, LEVELTICK_All, nullptr);
	TestEqual(TEXT("New encounter reuses the existing pool"), Squad->Drones.Num(), OriginalPoolSize);
	TestTrue(TEXT("A recycled drone launches again"), Squad->Drones.ContainsByPredicate([](const ATerStrafeDrone* Drone) { return Drone->GetState() == ETerStrafeDroneState::Launching; }));
	// Target disappearance also resets perception, independently of a death tag.
	Carrier->HandleTargetEndPlay(Respawned, EEndPlayReason::Destroyed);
	TestFalse(TEXT("Destroyed target clears combat too"), Carrier->bInCombat || Carrier->PerceivedTarget.IsValid());
	Carrier->ClearPerceivedTarget();
	return true;
}

#endif
