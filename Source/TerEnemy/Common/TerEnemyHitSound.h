#pragma once

#include "CoreMinimal.h"

class AActor;
class UTerSoundCatalogComponent;
struct FTerCombatHitData;
struct FTerCombatHitRequest;
struct FTerDamageResolution;
struct FTerGameplayEffectContext;

/** Plays the walker hit sound for other enemies, with the walker's rules: player attacks only, no armor-only or dodged hits. */
namespace TerEnemyHitSound
{
	/** Constructor only: a catalog component that registers the enemy sound catalog, so the sound plays with no walker around. */
	UTerSoundCatalogComponent* CreateSoundCatalog(AActor* Owner);

	/** For OnCombatResolved of a damage receiver. */
	void PlayResolved(AActor* Owner, const FTerGameplayEffectContext& EffectContext, const FTerCombatHitData& HitData,
		const FTerDamageResolution& Resolution);

	/** For enemies without a damage receiver; call once the hit was taken. */
	void PlayForRequest(AActor* Owner, const FTerCombatHitRequest& Request);
}
