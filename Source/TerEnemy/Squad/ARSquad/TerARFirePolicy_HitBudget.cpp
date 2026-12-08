#include "TerARFirePolicy_HitBudget.h"
#include "TerARSquadTypes.h"
#include "TerARSquadSubsystem.h"
#include "Ability/TerGA_AssaultRifleWalkerAttack.h"
#include "Squad/TerWalkerSquadConfig.h"
#include "Character/TerAssaultRifleWalkerCharacter.h"
#include "Engine/World.h"
#include "TimerManager.h"

namespace TerARHitBudget
{
	// 구간 초반 사격 속도 추정에 사전값을 섞는 시간. 클수록 사전값 비중이 오래 유지된다.
	constexpr float ShotRatePriorTime = 5.f;
	// 구간이 끝날 때 1명당 사격 속도 이동평균에 실측값을 반영하는 비율
	constexpr float ShotRateBlend = 0.5f;

	// 표준정규분포 난수 (Box-Muller)
	float RandStandardNormal()
	{
		const float U1 = FMath::Max(FMath::FRand(), UE_KINDA_SMALL_NUMBER);
		const float U2 = FMath::FRand();
		return FMath::Sqrt(-2.f * FMath::Loge(U1)) * FMath::Cos(UE_TWO_PI * U2);
	}
}

void UTerARFirePolicy_HitBudget::Initialize(UTerARSquadSubsystem* InSquad)
{
	Super::Initialize(InSquad);

	if (const UTerWalkerSquadConfig* Config = Squad->GetSquadConfig(); IsValid(Config))
	{
		WindowDuration = FMath::Max(Config->HitWindowDuration, 1.f);
		MinHitCountBase = Config->MinHitCountBase;
		MaxHitCountBase = Config->MaxHitCountBase;
		HitCountLogScale = Config->HitCountLogScale;
		LookaheadTime = Config->HitLookaheadTime;
		MinAccuracy = Config->MinHitAccuracy;
		MaxAccuracy = FMath::Max(Config->MaxHitAccuracy, Config->MinHitAccuracy);
		AccuracyDeviationRatio = Config->HitAccuracyDeviationRatio;
		FocusedAccuracyRatio = Config->FocusedAccuracyRatio;
		PerfectAccuracyRatio = FMath::Max(Config->PerfectAccuracyRatio, Config->FocusedAccuracyRatio);
		ShotRatePerMember = Config->DefaultShotRatePerMember;
		CatchUpTime = Config->HitCatchUpTime;
	}

	UpdateHitCountRange();
	WindowStartTime = GetWorld()->GetTimeSeconds();
	StartWindow();
	GetWorld()->GetTimerManager().SetTimer(WindowTimerHandle, this, &ThisClass::StartWindow, WindowDuration, true);
}

// 인원 변화 시 최소/최대 명중 수 즉시 갱신. 이번 구간에 쌓인 명중 수는 유지한다.
void UTerARFirePolicy_HitBudget::OnMemberJoined(ATerAssaultRifleWalkerCharacter* Walker)
{
	UpdateHitCountRange();
}

void UTerARFirePolicy_HitBudget::OnMemberLeft(ATerAssaultRifleWalkerCharacter* Walker)
{
	ClearPendingAttack(Walker);
	UpdateHitCountRange();
}

