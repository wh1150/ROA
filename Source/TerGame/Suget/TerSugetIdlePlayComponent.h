// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TerSugetIdlePlayComponent.generated.h"

class ATerSuget;
class UTerCompanionMovementComponent;
enum class ETerSugetIdlePlay : uint8;
enum class ETerSugetIdleStage : uint8;

UCLASS()
class TERGAME_API UTerSugetIdlePlayComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerSugetIdlePlayComponent();

private:
	friend class ATerSuget;
	friend struct FTerSugetStateTreeAccess;
	friend struct FTerSugetStateTreeTestAccess;

	// --- 유휴 행동 요청 및 단계 실행 -----------------------------
	using EIdleBumpStage = ETerSugetIdleStage;
	void UpdateIdlePlayRequest(ATerSuget& Suget, FName RequestId);
	void EnterIdleStage(ATerSuget& Suget, EIdleBumpStage Stage);
	bool UpdateIdlePlay(ATerSuget& Suget, float DeltaSeconds, FName RequestId);
	void StopIdlePlay(ATerSuget& Suget);
	void SetIdleBumpStage(ATerSuget& Suget, EIdleBumpStage NewStage);
	static bool MoveToIdleGoal(UTerCompanionMovementComponent& Movement, const FVector& Goal);

	// --- 시선 연출 및 상태 조회 -----------------------------
	void ApplyLookRotation(const ATerSuget& Suget, const FVector& LeaderLookLocation, FRotator& TargetRotation) const;
	bool UsesTimedRotation() const;
	bool IsReturningHome() const;
	bool IsReturnRequested() const { return bIdleReturnRequested; }
	ETerSugetIdlePlay GetAction() const { return IdlePlayAction; }

	// --- 유휴 행동 런타임 상태 -----------------------------
	ETerSugetIdlePlay IdlePlayAction;
	double NextIdlePlayAt = 0.0;
	EIdleBumpStage IdleBumpStage;
	bool bIdleReturnRequested = false;
	int32 IdleBumpCount = 0;
	float IdleBumpPauseElapsed = 0.0f;
	FVector IdleGroundLocation = FVector::ZeroVector;
	FVector IdleBumpSide = FVector::ForwardVector;
	FVector IdlePlayForward = FVector::ForwardVector;
	FName PreIdlePlayExpression;
};
