#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "TerRandomMuzzleFlashComponent.generated.h"

class UNiagaraComponent;
class UNiagaraSystem;

/**
 * 총구에 붙여 두고 발사 때마다 플래시 후보 중 하나를 무작위로 재생한다(직전 것은 피한다).
 * 후보마다 Niagara 컴포넌트를 BeginPlay에 한 번만 만들어 재사용하므로 연사 중 생성·파괴가 없다.
 */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERENEMY_API UTerRandomMuzzleFlashComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category="Ter|MuzzleFlash")
	void PlayFlash();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|MuzzleFlash")
	TArray<TObjectPtr<UNiagaraSystem>> FlashSystems;

	/** 시작 시 부모 컴포넌트의 이 소켓에 붙는다(소켓이 없으면 현재 위치 유지). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|MuzzleFlash")
	FName ParentSocket = TEXT("Muzzle");

private:
	friend class UTerGameFeatureAction_PreloadDroneAssets;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UNiagaraComponent>> FlashComponents;

	int32 LastIndex = INDEX_NONE;
};
