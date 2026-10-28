#include "Combat/TerJustDodgeDetector.h"

#include "Combat/Component/TerPlayerCombatComponent.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Components/CapsuleComponent.h"
#include "GameplayEffect.h"
#include "Physics/TerPhysics.h"

ATerJustDodgeDetector::ATerJustDodgeDetector()
{
	PrimaryActorTick.bCanEverTick = false;
	Capsule = CreateDefaultSubobject<UCapsuleComponent>(TEXT("DodgeCapsule"));
	SetRootComponent(Capsule);
	Capsule->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Capsule->SetCollisionObjectType(TerObjectType::Player);
	Capsule->SetCollisionResponseToAllChannels(ECR_Ignore);
	Capsule->SetCollisionResponseToChannel(TerObjectType::Attack, ECR_Overlap);
	Capsule->SetGenerateOverlapEvents(false);
	Capsule->SetCanEverAffectNavigation(false);
}

void ATerJustDodgeDetector::Initialize(UTerPlayerCombatComponent* InCombat, const float Radius, const float HalfHeight)
{
	Combat = InCombat;
	Capsule->SetCapsuleSize(Radius, HalfHeight);
}

void ATerJustDodgeDetector::SetDetectionEnabled(const bool bEnabled)
{
	Capsule->SetCollisionEnabled(bEnabled ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
}

bool ATerJustDodgeDetector::ReceiveCombatHit(const FTerCombatHitRequest& Request)
{
	UTerPlayerCombatComponent* PlayerCombat = Combat.Get();
	if (!HasAuthority() || !PlayerCombat || Request.bArmorOnly
		|| Capsule->GetCollisionEnabled() == ECollisionEnabled::NoCollision)
	{
		return false;
	}
	// Inspect the attack context without applying either spec or forwarding damage to the player.
	const FGameplayEffectSpecHandle& Spec = Request.DamageSpec.IsValid() ? Request.DamageSpec : Request.PoiseDamageSpec;
	const FTerGameplayEffectContext* Context = Spec.IsValid()
		? FTerGameplayEffectContext::Extract(Spec.Data->GetContext()) : nullptr;
	const FTerCombatHitData* HitData = Context ? Context->GetCombatHitData() : nullptr;
	return Context && HitData && PlayerCombat->TryConfirmJustDodge(*Context, *HitData);
}
