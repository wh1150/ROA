#pragma once

#include "Camera/PlayerCameraManager.h"
#include "GameplayTagContainer.h"
#include "Camera/ScreenEffect/TerScreenEffect.h"
#include "TerPlayerCameraManager.generated.h"

class FDebugDisplayInfo;
class UCanvas;
class UTerCameraModifier_ScreenEffect;

/**
 * Ter player camera manager. Owns local one-shot effect routing and cinematic suppression.
 */
UCLASS(NotPlaceable)
class TERGAME_API ATerPlayerCameraManager : public APlayerCameraManager
{
	GENERATED_BODY()

public:
	ATerPlayerCameraManager(const FObjectInitializer& ObjectInitializer);
	virtual void UpdateCamera(float DeltaTime) override;

	/**
	 * Source-keyed cinematic suppression. The first blocker stops active effects and shakes.
	 * Level Sequences automatically block through SetCinematicMode when any playback setting blocks
	 * movement/looking or hides the player/HUD. Other playback paths must pair calls with the same
	 * source: SetCinematicEffectBlocked(Source, true/false).
	 */
	UFUNCTION(BlueprintCallable, Category="Ter|Camera")
	void SetCinematicEffectBlocked(UObject* Source, bool bBlocked);

	FTerScreenEffectHandle PlayHitScreenEffect(APawn* InTarget, AActor* InInstigator, FGameplayTag AttackStage,
		bool bRegenerativeArmor = false);
	FTerScreenEffectHandle PlayAttackScreenEffect(APawn* InAttacker, FGameplayTag AttackStage,
		const FVector* FocusLocation = nullptr, const FVector* ImpactPoint = nullptr);
	FTerScreenEffectHandle PlayScreenEffect(const FTerScreenEffectRequest& Request);
	void PlayScreenEffectInRadius(FGameplayTag EntryTag, const FVector& Location,
		float InnerRadius, float OuterRadius, AActor* InInstigator);
	void StopScreenEffect(FTerScreenEffectHandle Handle);
	void DrawScreenEffectDebug(UCanvas* Canvas) const;

	/** Called after Experience preload. The index remains fixed until reset/World teardown. */
	void InitializeScreenEffectLibraries();
	void ResetScreenEffectLibraries();
	const FTerScreenEffectEntry* FindScreenEffectEntry(FGameplayTag Tag, UTerScreenEffectLibrary** OutLibrary = nullptr) const;

	UFUNCTION(Exec)
	void ScreenEffectPlay(FString Tag, float Duration = 0.0f);
	UFUNCTION(Exec)
	void ScreenEffectStop(FString Tag);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void DisplayDebug(UCanvas* Canvas, const FDebugDisplayInfo& DebugDisplay, float& YL, float& YPos) override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UTerCameraModifier_ScreenEffect> ScreenEffectModifier;

	UPROPERTY(Transient)
	FTerScreenEffectLibrarySet ScreenEffectLibraries;

	bool bScreenEffectLibrariesInitialized = false;
	bool bScreenEffectLibrariesValid = false;
	FString ScreenEffectLibraryErrorSummary;
	TArray<FString> ScreenEffectLibraryErrorLines;
	void StoreScreenEffectLibraryErrors(const TArray<FText>& Errors);
	bool EnsureScreenEffectLibraries();

	FTerScreenEffectHandle PlayScreenEffectRequest(const FTerScreenEffectRequest& Request, float RadiusAttenuation);
	void PruneCinematicEffectBlockers();
	void UpdateCinematicEffectBlockState();

	TSet<TWeakObjectPtr<UObject>> CinematicEffectBlockers;
	bool bCinematicEffectsBlocked = false;
};
