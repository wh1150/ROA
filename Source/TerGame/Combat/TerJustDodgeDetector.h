#pragma once

#include "Combat/Damage/TerDamageable.h"
#include "GameFramework/Actor.h"
#include "TerJustDodgeDetector.generated.h"

class UCapsuleComponent;
class UTerPlayerCombatComponent;

/** Reusable, query-only capsule held stationary during each dodge window. */
UCLASS(NotBlueprintable, Transient)
class TERGAME_API ATerJustDodgeDetector : public AActor, public ITerDamageable
{
	GENERATED_BODY()

public:
	ATerJustDodgeDetector();
	void Initialize(UTerPlayerCombatComponent* InCombat, float Radius, float HalfHeight);
	void SetDetectionEnabled(bool bEnabled);
	virtual bool ReceiveCombatHit(const FTerCombatHitRequest& Request) override;

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UCapsuleComponent> Capsule;

	TWeakObjectPtr<UTerPlayerCombatComponent> Combat;
};
