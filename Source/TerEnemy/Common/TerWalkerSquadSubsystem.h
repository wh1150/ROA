#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TerWalkerSquadSubsystem.generated.h"

class ATerWalkerCharacter;

USTRUCT()
struct FEnemySqaud {
	GENERATED_BODY()
	
	bool bPlayerDiscovered = false;
	
	UPROPERTY()
	TArray<TObjectPtr<ATerWalkerCharacter>> Members;
};

UCLASS()
class TERENEMY_API UTerWalkerSquadSubsystem : public UWorldSubsystem {
	GENERATED_BODY()
	
public:
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	
	void InitSquad();
	void ReportPlayerDetected(ATerWalkerCharacter* Reporter, ACharacter* Player);
	
	UPROPERTY()
	TArray<FEnemySqaud> Squads;
	
	TMap<TWeakObjectPtr<ATerWalkerCharacter>, int32> EnemyToSquadIndex;
};
