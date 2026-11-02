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

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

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
	TSoftObjectPtr<UTerScreenEffectLibrary> ScreenEffectLibrary;

	/** Profile to preload with the Experience. Runtime effects use the instigator's own movement profile. */
	UPROPERTY(Config, EditAnywhere, Category="Preloading")
	TSoftObjectPtr<UTerCharacterMovementProfile> PreloadMovementProfile;

	/** Client camera resources held by the Experience's async loading handle. */
	void GetPreloadAssetPaths(TArray<FSoftObjectPath>& OutPaths) const;
};
