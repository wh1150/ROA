#pragma once

#include "Boss/TerBossMontageSectionLoop.h"
#include "Combat/Component/TerCombatComponent.h"
#include "Components/ActorComponent.h"
#include "TerStalkerLegBreakComponent.generated.h"

class UAnimMontage;
class UBossPatternData;
struct FBossArmorHitResult;

// 스토커 다리 파괴 기믹 (user 2026-12-03, 레퍼런스: 몬헌 와일즈 오메가). 장갑이 깨진 다리는 끝까지 부서진 채다.
//  - 넘어짐: 한쪽 다리 3개가 모두 부서지면 그 다리의 주저앉기 대신 그쪽으로 넘어진다(장갑 파괴 리액션 몽타주
//    SideFallMontageL/R: 넘어짐 → FallLoopSection을 FallLoopCount번 버둥 → 일어남). 누워 있는 동안 포탑(약점)이 바닥
//    가까이 내려오고 받는 피해가 TurretWeakPointMultiplier배가 된다. 누워 있는 동안 다른 다리가 깨져도 리액션은 없다.
//    좌우 각각 한 번.
//  - 발악: 앞다리 2개가 모두 부서지면 그 다리의 주저앉기 대신 하던 공격을 끊고 FrontFrenzyPattern을 쓴다(한 번).
//    우선순위: 한 면 전부 파괴(넘어짐) > 앞다리 발악 > 장갑 파괴·경직 리액션. 같은 타격으로 넘어짐 조건도 채우면
//    넘어짐이 먼저고 일어난 뒤 발악한다. 일반 장갑 파괴·경직 리액션 중이면 그 리액션을 끊고 바로 발악한다.
UCLASS(ClassGroup=(Boss), meta=(BlueprintSpawnableComponent))
class TERGAME_API UStalkerLegBreakComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UStalkerLegBreakComponent();

	// 왼쪽 다리 3개가 부서졌을 때 왼쪽으로 넘어지는 몽타주(섹션: 넘어짐 / FallLoopSection / 일어남).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|LegBreak")
	TObjectPtr<UAnimMontage> SideFallMontageL;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|LegBreak")
	TObjectPtr<UAnimMontage> SideFallMontageR;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|LegBreak")
	FName FallLoopSection = TEXT("Struggle");

	// 누워서 버둥대는 루프(약 3초)를 반복할 횟수. 다운 시간 ≈ 넘어짐 + 루프 × 이 값 + 일어남.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|LegBreak", meta=(ClampMin="1"))
	int32 FallLoopCount = 4;

	// 넘어져 있는 동안 포탑 HurtBox가 받는 피해 배율(총 과열 배율과 겹치면 큰 쪽).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|LegBreak", meta=(ClampMin="1"))
	float TurretWeakPointMultiplier = 2.5f;

	// 앞다리 2개가 부서지면 쓰는 발악 패턴. 패턴 목록에 없어도 시작할 때 Ability를 부여한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|LegBreak")
	TObjectPtr<UBossPatternData> FrontFrenzyPattern;

	// 장갑 엔트리 이름(BP_BossEtasphera37 Armor).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|LegBreak")
	TArray<FName> LeftLegEntries = { TEXT("LF_Leg"), TEXT("LM_Leg"), TEXT("LR_Leg") };

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|LegBreak")
	TArray<FName> RightLegEntries = { TEXT("RF_Leg"), TEXT("RM_Leg"), TEXT("RR_Leg") };

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|LegBreak")
	TArray<FName> FrontLegEntries = { TEXT("LF_Leg"), TEXT("RF_Leg") };

	UFUNCTION(BlueprintPure, Category="Stalker|LegBreak")
	bool IsFallen() const { return bFallen; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	void OverrideDepletionReaction(FBossArmorHitResult& Result);
	bool AreAllBroken(const TArray<FName>& Entries) const;
	void SetFallen(bool bInFallen);
	void TryStartFrenzy();
	void ScheduleFrenzy();

	UFUNCTION()
	void HandleReactionRequested(const FTerCombatReactionResult Result, const FVector AttackDirection);

	UFUNCTION()
	void HandleReactionFinished(const FTerCombatReactionResult Result);

	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> PendingFallMontage;

	FBossMontageSectionLoop FallLoop;
	bool bFellLeft = false;
	bool bFellRight = false;
	bool bFallen = false;
	bool bFrenzyPending = false;
	bool bFrenzyUsed = false;
	int32 FrenzyStartRetries = 0;
};
