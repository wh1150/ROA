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
	/** When full, a death explosion replaces the farthest break burst; a break burst only replaces a farther break burst. */
	UPROPERTY(Config, EditAnywhere, Category="Budget", meta=(ClampMin="0")) int32 MaxBurstSystems = 24;
	UPROPERTY(Config, EditAnywhere, Category="Budget", meta=(ClampMin="0")) int32 MaxDamagedCharacters = 16;
	/** Soft limit. Over it, the farthest holding corpse starts dissolving at once instead of disappearing. */
	UPROPERTY(Config, EditAnywhere, Category="Budget", meta=(ClampMin="1")) int32 MaxCorpses = 16;
	UPROPERTY(Config, EditAnywhere, Category="Distance", meta=(ClampMin="0.0")) float DetailDistance = 6000.0f;
	/** Distance bias kept by characters already showing damage, so the budget edge does not toggle every refresh. */
	UPROPERTY(Config, EditAnywhere, Category="Distance", meta=(ClampMin="0.0", ClampMax="0.9")) float DamageBudgetHysteresis = 0.15f;
	UPROPERTY(Config, EditAnywhere, Category="Lifetime", meta=(ClampMin="0.1")) float DebrisLifetime = 5.0f;
	UPROPERTY(Config, EditAnywhere, Category="Lifetime", meta=(ClampMin="0.1")) float MaxBurstLifetime = 8.0f;
	UPROPERTY(Config, EditAnywhere, Category="Budget", meta=(ClampMin="0.1")) float VisibilityRefreshInterval = 0.5f;
	UPROPERTY(Config, EditAnywhere, Category="Debris", meta=(ClampMin="0.0")) float DebrisHorizontalSpeedMin = 400.0f;
	UPROPERTY(Config, EditAnywhere, Category="Debris", meta=(ClampMin="0.0")) float DebrisHorizontalSpeedMax = 633.33f;
	UPROPERTY(Config, EditAnywhere, Category="Debris", meta=(ClampMin="0.0")) float DebrisVerticalSpeedMin = 166.67f;
	UPROPERTY(Config, EditAnywhere, Category="Debris", meta=(ClampMin="0.0")) float DebrisVerticalSpeedMax = 300.0f;
	/** Random spread added to the outward direction before normalization. */
	UPROPERTY(Config, EditAnywhere, Category="Debris", meta=(ClampMin="0.0")) float DebrisDirectionJitter = 0.5f;
	UPROPERTY(Config, EditAnywhere, Category="Debris", meta=(ClampMin="0.0")) float DebrisSpinMin = 360.0f;
	UPROPERTY(Config, EditAnywhere, Category="Debris", meta=(ClampMin="0.0")) float DebrisSpinMax = 720.0f;
};
