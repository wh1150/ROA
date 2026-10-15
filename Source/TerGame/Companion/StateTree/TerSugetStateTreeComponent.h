// Copyright Epic Games, Inc. All Rights Reserved.
#pragma once
#include "Components/StateTreeComponent.h"
#include "TerSugetStateTreeComponent.generated.h"

UCLASS(ClassGroup=AI, meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerSugetStateTreeComponent : public UStateTreeComponent
{
	GENERATED_BODY()
public:
	UTerSugetStateTreeComponent();
	void StartBehavior();
	void SelectBehavior();
	void TickBehavior(float DeltaSeconds);
	UFUNCTION(BlueprintPure, Category="Ter|Suget|Behavior")
	TArray<FName> GetBehaviorStates() const { return GetActiveStateNames(); }

	/** Builds only the Suget definition; called explicitly by the editor setup script. */
	UFUNCTION(BlueprintCallable, Category="Ter|Suget|Behavior", meta=(DevelopmentOnly))
	static UStateTree* CreateDefaultDefinition();
protected:
	UPROPERTY(EditDefaultsOnly, Category="Ter|Suget|Behavior")
	TSoftObjectPtr<UStateTree> BehaviorDefinition;
};
