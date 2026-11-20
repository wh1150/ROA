#pragma once

#include "CoreMinimal.h"
#include "Squad/TerWalkerSquadSubsystem.h"
#include "TerARSquadSubsystem.generated.h"

class ATerAssaultRifleWalkerCharacter;
class UTerARFirePolicy;
struct FTerARFireResult;
struct FTerARFireOrder;

// AR walker 스쿼드.
UCLASS()
class TERENEMY_API UTerARSquadSubsystem : public UTerWalkerSquadSubsystem {
	GENERATED_BODY()

public:
	FTerARFireOrder RequestFireOrder(const ATerAssaultRifleWalkerCharacter* Walker);
	void ReportFireResult(ATerAssaultRifleWalkerCharacter* Walker, const FTerARFireResult& Result);
	bool CanStartFire(const ATerAssaultRifleWalkerCharacter* Walker) const;
	
protected:
	virtual void OnSquadBegin(ATerWalkerCharacter* FirstMember) override;
	virtual void OnSquadEnd() override;
	
	virtual bool CanAccept(const ATerWalkerCharacter* Walker) const override;
	virtual void OnMemberAdded(ATerWalkerCharacter* Walker) override;
	virtual void OnMemberRemoved(ATerWalkerCharacter* Walker) override;
	virtual void Reevaluate() override;
	
private:
	UPROPERTY() 
	TObjectPtr<UTerARFirePolicy> Policy;
	
	float BaseAccuracy = 1.f; // 정책에서 명중률 지정하지 않았을 때 기본 명중률. 1.0f이면 필중
	float FocusedAccuracyThreshold = 0.3f; // 최종 명중률이 이 값 이상이면 Focused, 미만이면 Normal 사격
};
