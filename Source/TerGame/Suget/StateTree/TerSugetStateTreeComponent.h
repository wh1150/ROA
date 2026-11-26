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
	// --- 실행 중인 상태 이름을 조회한다. Gameplay Debugger가 없는 패키징 빌드에서도 지원한다.
	UFUNCTION(BlueprintPure, Category="Ter|Suget|Behavior")
	TArray<FName> GetBehaviorStates() const;

	/** Builds only the Suget definition; called explicitly by the editor setup script. */
	UFUNCTION(BlueprintCallable, Category="Ter|Suget|Behavior", meta=(DevelopmentOnly))
	static UStateTree* CreateDefaultDefinition();
protected:
	friend struct FTerSugetStateTreeTestAccess;
	// 소유 액터의 "Ter|Suget|..." 하위 카테고리와 겹치면 디테일 패널이 인라인 컴포넌트를 무한 재귀 생성한다.
	UPROPERTY(EditDefaultsOnly, Category="StateTree")
	TObjectPtr<UStateTree> BehaviorDefinition;
};
