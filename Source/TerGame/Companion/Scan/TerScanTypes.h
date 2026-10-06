#pragma once

#include "CoreMinimal.h"
#include "TerScanTypes.generated.h"

class AActor;
class UTerScannableComponent;

USTRUCT(BlueprintType)
struct TERGAME_API FTerScannableInfo
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Scan")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Scan", meta=(MultiLine="true"))
	FText Description;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerScanResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Scan")
	TObjectPtr<AActor> TargetActor;

	UPROPERTY(BlueprintReadOnly, Category="Scan")
	TObjectPtr<UTerScannableComponent> ScannableComponent;

	UPROPERTY(BlueprintReadOnly, Category="Scan")
	FTerScannableInfo Info;

	UPROPERTY(BlueprintReadOnly, Category="Scan")
	FVector WorldLocation = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category="Scan")
	float Distance = 0.0f;
};
