#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TerWalkerSquadSubsystem.generated.h"

class ATerCharacter;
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
	void ReportPlayerDetected(ATerWalkerCharacter* Reporter, ATerCharacter* Player);
	
	UPROPERTY()
	TArray<FEnemySqaud> Squads;
	
	TMap<TWeakObjectPtr<ATerWalkerCharacter>, int32> EnemyToSquadIndex;
};
