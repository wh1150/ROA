#pragma once

#include "Engine/DataAsset.h"
#include "Engine/Scene.h"
#include "GameFramework/Actor.h"
#include "TerVFXEnvironmentPreview.generated.h"

class APostProcessVolume;
class ALight;
class APointLight;
class ASpotLight;
class ARectLight;

UENUM()
enum class ETerVFXKeyLightType : uint8 { Point, Spot, Rect };

/** Representative light only. Transforms and baked lighting remain owned by the map. */
USTRUCT()
struct TEREDITOR_API FTerVFXKeyLightSettings
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, Category="Key Light") ETerVFXKeyLightType Type = ETerVFXKeyLightType::Point;
	UPROPERTY(EditAnywhere, Category="Key Light") bool bEnabled = true;
	UPROPERTY(EditAnywhere, Category="Key Light") float Intensity = 1000;
	UPROPERTY(EditAnywhere, Category="Key Light") ELightUnits IntensityUnits = ELightUnits::Lumens;
	UPROPERTY(EditAnywhere, Category="Key Light") FColor LightColor = FColor::White;
	UPROPERTY(EditAnywhere, Category="Key Light") bool bUseTemperature = false;
	UPROPERTY(EditAnywhere, Category="Key Light") float Temperature = 6500;
	UPROPERTY(EditAnywhere, Category="Key Light") float AttenuationRadius = 1000;
	UPROPERTY(EditAnywhere, Category="Key Light") bool CastShadows = true;
	UPROPERTY(EditAnywhere, Category="Key Light") bool bAffectTranslucentLighting = true;
	UPROPERTY(EditAnywhere, Category="Key Light") float IndirectLightingIntensity = 1;
	UPROPERTY(EditAnywhere, Category="Key Light") float VolumetricScatteringIntensity = 1;
	UPROPERTY(EditAnywhere, Category="Key Light") float SpecularScale = 1;
	UPROPERTY(EditAnywhere, Category="Key Light") float DiffuseScale = 1;
	UPROPERTY(EditAnywhere, Category="Key Light") float InverseExposureBlend = 0;
	UPROPERTY(EditAnywhere, Category="Key Light") FLightingChannels LightingChannels;
	UPROPERTY(EditAnywhere, Category="Point / Spot") bool bUseInverseSquaredFalloff = true;
	UPROPERTY(EditAnywhere, Category="Point / Spot") float LightFalloffExponent = 8;
	UPROPERTY(EditAnywhere, Category="Point / Spot") float SourceRadius = 0;
	UPROPERTY(EditAnywhere, Category="Point / Spot") float SoftSourceRadius = 0;
	UPROPERTY(EditAnywhere, Category="Point / Spot") float SourceLength = 0;
	UPROPERTY(EditAnywhere, Category="Spot") float InnerConeAngle = 0;
	UPROPERTY(EditAnywhere, Category="Spot") float OuterConeAngle = 44;
	UPROPERTY(EditAnywhere, Category="Rect") float SourceWidth = 64;
	UPROPERTY(EditAnywhere, Category="Rect") float SourceHeight = 64;
	UPROPERTY(EditAnywhere, Category="Rect") float BarnDoorAngle = 88;
	UPROPERTY(EditAnywhere, Category="Rect") float BarnDoorLength = 20;
};

/** Editor preview preset with optional UDS, UDW, PP and one representative local light. */
UCLASS(BlueprintType)
class TEREDITOR_API UTerVFXEnvironmentProfile : public UDataAsset
{
	GENERATED_BODY()
public:
	/** Stable sheet key, independent of this asset's name or path. */
	UPROPERTY(EditAnywhere, Category="Google Sheets") FString SheetProfileId;
	UPROPERTY(VisibleAnywhere, Category="Google Sheets") int32 SheetRevision = 0;
	UPROPERTY(VisibleAnywhere, Category="Google Sheets") FString SheetUpdatedAt;
	/** Defaults preserve the behavior of profiles saved before selective capture was added. */
	UPROPERTY(EditAnywhere, Category="Apply Sections") bool bApplySky = true;
	UPROPERTY(EditAnywhere, Category="Apply Sections") bool bApplyWeather = true;
	UPROPERTY(EditAnywhere, Category="Apply Sections") bool bApplyLocalPostProcess = true;
	UPROPERTY(EditAnywhere, Category="Apply Sections") bool bApplyKeyLight = false;
	/** Use the map's Unreal Basic lighting actors and project default post process. */
	UPROPERTY(EditAnywhere, Category="Apply Sections") bool bUseBasicLighting = false;
	UPROPERTY(EditAnywhere, Category="Key Light", meta=(EditCondition="bApplyKeyLight")) FTerVFXKeyLightSettings KeyLight;
	/** UDS configuration embedded in this profile's .uasset, populated by capture/fetch. */
	UPROPERTY(VisibleAnywhere, Instanced, Category="Environment") TObjectPtr<UDataAsset> SkyConfiguration;
	/** UDW configuration embedded in this profile's .uasset, populated by capture/fetch. */
	UPROPERTY(VisibleAnywhere, Instanced, Category="Environment") TObjectPtr<UDataAsset> WeatherConfiguration;
	UPROPERTY(EditAnywhere, Category="Local Post Process") bool bEnableLocalPostProcess = false;
	UPROPERTY(EditAnywhere, Category="Local Post Process", meta=(EditCondition="bEnableLocalPostProcess"))
	FPostProcessSettings LocalPostProcess;
	/** Preserve the source volume's priority relative to UDS's own post process. */
	UPROPERTY(EditAnywhere, Category="Local Post Process") float LocalPostProcessPriority = 0;
	UPROPERTY(EditAnywhere, Category="Local Post Process", meta=(ClampMin="0", ClampMax="1"))
	float LocalPostProcessWeight = 1;
};

