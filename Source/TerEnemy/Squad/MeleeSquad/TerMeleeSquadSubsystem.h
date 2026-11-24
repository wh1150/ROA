#pragma once

#include "CoreMinimal.h"
#include "Squad/TerWalkerSquadSubsystem.h"
#include "TerMeleeSquadSubsystem.generated.h"

// 근접 walker 스쿼드. 동시에 공격하는 개체 수를 공격권으로 제한한다.
UCLASS()
class TERENEMY_API UTerMeleeSquadSubsystem : public UTerWalkerSquadSubsystem {
	GENERATED_BODY()

public:
	void ReleaseAttackToken(ATerWalkerCharacter* Walker);
	bool HasAttackToken(ATerWalkerCharacter* Walker) const;
	
protected:
	virtual bool CanAccept(const ATerWalkerCharacter* Walker) const override;
	virtual void OnMemberAdded(ATerWalkerCharacter* Walker) override;
	virtual void OnMemberRemoved(ATerWalkerCharacter* Walker) override;
	virtual void Reevaluate() override;

private:
	void UpdateMaxAttackTokenCount();

	// 공격권 보유 멤버
	UPROPERTY()
	TArray<TObjectPtr<ATerWalkerCharacter>> AttackTokenHolders;

	int32 MaxAttackTokenCount = 2;
};