// 진행률 기준 명중률에 개체별 편차를 더하고, 이번 구간 평균 명중률 대비 비율로 사격 타입을 정한다.
// 평균 명중률은 인원·사격 속도에 따라 달라지므로, 비율로 판단해야 인원과 상관없이 사격 타입이 고르게 섞인다.
void UTerARFirePolicy_HitBudget::FillFireOrder(const ATerAssaultRifleWalkerCharacter* Walker, FTerARFireOrder& InOutOrder)
{
	const UTerGA_AssaultRifleWalkerAttack* Attack = Walker ? Walker->GetActiveAssaultRifleAttackGA() : nullptr;
	const int32 ShotsPerAttack = Attack ? FMath::Max(1, Attack->GetSelectedShotCount())
		: GetDefault<UTerGA_AssaultRifleWalkerAttack>()->MinShotsPerBurst;
	const int32 PrecisionShotsPerAttack = Attack ? FMath::Max(1, Attack->GetPrecisionShotCount())
		: GetDefault<UTerGA_AssaultRifleWalkerAttack>()->MinPrecisionShotsPerBurst;

	// 이전 공격의 남은 몫은 이번 지시로 대체한다.
	ClearPendingAttack(Walker);

	float PendingHits = 0.f;
	int32 PendingShots = 0;
	GetPendingTotals(PendingHits, PendingShots);

	const float BaseAccuracy = GetBaseAccuracy(GetElapsedTime());
	const float Accuracy = GetTargetAccuracy(PendingHits, PendingShots, ShotsPerAttack)
		+ BaseAccuracy * AccuracyDeviationRatio * TerARHitBudget::RandStandardNormal();

	// 비율은 하한·상한을 적용하기 전 값으로 판단한다. 하한이 평균보다 높을 때 필중이 몰리지 않게 하기 위함.
	// 필중은 이번 공격의 모든 탄이 명중하므로, 진행 중인 몫까지 더해도 목표를 넘지 않을 때만 허가한다.
	const float Ratio = BaseAccuracy > UE_KINDA_SMALL_NUMBER ? Accuracy / BaseAccuracy : 0.f;
	const bool bPerfectAffordable = WindowHitCount + PendingHits + PrecisionShotsPerAttack <= TargetHitCount;
	if (Ratio >= PerfectAccuracyRatio && bPerfectAffordable)
	{
		InOutOrder.FireType = ETerARFireType::Perfect;
		InOutOrder.Accuracy = 1.f;
	}
	else
	{
		InOutOrder.FireType = Ratio >= FocusedAccuracyRatio ? ETerARFireType::Focused : ETerARFireType::Normal;
		InOutOrder.Accuracy = FMath::Clamp(Accuracy, MinAccuracy, MaxAccuracy);
	}

	const int32 ReservedShots = InOutOrder.FireType == ETerARFireType::Normal ? ShotsPerAttack : PrecisionShotsPerAttack;
	PendingAttacks.Add(Walker, { InOutOrder.Accuracy, ReservedShots });
}

// 탄 1발의 최종 명중 여부. 최대 명중 수에 도달하면 빗나감, 구간 끝에 최소 명중 수가 부족하면 강제 명중.
bool UTerARFirePolicy_HitBudget::ResolveShot(ATerAssaultRifleWalkerCharacter* Walker, bool bRolledHit)
{
	++WindowShotCount;

	// 이 탄의 몫을 진행 중인 공격에서 뺀다.
	if (FPendingAttack* Pending = PendingAttacks.Find(Walker))
	{
		if (--Pending->ShotsLeft <= 0) PendingAttacks.Remove(Walker);
	}

	if (WindowHitCount >= MaxHitCount) return false;

	bool bHit = bRolledHit;
	const float ElapsedTime = GetElapsedTime();
	const float RemainingTime = WindowDuration - ElapsedTime;
	if (!bHit && WindowHitCount < MinHitCount && RemainingTime <= CatchUpTime)
	{
		// 부족분을 남은 시간 동안의 예상 탄 수에 나눠 강제한다. 남은 탄이 적을수록 확률이 1에 가까워진다.
		const float ExpectedShots = FMath::Max(GetSquadShotRate(ElapsedTime) * RemainingTime, 1.f);
		bHit = FMath::FRand() < (MinHitCount - WindowHitCount) / ExpectedShots;
	}

	if (bHit) ++WindowHitCount;
	return bHit;
}

void UTerARFirePolicy_HitBudget::RevokeHit(ATerAssaultRifleWalkerCharacter* Walker)
{
	WindowHitCount = FMath::Max(WindowHitCount - 1, 0);
}

// 공격이 끝나면(취소 포함) 쏘지 않은 탄의 몫을 정리한다.
void UTerARFirePolicy_HitBudget::OnFireFinished(ATerAssaultRifleWalkerCharacter* Walker, const FTerARFireResult& Result)
{
	ClearPendingAttack(Walker);
}

void UTerARFirePolicy_HitBudget::ClearPendingAttack(const ATerAssaultRifleWalkerCharacter* Walker)
{
	PendingAttacks.Remove(Walker);

	// 파괴된 개체의 몫도 함께 정리한다.
	for (auto It = PendingAttacks.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid()) It.RemoveCurrent();
	}
}

// 진행 중인 공격의 기대 명중 수와 남은 탄 수 합계
void UTerARFirePolicy_HitBudget::GetPendingTotals(float& OutHits, int32& OutShots) const
{
	OutHits = 0.f;
	OutShots = 0;
	for (const TPair<TWeakObjectPtr<const ATerAssaultRifleWalkerCharacter>, FPendingAttack>& Pair : PendingAttacks)
	{
		OutHits += Pair.Value.HitChancePerShot * Pair.Value.ShotsLeft;
		OutShots += Pair.Value.ShotsLeft;
	}
}

