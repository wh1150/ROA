#include "TerMeleeSquadSubsystem.h"
#include "Character/TerMeleeWalkerCharacter.h"
#include "Data/TerEnemyAttributeSet.h"
#include "Engine/World.h"
#include "Squad/TerWalkerSquadConfig.h"

bool UTerMeleeSquadSubsystem::CanAccept(const ATerWalkerCharacter* Walker) const
{
	return Cast<ATerMeleeWalkerCharacter>(Walker) != nullptr;
}

void UTerMeleeSquadSubsystem::OnMemberAdded(ATerWalkerCharacter* Walker)
{
	QueueReevaluate();
}

void UTerMeleeSquadSubsystem::OnMemberRemoved(ATerWalkerCharacter* Walker)
{
	AttackTokenHolders.Remove(Walker);
	QueueReevaluate();
}

// 공격권 부여
void UTerMeleeSquadSubsystem::Reevaluate()
{
	// 무효 멤버 제거. 보유 공격권은 OnMemberRemoved에서 회수된다.
	RemoveInvalidMembers();

	// 최대 공격권 수 업데이트
	UpdateMaxAttackTokenCount();

	if (AttackTokenHolders.Num() >= MaxAttackTokenCount) return;

	// 유효한 walker에 대해서만 저장, 카메라 투영 데이터 저장. 아래 반복문에서 여러 번 사용을 위함.
	const TArray<TObjectPtr<ATerWalkerCharacter>>& SquadMembers = GetMembers();
	const int32 SquadNum = SquadMembers.Num();
	TArray<bool> IsWalkerOnPlayerScreenArray;
	IsWalkerOnPlayerScreenArray.SetNum(SquadNum);
	for (int32 Index = 0; Index < SquadNum; ++Index)
	{
		IsWalkerOnPlayerScreenArray[Index] = IsWalkerOnPlayerScreen(SquadMembers[Index]);
	}

	const double Now = GetWorld()->GetTimeSeconds();
	while (AttackTokenHolders.Num() < MaxAttackTokenCount)
	{
		double PriorityScoreOnScreen = -1.f;
		double PriorityScoreOutScreen = -1.f;
		int32 HighestPriorityIndexOnScreen = -1;
		int32 HighestPriorityIndexOutScreen = -1;
		for (int32 Index = 0; Index < SquadNum; ++Index)
		{
			ATerWalkerCharacter* CurrentMember = SquadMembers[Index];
			if (AttackTokenHolders.Contains(CurrentMember)) continue;

			const UTerEnemyAttributeSet* WalkerAttributeSet = CurrentMember->AttributeSet;
			const float Health = WalkerAttributeSet->GetHealth();
			const float MaxHealth = WalkerAttributeSet->GetMaxHealth();
			if (Health <= 0.f || MaxHealth <= 0.f) continue;

			// 남은 체력이 낮을 수록, 공격 마치고 대기한 시간이 길 수록 우선순위 높음. 체력에 가중치 85% 설정됨.
			const double HealthRatio = FMath::Clamp(Health / MaxHealth, 0.0, 1.0);
			const double WaitScore = FMath::Clamp((Now - CurrentMember->LastAttackEndTime) / 8.0, 0.0, 1.0);
			const double CurrentPriorityScore = 0.85 * (1.0 - HealthRatio) + 0.15 * WaitScore;
			if (IsWalkerOnPlayerScreenArray[Index])
			{
				if (PriorityScoreOnScreen < CurrentPriorityScore)
				{
					PriorityScoreOnScreen = CurrentPriorityScore;
					HighestPriorityIndexOnScreen = Index;
				}
			}
			else
			{
				if (PriorityScoreOutScreen < CurrentPriorityScore)
				{
					PriorityScoreOutScreen = CurrentPriorityScore;
					HighestPriorityIndexOutScreen = Index;
				}
			}
		}

		if (HighestPriorityIndexOnScreen != -1)
		{
			AttackTokenHolders.Add(SquadMembers[HighestPriorityIndexOnScreen]);
		}
		else if (HighestPriorityIndexOutScreen != -1)
		{
			AttackTokenHolders.Add(SquadMembers[HighestPriorityIndexOutScreen]);
		}
		else return;
	}
}

void UTerMeleeSquadSubsystem::ReleaseAttackToken(ATerWalkerCharacter* Walker)
{
	if (!IsValid(Walker)) return;

	if (AttackTokenHolders.Remove(Walker) > 0)
	{
		QueueReevaluate();
	}
}

// 공격권 소유 여부 반환
bool UTerMeleeSquadSubsystem::HasAttackToken(ATerWalkerCharacter* Walker) const
{
	return IsValid(Walker) && AttackTokenHolders.Contains(Walker);
}

// 최대 공격권 수 업데이트
void UTerMeleeSquadSubsystem::UpdateMaxAttackTokenCount()
{
	const UTerWalkerSquadConfig* Config = GetSquadConfig();
	if (!IsValid(Config)) return;

	const int32 MemberCount = GetMembers().Num();
	int32 SelectedThreshold = 0;
	int32 SelectedLimit = 0;

	for (const TPair<int32, int32>& Rule : Config->MaxAttackTokenBySquadSize)
	{
		if (Rule.Key < 1 || Rule.Value < 0) continue;
		if (Rule.Key > MemberCount || Rule.Key <= SelectedThreshold) continue;

		SelectedThreshold = Rule.Key;
		SelectedLimit = Rule.Value;
	}

	MaxAttackTokenCount = FMath::Min(SelectedLimit, MemberCount);
}
