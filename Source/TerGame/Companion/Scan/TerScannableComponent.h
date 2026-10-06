#pragma once

#include "Components/ActorComponent.h"
#include "Companion/Scan/TerScanTypes.h"

#include "TerScannableComponent.generated.h"

/** Marks an actor as a local scan target and provides the information shown to the scanning player. */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerScannableComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerScannableComponent();

	UFUNCTION(BlueprintPure, Category="Ter|Scan")
	FTerScannableInfo GetScannableInfo() const { return ScannableInfo; }

	UFUNCTION(BlueprintPure, Category="Ter|Scan")
	FVector GetScanWorldLocation() const;

	void SetScannableInfo(const FText& DisplayName, const FText& Description);

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan")
	FTerScannableInfo ScannableInfo;

	/** Local offset from the owning actor used for the scan marker. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan")
	FVector MarkerOffset = FVector::ZeroVector;
};
