#include "TerARFirePolicy_PrecisionToken.h"
#include "TerARSquadTypes.h"
#include "TerARSquadSubsystem.h"
#include "Squad/TerWalkerSquadConfig.h"
#include "Character/TerAssaultRifleWalkerCharacter.h"

void UTerARFirePolicy_PrecisionToken::Initialize(UTerARSquadSubsystem* InSquad)
{
	Super::Initialize(InSquad);
	
	const UTerWalkerSquadConfig* Config = Squad->GetSquadConfig();
	if (!IsValid(Config)) return;
	
	MinNotPerfectShotAccuracy = Config->MinNotPerfectShotAccuracy;
	MaxNotPerfectShotAccuracy = Config->MaxNotPerfectShotAccuracy;
	FocusedAccuracyThreshold = Config->FocusedAccuracyThreshold;
}

void UTerARFirePolicy_PrecisionToken::OnMemberJoined(ATerAssaultRifleWalkerCharacter* Walker)
{
	if (Walker) PerfectAttackTokenOrder.AddUnique(Walker);
	UpdateMaxPerfectAttackTokenCount();
}

void UTerARFirePolicy_PrecisionToken::OnMemberLeft(ATerAssaultRifleWalkerCharacter* Walker)
{
	PerfectAttackTokenOrder.RemoveAll([Walker](const TObjectPtr<ATerAssaultRifleWalkerCharacter>& W) { return W == Walker || !IsValid(W); });
	UpdateMaxPerfectAttackTokenCount();
}

// 필중 사격권이 있으면 필중 사격, 없으면 명중률을 뽑고 명중률에 따라 일반/집중 사격을 정한다.
void UTerARFirePolicy_PrecisionToken::FillFireOrder(const ATerAssaultRifleWalkerCharacter* Walker, FTerARFireOrder& InOutOrder)
{
	// Array의 앞에서 MaxTokenCount 미만의 인덱스에 있는 개체는 필중 사격권을 가진 것으로 간주됨.
	bool bPerfectDesignated = false;
	const int32 MaxTokenCount = FMath::Min(PerfectAttackTokenOrder.Num(), MaxPerfectAttackTokenCount);
	for (int32 Index = 0; Index < MaxTokenCount; ++Index)
	{
		if (PerfectAttackTokenOrder[Index] == Walker)
		{
			bPerfectDesignated = true;
			break;
		}
	}

	if (bPerfectDesignated)
	{
		InOutOrder.FireType = ETerARFireType::Perfect;
		InOutOrder.Accuracy = 1.f;
		return;
	}

	InOutOrder.Accuracy = FMath::FRandRange(MinNotPerfectShotAccuracy, MaxNotPerfectShotAccuracy);
	InOutOrder.FireType = InOutOrder.Accuracy >= FocusedAccuracyThreshold ? ETerARFireType::Focused : ETerARFireType::Normal;
}

// Walker 에게서 사격 결과를 받아 처리한다. 
void UTerARFirePolicy_PrecisionToken::OnFireFinished(ATerAssaultRifleWalkerCharacter* Walker, const FTerARFireResult& Result)
{
	// 필중 사격권을 가지고 있었고, 사격 성공 시 Array의 앞에서 빼고 뒤에 추가한다.
	if (Result.bCompleted && Result.FireType == ETerARFireType::Perfect)
	{
		const int32 Index = PerfectAttackTokenOrder.IndexOfByKey(Walker);
		const int32 MaxTokenCount = FMath::Min(PerfectAttackTokenOrder.Num(), MaxPerfectAttackTokenCount);
		if (Index != INDEX_NONE && Index < MaxTokenCount)
		{
			PerfectAttackTokenOrder.RemoveAt(Index);
			PerfectAttackTokenOrder.Add(Walker);
		}
	}
}

// 최대 필중 사격권 수 업데이트
void UTerARFirePolicy_PrecisionToken::UpdateMaxPerfectAttackTokenCount()
{
	const UTerWalkerSquadConfig* Config = Squad->GetSquadConfig();
	if (!IsValid(Config)) return;

	const int32 MemberCount = PerfectAttackTokenOrder.Num();
	int32 SelectedThreshold = 0;
	int32 SelectedLimit = 0;

	for (const TPair<int32, int32>& Rule : Config->MaxPerfectAttackTokenBySquadSize)
	{
		if (Rule.Key < 1 || Rule.Value < 0) continue;
		if (Rule.Key > MemberCount || Rule.Key <= SelectedThreshold) continue;

		SelectedThreshold = Rule.Key;
		SelectedLimit = Rule.Value;
	}

	MaxPerfectAttackTokenCount = FMath::Min(SelectedLimit, MemberCount);
}
