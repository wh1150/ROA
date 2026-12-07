#pragma once

#include "Boss/TerBossAIController.h"
#include "TerStalkerAIController.generated.h"

class UAnimMontage;

// 거리 존 (user 2026-11-25, 기획 문서 "스토커 거리 존 기반 패턴 설계"). 레드 = 집게 안쪽, 그린 = 다리 바깥~10 m.
UENUM(BlueprintType)
enum class EStalkerZone : uint8
{
	Red,
	Green
};

// 스토커 전용: 다리 사이로 파고든 플레이어를 쫓아다니지 않는다.
// 패턴이 정해지지 않았을 때 타겟이 ChaseStartDistance 밖으로 나가야 추적(Approach)을 시작하고,
// 시작한 추적은 ChaseStopDistance까지 이어간다. 그 안에서의 이동은 고른 패턴(준비 접근/거리 조절)이 맡는다.
//
// 존 감독 (먼저 움직이고, 그다음 고른다): 목표 존(레드/그린) 하나를 들고, 패턴이 끝난 뒤 타겟이 목표 존 거리
// 밖이면 다음 패턴 선택을 잠깐 막고 그 거리로 움직인다(레드는 다가가고, 그린은 대시 백으로 물러난다).
// 거리에 들어오면 선택을 풀어서, 패턴은 DA의 거리 점수로 그 존의 것이 자연스럽게 뽑힌다(DA에 존 표시 없음).
// MaxZoneMoveTime 안에 못 들어가거나 타겟이 ReturnDistance보다 멀면(거리 좁히기 패턴 거리) 그냥 고른다.
// 목표 존에서 패턴을 정해진 수만큼 쓰거나 상한 시간이 지나면, 진행 중인 패턴이 끝난 뒤 다른 존으로 넘어간다.
UCLASS(Blueprintable)
class TERGAME_API AStalkerAIController : public ABossAIController
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaSeconds) override;
	virtual float GetSpacingDistance(float Margin) const override;
	virtual bool CanSelectPattern() const override;
	virtual bool IsPatternAllowed(const UBossPatternData* Pattern) const override;

	// 다리 끝(약 7.4m) + 1m. 이 밖으로 나가면 추적을 시작한다. (존 감독을 끄면 이 값을 쓴다)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Stalker", meta=(ClampMin="0", Units="cm"))
	float ChaseStartDistance = 850.0f;

	// 추적을 시작한 뒤 이 거리까지 다가가면 멈춘다. 시작 거리보다 짧게 두어 경계에서 켜졌다 꺼지지 않게 한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Stalker", meta=(ClampMin="0", Units="cm"))
	float ChaseStopDistance = 750.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Stalker|Zone")
	bool bUseZoneDirector = true;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Stalker|Zone")
	EStalkerZone StartZone = EStalkerZone::Red;

	// 존 거리(보스 중심~타겟, 최소/최대). 시트의 적정 거리와 맞춘다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Stalker|Zone", meta=(Units="cm"))
	FVector2D RedRange = FVector2D(0.0f, 550.0f);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Stalker|Zone", meta=(Units="cm"))
	FVector2D GreenRange = FVector2D(550.0f, 1000.0f);

	// 존 거리 판정 여유(경계에 선 타겟 때문에 막혔다 풀렸다 하지 않게).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Stalker|Zone", meta=(ClampMin="0", Units="cm"))
	float ZoneTolerance = 50.0f;

	// 이 수만큼 공격 패턴을 쓰면 다음 존으로 넘어간다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Stalker|Zone", meta=(ClampMin="1"))
	int32 RedPatternCount = 4;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Stalker|Zone", meta=(ClampMin="1"))
	int32 GreenPatternCount = 3;

	// 패턴 수를 못 채워도 이 시간이 지나면 넘어간다(플레이어가 계속 피해서 늘어지는 것만 막는 상한).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Stalker|Zone", meta=(ClampMin="1", Units="s"))
	float RedMaxTime = 50.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Stalker|Zone", meta=(ClampMin="1", Units="s"))
	float GreenMaxTime = 40.0f;

	// 패턴 사이 추적 시작/정지 거리(존별). 레드는 집게 거리로 붙고, 그린은 다리 바깥에 머문다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Stalker|Zone", meta=(Units="cm"))
	FVector2D RedChaseStartStop = FVector2D(600.0f, 450.0f);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Stalker|Zone", meta=(Units="cm"))
	FVector2D GreenChaseStartStop = FVector2D(1000.0f, 800.0f);

	// 타겟이 이보다 멀면 선택을 막지 않는다(거리 좁히기 패턴 Rush/Pounce가 거리 점수로 나온다).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Stalker|Zone", meta=(Units="cm"))
	float RedReturnDistance = 900.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Stalker|Zone", meta=(Units="cm"))
	float GreenReturnDistance = 1300.0f;

	// 패턴이 끝난 뒤 존 거리로 움직이는 데 쓰는 최대 시간. 넘으면 지금 거리에서 고른다.
	// 레드는 길게: 물러나는 플레이어를 더 쫓아가고, 멀어지면 ReturnDistance 밖에서 Rush/Pounce가 나온다
	// (짧으면 중간 거리에서 그린 패턴이 섞인다, user 2026-11-25).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Stalker|Zone", meta=(ClampMin="0", Units="s"))
	float RedMaxZoneMoveTime = 5.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Stalker|Zone", meta=(ClampMin="0", Units="s"))
	float GreenMaxZoneMoveTime = 2.5f;

	// 그린인데 타겟이 너무 가까우면 이 몽타주(루트 모션 뒤로 빠지기)로 물러난다. 비우면 대시 없이 시간만 기다린다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Stalker|Zone")
	TObjectPtr<UAnimMontage> ZoneDashBackMontage;

	// 대시 백 뒤 다시 쓰기까지의 시간.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Stalker|Zone", meta=(ClampMin="0", Units="s"))
	float ZoneDashBackCooldown = 4.0f;

	// 타겟이 정면에서 이 각도 안일 때만 대시 백한다(뒤로 빠지는 방향이 타겟 반대쪽이 되게).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Stalker|Zone", meta=(ClampMin="0", ClampMax="180", Units="deg"))
	float ZoneDashBackMaxAngle = 75.0f;

	// 대시 백 전에 확인하는 뒤쪽 바닥 거리(최소). 실제로는 이번에 물러날 거리와 이 값 중 큰 쪽을 확인한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Stalker|Zone", meta=(ClampMin="0", Units="cm"))
	float ZoneDashBackClearance = 600.0f;

	// 대시 백이 끝났을 때 타겟이 그린 가운데(GreenRange 평균)에 오도록 루트 모션을 이 배율 안에서 늘이거나 줄인다.
	// (몽타주 원래 이동은 약 8.4 m라, 가까이서 그대로 쓰면 그린 밖으로 나간다)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Stalker|Zone")
	FVector2D ZoneDashBackScaleRange = FVector2D(0.4f, 1.1f);

	// 그린 근거리 밀어내기 (user 2026-11-26, 기획 문서 "그린 중 파고들기 대응"): 그린 단계에서 플레이어가 다리 안쪽으로
	// 파고들면 도망치지 않고 이 목록의 패턴(앞다리 밀쳐내기 등)으로 응답해 거리를 다시 그린으로 만든다.
	// - 그린 단계: 레드 전용 패턴(DA 적정 최대 거리 <= RedRange.Y)은 후보에서 빠지고, 이 목록의 패턴만 근거리에 남는다.
	// - 레드 단계: 이 목록의 패턴은 후보에서 빠진다(레드는 집게로 싸운다).
	// - 그린 진입 대시 백을 한 번 쓴 뒤에 다시 파고들면, 이 목록에 지금 쓸 수 있는 패턴이 있을 때 기다리지 않고 바로 고른다
	//   (대시 백을 다시 쓰지 않는다). 모두 쿨다운이면 전처럼 대시 백 또는 이동 시간 상한 뒤 선택.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Stalker|Zone")
	TArray<TObjectPtr<UBossPatternData>> GreenCloseRangePatterns;

	// 갇힘 감지 (user 2026-11-26): 타겟 반대쪽(보스 뒤) CorneredCheckDistance 안이 벽이나 낭떠러지로 막힌 상태가
	// CorneredHoldTime 동안 이어지면 보스 ASC에 Boss.Stalker.Cornered 태그를 붙인다. 탈출 전용 Rush 행
	// (DA_Stalker_RushEscape, RequiredTags = Cornered)이 이 태그가 있을 때만 높은 점수로 뽑혀 플레이어를 뚫고 빠져나간다.
	// 그 패턴이 시작되거나 뒤가 다시 트이면 태그를 뗀다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Stalker|Cornered")
	bool bDetectCornered = true;

	// 보스 캡슐 가장자리에서 뒤로 이만큼 막혀 있으면 갇힌 것으로 본다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Stalker|Cornered", meta=(ClampMin="0", Units="cm", EditCondition="bDetectCornered"))
	float CorneredCheckDistance = 400.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Stalker|Cornered", meta=(ClampMin="0", Units="s", EditCondition="bDetectCornered"))
	float CorneredHoldTime = 1.5f;

	// 보스 머리 위에 목표 존, 쓴 패턴 수, 시간, 거리, 대기 상태를 띄운다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Boss|Stalker|Zone")
	bool bShowZoneDebug = false;

	UFUNCTION(BlueprintPure, Category="Boss|Stalker|Zone")
	EStalkerZone GetTargetZone() const { return TargetZone; }

	// 지금 목표 존의 거리(최소, 최대). 공격 중 이동이 타겟을 이 안에 두려고 쓴다. 존 감독이 꺼져 있으면 (0, 추적 정지 거리).
	FVector2D GetZoneRange() const
	{
		return !bUseZoneDirector ? FVector2D(0.0f, ChaseStopDistance) : TargetZone == EStalkerZone::Red ? RedRange : GreenRange;
	}