// 새 구간 시작. 지난 구간의 사격 속도를 반영하고 목표 명중 수를 새로 뽑는다.
void UTerARFirePolicy_HitBudget::StartWindow()
{
	const double Now = GetWorld()->GetTimeSeconds();
	const double LastDuration = Now - WindowStartTime;
	UE_LOG(LogTemp, Error, TEXT("Target: %d - %d / %d"), TargetHitCount, WindowHitCount, WindowShotCount);
	// 한 발도 못 쏜 구간(플레이어 은신 등)은 사격 속도에 반영하지 않는다.
	if (WindowShotCount > 0 && LastDuration > UE_KINDA_SMALL_NUMBER)
	{
		const float MeasuredRate = WindowShotCount / static_cast<float>(LastDuration * GetMemberCount());
		ShotRatePerMember = FMath::Lerp(ShotRatePerMember, MeasuredRate, TerARHitBudget::ShotRateBlend);
	}

	WindowStartTime = Now;
	WindowShotCount = 0;
	WindowHitCount = 0;
	TargetHitCount = FMath::RandRange(MinHitCount, MaxHitCount);
}

// 최소/최대 명중 수 = 기본값 × (1 + 계수 × ln 인원)
void UTerARFirePolicy_HitBudget::UpdateHitCountRange()
{
	const float Scale = 1.f + HitCountLogScale * FMath::Loge(static_cast<float>(GetMemberCount()));
	MinHitCount = FMath::Max(FMath::RoundToInt(MinHitCountBase * Scale), 0);
	MaxHitCount = FMath::Max(FMath::RoundToInt(MaxHitCountBase * Scale), MinHitCount);
	TargetHitCount = FMath::Clamp(TargetHitCount, MinHitCount, MaxHitCount);
}

int32 UTerARFirePolicy_HitBudget::GetMemberCount() const
{
	return Squad.IsValid() ? FMath::Max(Squad->GetMembers().Num(), 1) : 1;
}

float UTerARFirePolicy_HitBudget::GetElapsedTime() const
{
	return FMath::Clamp(static_cast<float>(GetWorld()->GetTimeSeconds() - WindowStartTime), 0.f, WindowDuration);
}

// 스쿼드 전체가 1초에 몇 발을 쏘는지(발/초)를 추정. 구간 초반에는 사전값 비중이 크고, 시간이 지날수록 실측값 비중이 커진다.
float UTerARFirePolicy_HitBudget::GetSquadShotRate(float ElapsedTime) const
{
	const float PriorRate = ShotRatePerMember * GetMemberCount(); // 사전 추정치
	return (WindowShotCount + PriorRate * TerARHitBudget::ShotRatePriorTime) / (ElapsedTime + TerARHitBudget::ShotRatePriorTime);
}

// 이번 구간 평균 명중률: 목표 명중 수 / 구간 동안의 예상 탄 수
float UTerARFirePolicy_HitBudget::GetBaseAccuracy(float ElapsedTime) const
{
	const float WindowShots = GetSquadShotRate(ElapsedTime) * WindowDuration;
	return WindowShots > UE_KINDA_SMALL_NUMBER ? TargetHitCount / WindowShots : 0.f;
}

// 진행률 기준 명중률: LookaheadTime 뒤의 기준선(목표 × 경과 비율)까지 필요한 명중 수 / 그동안의 예상 탄 수
// 진행 중인 공격의 기대 명중과 탄은 이미 배정된 몫이므로 필요 명중 수와 예상 탄 수에서 뺀다.
// 하한·상한은 FillFireOrder에서 적용한다.
float UTerARFirePolicy_HitBudget::GetTargetAccuracy(float PendingHits, int32 PendingShots, int32 ShotsPerAttack) const
{
	const float ElapsedTime = GetElapsedTime();
	const float RemainingTime = WindowDuration - ElapsedTime;
	const float ExpectedHits = TargetHitCount * FMath::Min(ElapsedTime + LookaheadTime, WindowDuration) / WindowDuration;
	const float NeededHits = ExpectedHits - WindowHitCount - PendingHits;

	// 진행 중인 탄을 빼도 이번 공격의 탄 수만큼은 남긴다.
	const float ExpectedShots = GetSquadShotRate(ElapsedTime) * FMath::Min(LookaheadTime, RemainingTime);
	const float FreeShots = FMath::Max(ExpectedShots - PendingShots, static_cast<float>(ShotsPerAttack));
	return NeededHits / FreeShots;
}
