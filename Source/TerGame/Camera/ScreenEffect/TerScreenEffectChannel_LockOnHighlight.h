#pragma once

#include "Camera/ScreenEffect/TerScreenEffectChannel.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/Scene.h"
#include "TerScreenEffectChannel_LockOnHighlight.generated.h"

class APlayerController;
class UAIHurtboxComponent;
class UTerLockOnComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UMeshComponent;

UCLASS()
class TERGAME_API UTerScreenEffectChannel_LockOnHighlight : public UTerScreenEffectChannel
{
	GENERATED_BODY()

public:
	virtual int32 GetSubmissionOrder() const override { return 113; }
	virtual void Submit(const FTerScreenEffectContext& Context) override;

protected:
	virtual bool Start(const FTerScreenEffectContext& Context, const FTerScreenEffectState& State) override;
	virtual void Update(const FTerScreenEffectContext& Context, const FTerScreenEffectState& State) override;
	virtual void Stop() override;

private:
	// --- 스텐실과 아머 마스크 -----------------------------
	void ApplyMasks();
	void RestoreMasks();
	void RefreshArmorMask(bool bHighlightAllArmor);
	void UpdateArmorMask();
	bool IsInventoryEffectActive() const;

	// --- 현재 락온 대상과 마스크 -----------------------------
	TWeakObjectPtr<APlayerController> LocalPlayer;
	TWeakObjectPtr<UTerLockOnComponent> LockOnComponent;
	TWeakObjectPtr<AActor> SelectedTarget;
	FName SelectedArmorEntry = NAME_None;
	TArray<TWeakObjectPtr<UAIHurtboxComponent>> ArmorHurtBoxes;
	bool bHighlightGlobalArmor = false;

	TArray<TWeakObjectPtr<UPrimitiveComponent>> MeshMasks;
	bool bMasksApplied = false;

	// --- 머티리얼과 기준 강도 -----------------------------
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> HighlightMaterial;

	FPostProcessSettings PostProcessSettings;
	float WorldBrightness = 1.0f;
	float WorldSaturation = 1.0f;
	float HologramStrength = 0.0f;

	// --- 재생 강도와 종료 시점 -----------------------------
	float SubmitWeight = 0.0f;
	float ActiveWeight = 0.0f;
	float ActiveAlpha = 0.0f;
	double ScheduledEndTime = -1.0;
};