USTRUCT()
struct FTerVFXEnvironmentActorVisibility
{
	GENERATED_BODY()
	UPROPERTY() TObjectPtr<AActor> Actor;
	UPROPERTY() bool bHiddenInEditor = false;
	UPROPERTY() bool bHiddenInGame = false;
};

/** Explicit editor button only: never applies presets during construction, Tick or PIE. */
UCLASS()
class TEREDITOR_API ATerVFXEnvironmentPreview : public AActor
{
	GENERATED_BODY()
public:
	ATerVFXEnvironmentPreview();
	virtual bool IsEditorOnly() const override { return true; }

	UPROPERTY(EditAnywhere, Category="Environment Preview") TObjectPtr<UTerVFXEnvironmentProfile> Profile;
	UPROPERTY(EditInstanceOnly, Category="Environment Targets") TObjectPtr<AActor> SkyActor;
	UPROPERTY(EditInstanceOnly, Category="Environment Targets") TObjectPtr<AActor> WeatherActor;
	UPROPERTY(EditInstanceOnly, Category="Environment Targets") TObjectPtr<APostProcessVolume> LocalPostProcessVolume;
	/** The native lighting, sky and fog actors copied from the Basic level template. */
	UPROPERTY(EditInstanceOnly, Category="Environment Targets") TArray<TObjectPtr<AActor>> BasicLightingActors;
	UPROPERTY(EditInstanceOnly, Category="Key Light Targets") TObjectPtr<APointLight> PointLightTarget;
	UPROPERTY(EditInstanceOnly, Category="Key Light Targets") TObjectPtr<ASpotLight> SpotLightTarget;
	UPROPERTY(EditInstanceOnly, Category="Key Light Targets") TObjectPtr<ARectLight> RectLightTarget;
	/** When Profile is empty, Capture creates or Fetch creates/reuses DA_<ID> under /Game/Ter/VFX/Environment/Profiles. */
	UPROPERTY(EditAnywhere, Category="Environment Capture") FString NewProfileId;
	UPROPERTY(EditAnywhere, Category="Environment Capture") bool bCaptureSky = true;
	UPROPERTY(EditAnywhere, Category="Environment Capture") bool bCaptureWeather = true;
	UPROPERTY(EditAnywhere, Category="Environment Capture") bool bCaptureLocalPostProcess = true;
	UPROPERTY(EditAnywhere, Category="Environment Capture") bool bCaptureKeyLight = false;
	/** Soft actor references allow capture sources to live in another streaming sublevel. Sources must be loaded. */
	UPROPERTY(EditInstanceOnly, Category="Environment Capture") TSoftObjectPtr<AActor> CaptureSkyActor;
	UPROPERTY(EditInstanceOnly, Category="Environment Capture") TSoftObjectPtr<AActor> CaptureWeatherActor;
	/** Optional. Empty means no local PP; capture does not select volumes by position. */
	UPROPERTY(EditInstanceOnly, Category="Environment Capture") TSoftObjectPtr<APostProcessVolume> CapturePostProcessVolume;
	/** Required only when Capture Key Light is checked. Only Point/Spot/Rect are supported. */
	UPROPERTY(EditInstanceOnly, Category="Environment Capture", meta=(DisplayName="Key Light Source", EditCondition="bCaptureKeyLight")) TSoftObjectPtr<ALight> CaptureKeyLight;
	UPROPERTY(VisibleInstanceOnly, Category="Environment Preview") TObjectPtr<UTerVFXEnvironmentProfile> LastAppliedProfile;
	UPROPERTY(VisibleInstanceOnly, Category="Environment Preview") FString Status;
	UPROPERTY(VisibleInstanceOnly, Transient, Category="Google Sheets") FString SheetStatus;
	UPROPERTY(VisibleInstanceOnly, Transient, Category="Google Sheets") bool bSheetRequestInFlight = false;

	UFUNCTION(CallInEditor, BlueprintCallable, Category="Environment Preview", meta=(DisplayName="Apply Selected Profile"))
	void ApplyProfile();
	/** Captures the explicitly assigned actors; actor position does not select or blend PP volumes. */
	UFUNCTION(CallInEditor, BlueprintCallable, Category="Environment Capture", meta=(DisplayName="Capture Actors To Profile"))
	void CaptureProfile();
	UFUNCTION(CallInEditor, BlueprintCallable, Category="Google Sheets", meta=(DisplayName="Publish Profile To Sheet"))
	void PublishProfileToSheet();
	/** Updates DataAssets only. Apply Selected Profile remains a separate action. */
	UFUNCTION(CallInEditor, BlueprintCallable, Category="Google Sheets", meta=(DisplayName="Fetch Profile From Sheet"))
	void FetchProfileFromSheet();

private:
	void SetBasicLighting(bool bEnabled);

	UPROPERTY() TArray<FTerVFXEnvironmentActorVisibility> HiddenEnvironmentActors;
	UPROPERTY() bool bLocalPostProcessWasEnabled = false;
};
