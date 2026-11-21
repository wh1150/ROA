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
	bool ResolveShot(ATerAssaultRifleWalkerCharacter* Walker, bool bRolledHit);
	void RevokeHit(ATerAssaultRifleWalkerCharacter* Walker);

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
	
	float BaseAccuracy = 1.f; // 정책이 없을 때 기본 명중률. 1.0f이면 필중
};
