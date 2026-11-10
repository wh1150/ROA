#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "TerEnemyMontageData.generated.h"

class UAnimMontage;

UCLASS()
class TERENEMY_API UTerEnemyMontageData : public UDataAsset {
	GENERATED_BODY()
	
public:
	UPROPERTY(EditDefaultsOnly)
	TObjectPtr<UAnimMontage> FireMontage;

	UPROPERTY(EditDefaultsOnly)
	TObjectPtr<UAnimMontage> DrawMontage;
	
	UPROPERTY(EditDefaultsOnly)
	TObjectPtr<UAnimMontage> SheatheMontage;
	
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
	
	UPROPERTY(EditDefaultsOnly)
	TObjectPtr<UAnimMontage> ChargeMontage;
	
	UPROPERTY(EditDefaultsOnly)
	TArray<TObjectPtr<UAnimMontage>> WeakAttackMontageArr;
	
	UPROPERTY(EditDefaultsOnly)
	TArray<TObjectPtr<UAnimMontage>> StrongAttackMontageArr;
};
