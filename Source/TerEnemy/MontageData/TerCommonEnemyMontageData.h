#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "TerCommonEnemyMontageData.generated.h"

class UAnimMontage;

UCLASS()
class TERENEMY_API UTerCommonEnemyMontageData : public UDataAsset {
	GENERATED_BODY()
	
public:
	UPROPERTY(EditDefaultsOnly)
	TObjectPtr<UAnimMontage> TurnLeft90Montage;
	
	UPROPERTY(EditDefaultsOnly)
	TObjectPtr<UAnimMontage> TurnRight90Montage;
	
	UPROPERTY(EditDefaultsOnly)
	TObjectPtr<UAnimMontage> TurnLeft180Montage;
	
	UPROPERTY(EditDefaultsOnly)
	TObjectPtr<UAnimMontage> TurnRight180Montage;
	
	UPROPERTY(EditDefaultsOnly)
	TObjectPtr<UAnimMontage> DodgeMontage;
};
