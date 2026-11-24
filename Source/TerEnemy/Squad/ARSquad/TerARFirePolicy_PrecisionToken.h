#pragma once

#include "CoreMinimal.h"
#include "TerARFirePolicy.h"
#include "TerARFirePolicy_PrecisionToken.generated.h"

// A) 원거리 스쿼드 인원 중 2명만 필중 사격하고 나머지는 일반/집중 사격 동작을 취하고 명중률을 현재의 일반 사격 명중률로 한다.
UCLASS(meta = (DisplayName = "A: Precision Token"))
class TERENEMY_API UTerARFirePolicy_PrecisionToken : public UTerARFirePolicy
{
	GENERATED_BODY()

public:
	virtual void Initialize(UTerARSquadSubsystem* InSquad) override;
	virtual void OnMemberJoined(ATerAssaultRifleWalkerCharacter* Walker) override;
	virtual void OnMemberLeft(ATerAssaultRifleWalkerCharacter* Walker) override;
	virtual void FillFireOrder(const ATerAssaultRifleWalkerCharacter* Walker, FTerARFireOrder& InOutOrder) override;
	virtual void OnFireFinished(ATerAssaultRifleWalkerCharacter* Walker, const FTerARFireResult& Result) override;

private:
	UPROPERTY() 
	TArray<TObjectPtr<ATerAssaultRifleWalkerCharacter>> PerfectAttackTokenOrder;
	
	void UpdateMaxPerfectAttackTokenCount();
	
	int32 MaxPerfectAttackTokenCount = 1;
	float MinNotPerfectShotAccuracy = 0.2f;
	float MaxNotPerfectShotAccuracy = 0.4f;
	float FocusedAccuracyThreshold = 0.3f;
};