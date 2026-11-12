#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "TerMeleeEnemyMontageData.generated.h"

class UAnimMontage;

UCLASS()
class TERENEMY_API UTerMeleeEnemyMontageData : public UDataAsset {
	GENERATED_BODY()
	
public:
	UPROPERTY(EditDefaultsOnly)
	TObjectPtr<UAnimMontage> DrawMontage;
	
	UPROPERTY(EditDefaultsOnly)
	TObjectPtr<UAnimMontage> SheatheMontage;
	
	UPROPERTY(EditDefaultsOnly)
	TObjectPtr<UAnimMontage> ChargeMontage;
	
	UPROPERTY(EditDefaultsOnly)
	TArray<TObjectPtr<UAnimMontage>> WeakAttackMontageArr;
	
	UPROPERTY(EditDefaultsOnly)
	TArray<TObjectPtr<UAnimMontage>> StrongAttackMontageArr;
};
