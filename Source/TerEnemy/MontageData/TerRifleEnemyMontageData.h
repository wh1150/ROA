#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "TerRifleEnemyMontageData.generated.h"

class UAnimMontage;

UCLASS()
class TERENEMY_API UTerRifleEnemyMontageData : public UDataAsset {
	GENERATED_BODY()
	
public:
	UPROPERTY(EditDefaultsOnly)
	TObjectPtr<UAnimMontage> FireMontage;
	
	UPROPERTY(EditDefaultsOnly)
	TObjectPtr<UAnimMontage> CrouchFireMontage;
	
	UPROPERTY(EditDefaultsOnly)
	TObjectPtr<UAnimMontage> SitDownMontage;
	
	UPROPERTY(EditDefaultsOnly)
	TObjectPtr<UAnimMontage> StandUpMontage;
};
