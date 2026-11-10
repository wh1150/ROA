#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "AbilitySystem/TerPlayerAttributeSet.h"
#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "Character/TerCharacter.h"
#include "Combat/Component/TerPlayerCombatComponent.h"
#include "Combat/Component/TerPlayerDamageReceiverComponent.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/UnrealType.h"
#include "VFX/TerPlayerShieldVFXComponent.h"
#include "VFX/TerShieldProjectileTestActor.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerShieldProjectilePoolTest,
	"Ter.VFX.PlayerShield.ProjectilePool", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerShieldProjectilePoolTest::RunTest(const FString& Parameters)
{
	UWorld* World = nullptr;
	for (const FWorldContext& Context : GEngine->GetWorldContexts())
	{
		if (Context.WorldType == EWorldType::PIE) { World = Context.World(); break; }
	}
	if (!TestNotNull(TEXT("Run in a standalone PIE test map"), World)) { return false; }
	ATerCharacter* Player = Cast<ATerCharacter>(UGameplayStatics::GetPlayerPawn(World, 0));
	if (!TestNotNull(TEXT("Player exists"), Player)) { return false; }
	UTerPlayerCombatComponent* Combat = Player->FindComponentByClass<UTerPlayerCombatComponent>();
	UTerPlayerAbilitySystemComponent* ASC = Player->GetTerAbilitySystemComponent();
	UTerPlayerDamageReceiverComponent* Receiver = Player->FindComponentByClass<UTerPlayerDamageReceiverComponent>();
	if (!TestNotNull(TEXT("Player combat"), Combat)
		|| !TestNotNull(TEXT("Player ASC"), ASC)
		|| !TestNotNull(TEXT("Player damage receiver"), Receiver)) { return false; }
	UTerPlayerShieldVFXComponent* VFX = Player->FindComponentByClass<UTerPlayerShieldVFXComponent>();
	const bool bCreatedVFX = VFX == nullptr;
	if (bCreatedVFX)
	{
		VFX = NewObject<UTerPlayerShieldVFXComponent>(Player);
		Player->AddInstanceComponent(VFX);
		VFX->RegisterComponent();
	}
	VFX->InitializeWithAbilitySystem(ASC);
	ON_SCOPE_EXIT
	{
		if (bCreatedVFX) { VFX->DestroyComponent(); }
		else if (!VFX->SurfaceOverlayMaterial) { VFX->UninitializeFromAbilitySystem(); }
	};
	UClass* Class = LoadClass<ATerShieldProjectileTestActor>(nullptr,
		TEXT("/Game/Ter/VFX/Test/ShieldProjectiles/BP_TerShieldProjectileEmitter.BP_TerShieldProjectileEmitter_C"));
	if (!TestNotNull(TEXT("Placeable Blueprint exists"), Class)) { return false; }
	const float OldArmor = ASC->GetNumericAttribute(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute());
	const int32 OldMode = Combat->GetCheatMode();
	const bool bOldInfinite = Combat->HasInfiniteShield();
	Combat->SetCheatMode(1);
	Combat->SetInfiniteShield(true);
	VFX->TickComponent(10.0f, LEVELTICK_All, nullptr);
	const FVector Center = Player->GetActorTransform().TransformPositionNoScale(VFX->CenterOffset);
	const FTransform Transform(FRotator::ZeroRotator, Center - FVector(1000, 0, 0));
	ATerShieldProjectileTestActor* Emitter = World->SpawnActorDeferred<ATerShieldProjectileTestActor>(Class, Transform);
	if (!Emitter) { return false; }
	Emitter->bAutoFire = false;
	Emitter->bAimAtTarget = true;
	Emitter->TargetActor = Player;
	Emitter->SpawnRadius = 0;
	Emitter->SpheresPerBurst = 10;
	Emitter->DamagePerSphere = 2;
	Emitter->FinishSpawning(Transform);
	TestEqual(TEXT("Exactly ten preallocated slots"), Emitter->GetPoolSize(), 10);
	TArray<UStaticMeshComponent*> Before;
	Emitter->GetComponents(Before);
	TestEqual(TEXT("Ten persistent mesh components"), Before.Num(), 10);
	TestEqual(TEXT("Full burst launches ten"), Emitter->FireBurst(), 10);
	TestEqual(TEXT("Saturated pool skips further shots"), Emitter->FireBurst(), 0);
	for (const UStaticMeshComponent* Sphere : Before)
	{
		TestTrue(TEXT("Zero radius uses one point"), Sphere->GetComponentLocation().Equals(Transform.GetLocation(), .01));
	}
	FHitResult ResolvedContact;
	const FDelegateHandle ContactHandle = Receiver->OnCombatResolved.AddLambda(
		[&ResolvedContact](const FTerGameplayEffectContext& Context, const FTerCombatHitData&, const FTerDamageResolution&)
		{
			if (const FHitResult* Contact = Context.GetHitResult()) { ResolvedContact = *Contact; }
		});
	Emitter->Tick(2.0f);
	Receiver->OnCombatResolved.Remove(ContactHandle);
	TestEqual(TEXT("All impacts recycle"), Emitter->GetActiveSphereCount(), 0);
	TestEqual(TEXT("All ten impacts use combat resolution"), Emitter->GetResolvedHitCount(), 10);
	TestTrue(TEXT("Combat receives contact from player collision"), ResolvedContact.GetActor() == Player
		&& ResolvedContact.GetComponent() != nullptr);
	if (!VFX->SurfaceOverlayMaterial)
	{
		TestTrue(TEXT("Legacy sphere shield hit VFX emitted"), VFX->GetActiveShieldEffectCount() > 0);
	}
	TestFalse(TEXT("Idle emitter stops ticking"), Emitter->IsActorTickEnabled());
	Emitter->SpawnRadius = 150;
	Emitter->SpheresPerBurst = 2;
	Emitter->SphereSpeed = 120000;
	TestEqual(TEXT("Two-shot burst reuses slots"), Emitter->FireBurst(), 2);
	for (const UStaticMeshComponent* Sphere : Before)
	{
		if (!Sphere->IsVisible()) { continue; }
		const FVector Offset = Sphere->GetComponentLocation() - Transform.GetLocation();
		TestTrue(TEXT("Spawn remains in local YZ disk"), FMath::Abs(Offset.X) < .01 && Offset.Size() <= 150.01);
	}
	Emitter->Tick(1.0f / 30.0f);
	TestEqual(TEXT("High-speed spheres do not tunnel"), Emitter->GetResolvedHitCount(), 12);
	TestEqual(TEXT("High-speed spheres returned"), Emitter->GetActiveSphereCount(), 0);
	TArray<UStaticMeshComponent*> After;
	Emitter->GetComponents(After);
	TestTrue(TEXT("No new components allocated for reuse"), Before == After);
	Combat->SetInfiniteShield(false);
	const float ArmorBeforeDamage = ASC->GetNumericAttribute(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute());
	Emitter->SpheresPerBurst = 1;
	Emitter->DamagePerSphere = 4;
	Emitter->FireBurst();
	Emitter->DamagePerSphere = 100; // In-flight damage is captured at launch.
	Emitter->Tick(1.0f / 30.0f);
	const FFloatProperty* Ratio = FindFProperty<FFloatProperty>(Receiver->GetClass(), TEXT("UnguardedArmorDamageRatio"));
	if (TestNotNull(TEXT("Authored armor ratio exists"), Ratio))
	{
		TestTrue(TEXT("Configured per-sphere damage reaches actual shield attributes"), FMath::IsNearlyEqual(
			ArmorBeforeDamage - ASC->GetNumericAttribute(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute()),
			4.0f * Ratio->GetPropertyValue_InContainer(Receiver), .001f));
	}
	TestEqual(TEXT("Damage test sphere resolved"), Emitter->GetResolvedHitCount(), 13);
	Emitter->SphereSpeed = 1;
	Emitter->SphereLifetime = .1f;
	Emitter->FireBurst();
	Emitter->Tick(.2f);
	TestEqual(TEXT("Misses expire back into pool"), Emitter->GetActiveSphereCount(), 0);
	TestEqual(TEXT("Expired misses do not hit"), Emitter->GetResolvedHitCount(), 13);
	Emitter->bAimAtTarget = false;
	Emitter->SphereSpeed = 1000;
	Emitter->SphereLifetime = 2;
	Emitter->SetActorRotation(FRotator(0, 90, 0));
	TestEqual(TEXT("Fixed direction launches without aiming toward player"), Emitter->FireBurst(), 1);
	UStaticMeshComponent* StraightSphere = nullptr;
	for (UStaticMeshComponent* Sphere : Before) { if (Sphere->IsVisible()) { StraightSphere = Sphere; break; } }
	if (TestNotNull(TEXT("Fixed-direction sphere is visible"), StraightSphere))
	{
		const FVector Start = StraightSphere->GetComponentLocation();
		Emitter->SetActorRotation(FRotator(0, -90, 0));
		Emitter->Tick(.1f);
		TestTrue(TEXT("Sphere keeps original arrow direction despite rotation and off-axis target"),
			StraightSphere->GetComponentLocation().Equals(Start + FVector(0, 100, 0), .01));
	}
	Emitter->Tick(3.0f);
	TestEqual(TEXT("Straight missed sphere recycles"), Emitter->GetActiveSphereCount(), 0);
	TestEqual(TEXT("Off-axis target was not hit"), Emitter->GetResolvedHitCount(), 13);
	Emitter->TargetActor = World->GetWorldSettings(); // Valid actor, without a player shield.
	TestEqual(TEXT("Straight mode does not require a target shield"), Emitter->FireBurst(), 1);
	Emitter->Tick(3.0f);
	TestEqual(TEXT("Targetless sphere expires normally"), Emitter->GetActiveSphereCount(), 0);
	Emitter->Destroy();
	Combat->SetInfiniteShield(bOldInfinite);
	Combat->SetCheatMode(OldMode);
	ASC->SetNumericAttributeBase(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute(), OldArmor);
	VFX->TickComponent(10.0f, LEVELTICK_All, nullptr);
	return true;
}

#endif
