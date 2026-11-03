#pragma once

#include "Engine/DeveloperSettings.h"
#include "TerArmorPresentationSettings.generated.h"

/** Cosmetic budgets per world. Armor health and hit reactions are never culled. */
UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="Armor Presentation"))
class TERGAME_API UTerArmorPresentationSettings : public UDeveloperSettings
{
	GENERATED_BODY()
public:
	UPROPERTY(Config, EditAnywhere, Category="Budget", meta=(ClampMin="0")) int32 MaxDebrisBodies = 128;
	UPROPERTY(Config, EditAnywhere, Category="Budget", meta=(ClampMin="0")) int32 MaxPiecesPerBreak = 32;
	UPROPERTY(Config, EditAnywhere, Category="Budget", meta=(ClampMin="1")) int32 MaxDebrisActivationsPerFrame = 8;
	UPROPERTY(Config, EditAnywhere, Category="Budget", meta=(ClampMin="0")) int32 MaxBurstSystems = 24;
	UPROPERTY(Config, EditAnywhere, Category="Budget", meta=(ClampMin="0")) int32 MaxDamagedCharacters = 16;
	UPROPERTY(Config, EditAnywhere, Category="Budget", meta=(ClampMin="1")) int32 MaxCorpses = 16;
	UPROPERTY(Config, EditAnywhere, Category="Distance", meta=(ClampMin="0.0")) float DetailDistance = 6000.0f;
	UPROPERTY(Config, EditAnywhere, Category="Lifetime", meta=(ClampMin="0.1")) float DebrisLifetime = 5.0f;
	UPROPERTY(Config, EditAnywhere, Category="Lifetime", meta=(ClampMin="0.1")) float MaxBurstLifetime = 8.0f;
	UPROPERTY(Config, EditAnywhere, Category="Budget", meta=(ClampMin="0.1")) float VisibilityRefreshInterval = 0.5f;
};
