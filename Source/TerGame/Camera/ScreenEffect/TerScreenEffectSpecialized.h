#pragma once

#include "Camera/ScreenEffect/TerScreenEffect.h"
#include "Camera/ScreenEffect/TerDashScreenEffect.h"
#include "Camera/ScreenEffect/TerDodgeWorldScanSettings.h"
#include "TerScreenEffectSpecialized.generated.h"

class UMaterialInterface;

/** One configuration per situation entry; Perfect protects its playback from ordinary dashes. */
UCLASS(EditInlineNew)
class TERGAME_API UTerScreenEffectDashScreen : public UTerScreenEffectElement
{
	GENERATED_BODY()

public:
	UTerScreenEffectDashScreen();

	virtual ETerScreenEffectLength GetLengthMode() const override;

	virtual float ResolveDuration(float RequestDuration) const override;

	UPROPERTY(EditAnywhere, Category="Dash Screen")
	TObjectPtr<UMaterialInterface> Material;

	UPROPERTY(EditAnywhere, Category="Dash Screen")
	FTerDashEllipseSettings HorizontalEllipse;

	UPROPERTY(EditAnywhere, Category="Dash Screen")
	FTerDashEllipseSettings VerticalEllipse;

	UPROPERTY(EditAnywhere, Category="Dash Screen")
	FTerDashScreenProfile Profile;

	UPROPERTY(EditAnywhere, Category="Dash Screen")
	bool bPerfect = false;

	virtual TSubclassOf<UTerScreenEffectChannel> GetChannelClass() const override;

	virtual void GetCurves(TArray<const UCurveFloat*>& OutCurves) const override;

	virtual void GetMaterials(TArray<UMaterialInterface*>& OutMaterials) const override;
};

UCLASS(EditInlineNew)
class TERGAME_API UTerScreenEffectDodgeWorldScan : public UTerScreenEffectElement
{
	GENERATED_BODY()

public:
	UTerScreenEffectDodgeWorldScan();

	UPROPERTY(EditAnywhere, Category="World Scan", meta=(ScreenEffectTotalDuration))
	FTerDodgeWorldScanSettings Settings;

	/** Request mode: the request covers expand + hold, and FadeOutDuration plays after it. */
	virtual float ResolveDuration(float RequestDuration) const override;

	virtual TSubclassOf<UTerScreenEffectChannel> GetChannelClass() const override;

	virtual void GetCurves(TArray<const UCurveFloat*>& OutCurves) const override;

	virtual void GetMaterials(TArray<UMaterialInterface*>& OutMaterials) const override;
};
