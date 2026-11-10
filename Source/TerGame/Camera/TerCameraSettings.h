#pragma once

#include "Engine/DeveloperSettings.h"
#include "GameplayTagContainer.h"
#include "UObject/SoftObjectPtr.h"
#include "TerCameraSettings.generated.h"

class UTerCharacterMovementProfile;
class UTerScreenEffectLibrary;

/** Project-wide camera request policy and screen-effect library. */
UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="Ter Camera"))
class TERGAME_API UTerCameraSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UTerCameraSettings();
	virtual void PostInitProperties() override;

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif

	/** Open all configured libraries first; results are written to the Output Log. Never loads assets. */
	UFUNCTION(CallInEditor, Category="Screen Effects")
	void ValidateScreenEffectLibraries();

	/** Highest to lowest. Only exact kinds in this list can request a mode. */
	UPROPERTY(Config, EditAnywhere, Category="Requests", meta=(Categories="Ter.Camera.Request"))
	TArray<FGameplayTag> RequestKindOrder;

	/** Highest to lowest. Only the first active state is looked up in the selected mode. */
	UPROPERTY(Config, EditAnywhere, Category="Requests", meta=(Categories="Ter.Camera.Profile"))
	TArray<FGameplayTag> StateOrder;

	virtual FName GetCategoryName() const override
	{
		return TEXT("Game");
	}

	UPROPERTY(Config, EditAnywhere, Category="Screen Effects")
	TArray<TSoftObjectPtr<UTerScreenEffectLibrary>> ScreenEffectLibraries;

	/** Legacy config input, promoted to ScreenEffectLibraries during settings initialization. */
	UPROPERTY(Config, meta=(DeprecatedProperty, DeprecationMessage="Use ScreenEffectLibraries."))
	TSoftObjectPtr<UTerScreenEffectLibrary> ScreenEffectLibrary;

	UPROPERTY(Config, EditAnywhere, Category="Screen Effects", meta=(ClampMin="1", ClampMax="179"))
	float MinimumFOV = 5.0f;

	UPROPERTY(Config, EditAnywhere, Category="Screen Effects", meta=(ClampMin="1", ClampMax="179"))
	float MaximumFOV = 170.0f;

	/** Returns false when any configured library is empty or not resident. No partial success. */
	bool GetLoadedScreenEffectLibraries(TArray<UTerScreenEffectLibrary*>& OutLibraries) const;

	/** Profile to preload with the Experience. Runtime effects use the instigator's own movement profile. */
	UPROPERTY(Config, EditAnywhere, Category="Preloading")
	TSoftObjectPtr<UTerCharacterMovementProfile> PreloadMovementProfile;

	/** Client camera resources held by the Experience's async loading handle. */
	void GetPreloadAssetPaths(TArray<FSoftObjectPath>& OutPaths) const;
};
