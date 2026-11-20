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
	virtual void FillFireOrder(const ATerAssaultRifleWalkerCharacter* Walker, FTerARFireOrder& InOutOrder) {}
	virtual void OnFireFinished(ATerAssaultRifleWalkerCharacter* Walker, const FTerARFireResult& Result) {}
	virtual void Reevaluate() {}
	
protected:
	TWeakObjectPtr<UTerARSquadSubsystem> Squad;
};