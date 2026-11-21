#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "TerARFirePolicy.generated.h"

class ATerAssaultRifleWalkerCharacter;
class UTerARSquadSubsystem;
struct FTerARFireOrder; 
struct FTerARFireResult;

UCLASS(Abstract, EditInlineNew, DefaultToInstanced)
class TERENEMY_API UTerARFirePolicy : public UObject
{
	GENERATED_BODY()
	
public:
	virtual void Initialize(UTerARSquadSubsystem* InSquad);
	virtual bool CanStartFire(const ATerAssaultRifleWalkerCharacter* Walker) const { return true; } // C안에서 사용.
	
	virtual void OnMemberJoined(ATerAssaultRifleWalkerCharacter* Walker) {}
	virtual void OnMemberLeft(ATerAssaultRifleWalkerCharacter* Walker) {}
	// 사격 종류(FireType)와 명중률(Accuracy)을 채운다. CanStartFire가 true일 때만 호출된다.
	virtual void FillFireOrder(const ATerAssaultRifleWalkerCharacter* Walker, FTerARFireOrder& InOutOrder);
	// 탄 1발의 명중률 판정 결과를 받아 최종 명중 여부를 돌려준다. true면 정책의 명중으로 기록된다.
	virtual bool ResolveShot(ATerAssaultRifleWalkerCharacter* Walker, bool bRolledHit) { return bRolledHit; }
	// ResolveShot에서 명중으로 허가한 탄이 엄폐물·회피로 플레이어에게 맞지 않았을 때 호출된다.
	virtual void RevokeHit(ATerAssaultRifleWalkerCharacter* Walker) {}
	virtual void OnFireFinished(ATerAssaultRifleWalkerCharacter* Walker, const FTerARFireResult& Result) {}
	virtual void Reevaluate() {}
	
protected:
	TWeakObjectPtr<UTerARSquadSubsystem> Squad;
};