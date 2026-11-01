#pragma once

#include "Camera/PlayerCameraManager.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "GameplayTagContainer.h"
#include "Camera/ScreenEffect/TerScreenEffect.h"
#include "TerPlayerCameraManager.generated.h"

class FDebugDisplayInfo;
struct FStreamableHandle;
class UCameraShakeBase;
class UCanvas;
class UCurveFloat;
class UMaterialInterface;
class UTerCameraEffectSet;
class UTerCameraModifier_Effects;
class UTerCameraModifier_DashScreen;
class UTerCameraModifier_DodgeWorldScan;
class UTerCameraModifier_ScreenEffect;
struct FTerCameraPlayEffectMessage;
struct FTerCameraStopEffectMessage;
struct FTerPlayerActionStateMessage;
struct FTerCombatDefenseMessage;
struct FTerCameraScreenNoiseMessage;

/**
 * Ter player camera manager. Owns local one-shot effect routing and cinematic suppression.
 */
UCLASS(NotPlaceable)
class TERGAME_API ATerPlayerCameraManager : public APlayerCameraManager
{
	GENERATED_BODY()

public:
	ATerPlayerCameraManager(const FObjectInitializer& ObjectInitializer);

	/**
	 * Source-keyed cinematic suppression. The first blocker stops active effects and shakes.
	 * Level Sequences automatically block through SetCinematicMode when any playback setting blocks
	 * movement/looking or hides the player/HUD. Other playback paths must pair calls with the same
	 * source: SetCinematicEffectBlocked(Source, true/false).
	 */
	UFUNCTION(BlueprintCallable, Category="Ter|Camera")
	void SetCinematicEffectBlocked(UObject* Source, bool bBlocked);

	void PlayCameraDistortion();
	FTerScreenEffectHandle PlayScreenEffect(const FTerScreenEffectRequest& Request);
	void PlayScreenEffectInRadius(FGameplayTag EntryTag, const FVector& Location,
		float InnerRadius, float OuterRadius, AActor* InInstigator);
	void StopScreenEffect(FTerScreenEffectHandle Handle);
	void DrawScreenEffectDebug(UCanvas* Canvas) const;

	UFUNCTION(Exec)
	void ScreenEffectPlay(FString Tag, float Duration = 0.0f);
	UFUNCTION(Exec)
	void ScreenEffectStop(FString Tag);
	void PlayChromaticAberration(float Duration, float Intensity, UCurveFloat* IntensityCurve);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void DisplayDebug(UCanvas* Canvas, const FDebugDisplayInfo& DebugDisplay, float& YL, float& YPos) override;

	/** Modifier class used for non-shake gameplay camera effects. */
	UPROPERTY(EditDefaultsOnly, Category="Ter|Camera|Effects", meta=(NoClear))
	TSubclassOf<UTerCameraModifier_Effects> EffectModifierClass;

private:
	UPROPERTY(Transient)
	TObjectPtr<UTerCameraModifier_ScreenEffect> ScreenEffectModifier;

	FTerScreenEffectHandle PlayScreenEffectRequest(const FTerScreenEffectRequest& Request, float RadiusAttenuation);
	void OnScreenNoiseMessage(FGameplayTag Channel, const FTerCameraScreenNoiseMessage& Message);
	void OnPlayEffectMessage(FGameplayTag Channel, const FTerCameraPlayEffectMessage& Message);
	void OnStopEffectMessage(FGameplayTag Channel, const FTerCameraStopEffectMessage& Message);
	void OnDashStateMessage(FGameplayTag Channel, const FTerPlayerActionStateMessage& Message);
	void PlayDashScreenEffect(bool bPerfect);
	void OnDefenseMessage(FGameplayTag Channel, const FTerCombatDefenseMessage& Message);
	void PruneCinematicEffectBlockers();
	void UpdateCinematicEffectBlockState();

	UPROPERTY(Transient)
	TObjectPtr<UTerCameraEffectSet> EffectSet;

	UPROPERTY(Transient)
	TObjectPtr<UTerCameraModifier_Effects> EffectModifier;

	// --- 로컬 카메라당 하나만 소유한다. 미재생 시 비활성화하며 MID는 종료 시 해제한다.
	UPROPERTY(Transient)
	TObjectPtr<UTerCameraModifier_DashScreen> DashScreenModifier;

	UPROPERTY(Transient)
	TObjectPtr<UTerCameraModifier_DodgeWorldScan> DodgeWorldScanModifier;

	FGameplayMessageListenerHandle ScreenNoiseListener;
	FGameplayMessageListenerHandle PlayEffectListener;
	FGameplayMessageListenerHandle StopEffectListener;
	FGameplayMessageListenerHandle DashStateListener;
	FGameplayMessageListenerHandle DefenseListener;
	TMap<FGameplayTag, TWeakObjectPtr<UCameraShakeBase>> ActiveEffectShakes;
	TSet<TWeakObjectPtr<UObject>> CinematicEffectBlockers;
	// --- 카메라 수명 동안 공통 왜곡 머티리얼을 유지하고 EndPlay에서 해제한다.
	TSharedPtr<FStreamableHandle> DistortionLoadHandle;
	bool bCinematicEffectsBlocked = false;
};
