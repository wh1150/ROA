#include "Common/TerEnemyHitSound.h"

#include "Combat/Damage/TerDamageTypes.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Common/TerEnemyNativeGameplayTags.h"
#include "GameFramework/Actor.h"
#include "GameplayEffect.h"
#include "Sound/TerSoundCatalog.h"
#include "Sound/TerSoundCatalogComponent.h"
#include "Sound/TerSoundSubsystem.h"
#include "UObject/ConstructorHelpers.h"

namespace TerEnemyHitSound
{
	UTerSoundCatalogComponent* CreateSoundCatalog(AActor* Owner)
	{
		UTerSoundCatalogComponent* Component = Owner->CreateDefaultSubobject<UTerSoundCatalogComponent>(TEXT("SoundCatalogComponent"));
		static ConstructorHelpers::FObjectFinder<UTerSoundCatalog> EnemyCatalog(TEXT("/Game/Ter/Enemy/Common/Data/DA_EnemySoundCatalog"));
		Component->Catalog = EnemyCatalog.Object;
		return Component;
	}

	static void Play(AActor* Owner, const FTerGameplayEffectContext& EffectContext, const FTerCombatHitData& HitData)
	{
		if (HitData.GetAttackSource() != TerCombatGameplayTags::AttackSource_Player) return;
		UTerSoundSubsystem* SoundSubsystem = UTerSoundSubsystem::Get(Owner);
		if (!SoundSubsystem) return;
		const FHitResult* Hit = EffectContext.GetHitResult();
		SoundSubsystem->PlayAtLocation(TerEnemyNativeGameplayTags::Sound_Enemy_Walker_Hit,
			Hit ? FVector(Hit->ImpactPoint) : Owner->GetActorLocation(), Owner);
	}

	void PlayResolved(AActor* Owner, const FTerGameplayEffectContext& EffectContext, const FTerCombatHitData& HitData,
		const FTerDamageResolution& Resolution)
	{
		if (!Owner || Resolution.bArmorOnly || Resolution.DefenseResult == ETerDamageDefenseResult::Dodged) return;
		Play(Owner, EffectContext, HitData);
	}

	void PlayForRequest(AActor* Owner, const FTerCombatHitRequest& Request)
	{
		const FGameplayEffectSpecHandle& Spec = Request.DamageSpec.IsValid() ? Request.DamageSpec : Request.PoiseDamageSpec;
		if (!Owner || !Spec.IsValid()) return;
		const FTerGameplayEffectContext* Context = FTerGameplayEffectContext::Extract(Spec.Data->GetContext());
		const FTerCombatHitData* HitData = Context ? Context->GetCombatHitData() : nullptr;
		if (HitData) Play(Owner, *Context, *HitData);
	}
}