private:
	void UpdateZoneDirector(float DeltaSeconds);
	void SetZone(EStalkerZone Zone);
	bool IsInTargetZone() const;
	bool TryZoneDashBack();
	bool IsGreenTooClose() const;
	bool HasReadyCloseRangePattern() const;
	void UpdateCornered(float DeltaSeconds);
	bool IsBackBlocked() const;
	void SetCorneredTag(bool bOn);

	bool bCorneredTagOn = false;
	float CorneredElapsed = 0.0f;
	float CorneredCheckTimer = 0.0f;
	bool bBackBlocked = false;
	bool bCornerWasPatternActive = false;

	EStalkerZone TargetZone = EStalkerZone::Red;
	bool bZoneStarted = false;
	bool bWasPatternActive = false;
	bool bDashingBack = false;
	// 이번 존 단계에서 대시 백을 이미 썼는지(그린 진입 대시 백은 한 번, 그다음 파고들기는 밀어내기 패턴으로).
	bool bZoneDashUsed = false;
	int32 ZonePatternsUsed = 0;
	float ZoneElapsed = 0.0f;
	// 마지막 패턴이 끝난 뒤(또는 존이 바뀐 뒤) 존 거리로 움직인 시간.
	float ZoneMoveElapsed = 0.0f;
	double NextDashBackAt = 0.0;
	float SavedRootMotionScale = 1.0f;
};
