#pragma once

#include "AbilitySystemInterface.h"
#include "Combat/Damage/TerDamageable.h"
#include "Curves/CurveFloat.h"
#include "GameFramework/Actor.h"
#include "TerImpactSwitch.generated.h"

class UAbilitySystemComponent;
class UBoxComponent;
class UMaterialInstanceDynamic;
class USceneComponent;
class USoundBase;
class UStaticMeshComponent;
class UTerCharacterAttributeSet;
class UTerWorldProgressComponent;

UENUM(BlueprintType)
enum class ETerImpactSwitchDamageType : uint8
{
	Damage,
	PoiseDamage
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FTerImpactSwitchActivatedDelegate);

/** A bottom-hinged plate activates after enough combat damage. */
UCLASS(Blueprintable, AutoExpandCategories=("Impact Switch"))
class TERGAME_API ATerImpactSwitch : public AActor, public IAbilitySystemInterface, public ITerDamageable
{
	GENERATED_BODY()

public:
	ATerImpactSwitch();

	virtual void Tick(float DeltaSeconds) override;
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	virtual bool ReceiveCombatHit(const FTerCombatHitRequest& Request) override;

	/** Bind a separate door's opening logic in Blueprint. */
	UPROPERTY(BlueprintAssignable, Category="Impact Switch")
	FTerImpactSwitchActivatedDelegate OnActivated;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Impact Switch|Components")
	TObjectPtr<UTerWorldProgressComponent> WorldProgress;

	UPROPERTY(BlueprintReadOnly, Category="Impact Switch|Components")
	TObjectPtr<UStaticMeshComponent> BaseMesh;

	UPROPERTY(BlueprintReadOnly, Category="Impact Switch|Components")
	TObjectPtr<UStaticMeshComponent> BodyMesh;

	UPROPERTY(BlueprintReadOnly, Category="Impact Switch|Components")
	TObjectPtr<USceneComponent> PlatePivot;

	UPROPERTY(BlueprintReadOnly, Category="Impact Switch|Components")
	TObjectPtr<UStaticMeshComponent> PlateMesh;

	UPROPERTY(BlueprintReadOnly, Category="Impact Switch|Components")
	TObjectPtr<UBoxComponent> HitBounds;

	/** Actors implementing TerEventActivatable; each gets SetEventActive(true) on activation. */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="Impact Switch")
	TArray<TObjectPtr<AActor>> ActivateTargets;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Impact Switch")
	ETerImpactSwitchDamageType DamageType = ETerImpactSwitchDamageType::PoiseDamage;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Impact Switch", meta=(ClampMin="1.0"))
	float RequiredDamage = 100.0f;

	UPROPERTY(BlueprintReadOnly, Transient, Category="Impact Switch|State")
	float AccumulatedDamage = 0.0f;

	UPROPERTY(BlueprintReadOnly, Transient, Category="Impact Switch|State")
	bool bActivated = false;

	/** X: hit damage / RequiredDamage, Y: peak plate angle in degrees. */
	UPROPERTY(EditAnywhere, AdvancedDisplay, Category="Impact Switch")
	FRuntimeFloatCurve HitAngleByDamageRatio;

	/** X: seconds, Y: multiplier of the peak angle. Should start and end at 0. */
	UPROPERTY(EditAnywhere, AdvancedDisplay, Category="Impact Switch")
	FRuntimeFloatCurve HitReactionCurve;

	/** X: seconds, Y: plate angle in degrees. The last key is the resting angle. */
	UPROPERTY(EditAnywhere, AdvancedDisplay, Category="Impact Switch")
	FRuntimeFloatCurve ActivateCurve;

	/** Lower light (button slot): lit until activation. */
	UPROPERTY(EditAnywhere, AdvancedDisplay, Category="Impact Switch")
	FLinearColor IdleLightColor = FLinearColor(1.0f, 0.03f, 0.02f);

	/** Upper light (lamp slot): lit after activation. */
	UPROPERTY(EditAnywhere, AdvancedDisplay, Category="Impact Switch")
	FLinearColor ActiveLightColor = FLinearColor(0.05f, 1.0f, 0.08f);

	UPROPERTY(EditAnywhere, AdvancedDisplay, Category="Impact Switch", meta=(ClampMin="0.0"))
	float IdleLightStrength = 8.0f;

	UPROPERTY(EditAnywhere, AdvancedDisplay, Category="Impact Switch", meta=(ClampMin="0.0"))
	float ActiveLightStrength = 20.0f;

	UPROPERTY(EditAnywhere, AdvancedDisplay, Category="Impact Switch")
	TObjectPtr<USoundBase> HitSound;

	UPROPERTY(EditAnywhere, AdvancedDisplay, Category="Impact Switch")
	TObjectPtr<USoundBase> ActivateSound;

private:
	UFUNCTION()
	void HandleProgressResolved(bool bCompleted);

	void HandleIncomingDamage(const FGameplayEffectSpec& Spec, float Damage);
	void UpdateLights() const;

	UPROPERTY()
	TObjectPtr<UAbilitySystemComponent> AbilitySystem;

	UPROPERTY()
	TObjectPtr<UTerCharacterAttributeSet> Attributes;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> LampMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> ButtonMaterial;

	float IncomingDamage = 0.0f;
	float HitPeakAngle = 0.0f;
	float ReactionTime = 0.0f;
	float ReactionEndTime = 0.0f;
};
