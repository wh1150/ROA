#pragma once

#include "Engine/DataAsset.h"
#include "AI/Combat/TerAIHitRegionTypes.h"
#include "TerDamageVFXProfile.generated.h"

class UNiagaraSystem;

USTRUCT(BlueprintType)
struct TERGAME_API FTerDamageVFXSite
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName SiteId;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) EAIHitRegion Region = EAIHitRegion::Body;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName SocketName;
	/** Socket-local surface adjustment; also used for nearest-hit selection. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FTransform Offset;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerDamageVFXLayer
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UNiagaraSystem> System;
	/** Optional replacement for this layer after death; unset keeps the living effect. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UNiagaraSystem> DeathSystem;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FTransform Offset;
	/** Niagara User.* float overrides, applied once before activation. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TMap<FName, float> FloatParameters;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TMap<FName, FLinearColor> ColorParameters;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerDamageVFXStage
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName StageId;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.0", ClampMax="1.0"))
	float HealthRatio = 0.65f;
	/** Random first site, then the farthest unused site from the strongest active stage. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bSpreadToUnusedSites = false;
	/** Empty allows all sites; otherwise selection is restricted to these SiteIds, including fallback. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FName> AllowedSiteIds;
	/** When positive, choose this many distinct unused sites. Spread selects distant sites after a random first pick. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) int32 RandomSiteCount = 0;
	/** Complete effect set for this stage, not just the newly added layer. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FTerDamageVFXLayer> Layers;
};

/** Shared presentation configuration. Keep stable while instances are alive. */
UCLASS(BlueprintType)
class TERGAME_API UTerDamageVFXProfile : public UDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Damage VFX") TArray<FTerDamageVFXSite> Sites;
	/** Order independent: the lowest crossed ratio wins when a hit crosses several stages. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Damage VFX") TArray<FTerDamageVFXStage> Stages;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Damage VFX") bool bPreferHitRegion = true;
};
