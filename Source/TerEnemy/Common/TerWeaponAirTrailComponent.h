#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TerWeaponAirTrailComponent.generated.h"

class UAnimNotifyState;
class UMeshComponent;
class UNiagaraComponent;
class UNiagaraSystem;
class USkeletalMeshComponent;

UCLASS(ClassGroup=(VFX), meta=(BlueprintSpawnableComponent))
class TERENEMY_API UTerWeaponAirTrailComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerWeaponAirTrailComponent();

	void BeginTrail(USkeletalMeshComponent* AnimationMesh, UAnimNotifyState* NotifySource);
	void UpdateTrail(UAnimNotifyState* NotifySource, float TrailProgress);
	void EndTrail(UAnimNotifyState* NotifySource);

	UFUNCTION(BlueprintCallable)
	void StopTrail();

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TObjectPtr<UNiagaraSystem> TrailSystem;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FName SourceMeshComponentName = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FName BaseSocketName = TEXT("AirTrail_Base");

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FName TipSocketName = TEXT("AirTrail_Tip");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.01"))
	float WidthScale = 1.0f;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnUnregister() override;
private:
	UMeshComponent* ResolveSourceMesh(USkeletalMeshComponent* AnimationMesh) const;
	bool ReadBladePositions(UMeshComponent* Mesh, FVector& OutBase, FVector& OutTip) const;

	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> ActiveTrail;

	UPROPERTY(Transient)
	TWeakObjectPtr<UMeshComponent> ActiveMesh;

	UPROPERTY(Transient)
	TWeakObjectPtr<UAnimNotifyState> ActiveNotify;

	FName BladeBaseParameter = TEXT("User.BladeBase");
	FName BladeTipParameter = TEXT("User.BladeTip");
	FName WidthScaleParameter = TEXT("User.WidthScale");
	FName TrailProgressParameter = TEXT("User.TrailProgress");
};
