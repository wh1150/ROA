#pragma once

#include "CoreMinimal.h"
#include "TerARFirePolicy.h"
#include "Engine/TimerHandle.h"
#include "TerARFirePolicy_HitBudget.generated.h"

// C) 30초마다 최소/최대 명중 횟수를 지정하여 명중률을 유동적으로 조절한다.
UCLASS(meta = (DisplayName = "C: Hit Budget"))
class TERENEMY_API UTerARFirePolicy_HitBudget : public UTerARFirePolicy
{
	GENERATED_BODY()

public:
	virtual void Initialize(UTerARSquadSubsystem* InSquad) override;
	virtual void OnMemberJoined(ATerAssaultRifleWalkerCharacter* Walker) override;
	virtual void OnMemberLeft(ATerAssaultRifleWalkerCharacter* Walker) override;
	virtual void FillFireOrder(const ATerAssaultRifleWalkerCharacter* Walker, FTerARFireOrder& InOutOrder) override;
	virtual bool ResolveShot(ATerAssaultRifleWalkerCharacter* Walker, bool bRolledHit) override;
	virtual void RevokeHit(ATerAssaultRifleWalkerCharacter* Walker) override;
	virtual void OnFireFinished(ATerAssaultRifleWalkerCharacter* Walker, const FTerARFireResult& Result) override;

private:
	// 명중률을 지시했지만 아직 쏘지 않은 공격. 이 몫을 부족분에서 빼서 같은 부족분을 여러 개체가 중복으로 채우지 않게 한다.
	struct FPendingAttack
	{
		float HitChancePerShot = 0.f;
		int32 ShotsLeft = 0;
	};

	void ClearPendingAttack(const ATerAssaultRifleWalkerCharacter* Walker);
	void GetPendingTotals(float& OutHits, int32& OutShots) const;

	void StartWindow();
	void UpdateHitCountRange();
	int32 GetMemberCount() const;
	float GetElapsedTime() const;
	float GetSquadShotRate(float ElapsedTime) const;
	float GetBaseAccuracy(float ElapsedTime) const;
	float GetTargetAccuracy(float PendingHits, int32 PendingShots, int32 ShotsPerAttack) const;

	TMap<TWeakObjectPtr<const ATerAssaultRifleWalkerCharacter>, FPendingAttack> PendingAttacks;

	FTimerHandle WindowTimerHandle;
	float ShotRatePerMember = 0.43f; // 1명당 사격 속도 이동평균 (발/초)
	double WindowStartTime = 0.0;
	int32 WindowShotCount = 0;	// 이번 구간에 쏜 탄 수
	int32 WindowHitCount = 0;	// 이번 구간에 정책이 명중으로 기록한 탄 수
	int32 TargetHitCount = 0;	// 이번 구간 목표 명중 수. [MinHitCount, MaxHitCount]
	int32 MinHitCount = 0;
	int32 MaxHitCount = 0;
	
	// Config 값
	float WindowDuration = 30.f;
	float HitCountLogScale = 0.5f;
	float LookaheadTime = 6.f;
	float MinAccuracy = 0.05f;
	float MaxAccuracy = 1.f;
	float AccuracyDeviationRatio = 0.4f;
	float FocusedAccuracyRatio = 1.25f;
	float PerfectAccuracyRatio = 1.6f;
	float CatchUpTime = 5.f;
	int32 MinHitCountBase = 6;
	int32 MaxHitCountBase = 10;
};
