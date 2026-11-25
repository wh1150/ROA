#pragma once

#include "Components/ActorComponent.h"
#include "TerChargedSheathComponent.generated.h"

class UStaticMeshComponent;
class UMeshComponent;
class USceneComponent;
class UMaterialInterface;
class UTerWeaponPresentationComponent;
class ATerPresentationActor;
class UTerPresentationTransitionEffect_Dissolve;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTerSheathChargeProgress, float, Progress);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FTerSheathEvent);

/** Optional sheath choreography for the basic charged greatsword attack. */
UCLASS(ClassGroup=(Presentation), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerChargedSheathComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UTerChargedSheathComponent();
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sheath")
	FName SheathComponentName = TEXT("SM_Two_Colors_Epee_Sheath");
	/** Offset in the sheath's closed local frame, along the blade towards its tip. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sheath")
	FVector OpenOffset = FVector(0, 8, 0);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sheath", meta=(ClampMin="0.01"))
	float OpenDuration = 0.12f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sheath", meta=(ClampMin="0.01"))
	float FallDuration = 0.45f;
	/** Sheath-local displacement in cm, captured at release; +Y runs along the blade towards its tip. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sheath")
	FVector FallOffset = FVector(0, 450, 0);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sheath")
	FRotator FallRotation = FRotator::ZeroRotator;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sheath", meta=(ClampMin="0.01"))
	float ReturnFadeDuration = 0.2f;
	UPROPERTY(BlueprintAssignable, Category="Sheath|VFX")
	FTerSheathChargeProgress OnChargeProgress;
	UPROPERTY(BlueprintAssignable, Category="Sheath|VFX")
	FTerSheathEvent OnChargeReady;
	UPROPERTY(BlueprintAssignable, Category="Sheath|VFX")
	FTerSheathEvent OnSheathReleased;
	UFUNCTION(BlueprintPure, Category="Sheath")
	UStaticMeshComponent* GetSheathMesh() const { return Sheath; }

	bool BeginCharge(UTerWeaponPresentationComponent* InPresentation);
	void UpdateCharge(float Progress);
	void ArmRelease();
	UFUNCTION(BlueprintCallable, Category="Sheath")
	void ReleaseSheath();
	void CancelCharge();
	void OnWeaponStowed();
	bool ControlsMesh(const UMeshComponent* Mesh) const;
	void HideGhostSheath(ATerPresentationActor* Ghost) const;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
protected:
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
	enum class EPhase : uint8 { Idle, Charging, Opening, Ready, Armed, Falling, Returning, Stowed };
	EPhase Phase = EPhase::Idle;
	void Restore();
	void SetVisibility(float Visibility);
	void ConfigureDissolve(const UTerPresentationTransitionEffect_Dissolve* Effect);
	float GetDissolveProgress(float Duration) const;
	TWeakObjectPtr<const UTerPresentationTransitionEffect_Dissolve> FadeOutEffect;
	TWeakObjectPtr<const UTerPresentationTransitionEffect_Dissolve> FadeInEffect;
	TWeakObjectPtr<const UTerPresentationTransitionEffect_Dissolve> ActiveDissolve;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Sheath;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInterface>> OriginalMaterials;
	TWeakObjectPtr<USceneComponent> OriginalParent;
	TWeakObjectPtr<USceneComponent> ReturnAnchor;
	TWeakObjectPtr<UTerWeaponPresentationComponent> Presentation;
	FName OriginalSocket;
	FTransform ClosedRelative;
	FTransform ClosedActorRelative;
	FTransform FallStart;
	FVector FallWorldOffset = FVector::ZeroVector;
	FName DissolveParameter;
	float VisibleValue = 0;
	float HiddenValue = 1;
	float Elapsed = 0;
	bool bRestoreAfterFall = false;
};
