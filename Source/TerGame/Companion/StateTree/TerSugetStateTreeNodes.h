// Copyright Epic Games, Inc. All Rights Reserved.
#pragma once
#include "Companion/TerSuget.h"
#include "StateTreeTaskBase.h"
#include "StateTreeConditionBase.h"
#include "StateTreeConsiderationBase.h"
#include "TerSugetStateTreeNodes.generated.h"

UENUM()
enum class ETerSugetTreeAction : uint8
{
	None, Timers, Prepare, Follow, FollowPassing, FollowSettling, ReturnService, InterestMove, InterestPerform, InterestHop, InterestWatch,
	EncounterReaction, MoveToCover, PeekFromCover, Startled, IdleStage
};

UENUM()
enum class ETerSugetTreeTest : uint8
{
	BehaviorEligible, ReselectBehavior, IdleReturnRequested, BumpCount,
	EncounterReactionActive, CoverArrived, InterestApproaching, InterestHopping, InterestPerformReady, FollowNeedsMove
};

USTRUCT()
struct FTerSugetTreeNodeData
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, Category="Parameter")
	FGameplayTag Behavior;
	UPROPERTY(EditAnywhere, Category="Parameter")
	ETerSugetTreeAction Action = ETerSugetTreeAction::None;
	UPROPERTY(EditAnywhere, Category="Parameter")
	ETerSugetIdleStage IdleStage = ETerSugetIdleStage::HomeApproach;
	UPROPERTY(EditAnywhere, Category="Parameter")
	ETerSugetTreeTest Test = ETerSugetTreeTest::BehaviorEligible;
	UPROPERTY(EditAnywhere, Category="Parameter")
	int32 BumpCount = 0;
	UPROPERTY(EditAnywhere, Category="Parameter")
	bool bExpected = true;
	bool bInitialized = false;
	UPROPERTY(EditAnywhere, Category="Parameter")
	bool bActivateBehavior = false;
};

USTRUCT(meta=(DisplayName="Suget Action"))
struct TERGAME_API FTerSugetActionTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()
	using FInstanceDataType = FTerSugetTreeNodeData;
	FTerSugetActionTask() { bShouldStateChangeOnReselect = false; }
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;
};

USTRUCT(meta=(DisplayName="Suget Activate Behavior"))
struct TERGAME_API FTerSugetActivateBehaviorTask : public FTerSugetActionTask
{
	GENERATED_BODY()
	FTerSugetActivateBehaviorTask() { bShouldStateChangeOnReselect = true; }
};

USTRUCT(meta=(DisplayName="Suget Transition Condition"))
struct TERGAME_API FTerSugetBehaviorCondition : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()
	using FInstanceDataType = FTerSugetTreeNodeData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;
};

USTRUCT(meta=(DisplayName="Suget Behavior Priority"))
struct TERGAME_API FTerSugetBehaviorPriority : public FStateTreeConsiderationCommonBase
{
	GENERATED_BODY()
	using FInstanceDataType = FTerSugetTreeNodeData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual float GetScore(FStateTreeExecutionContext& Context) const override;
};
