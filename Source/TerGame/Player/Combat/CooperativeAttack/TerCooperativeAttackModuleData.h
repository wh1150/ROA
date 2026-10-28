#pragma once

#include "Player/Combat/Data/TerBurstSlotUpgradeModuleData.h"
#include "TerCooperativeAttackModuleData.generated.h"

class UTerCooperativeAttackPattern;

/** A Burst Slot Upgrade Module that adds a cooperative attack to the single Burst it is equipped on. */
UCLASS(BlueprintType, meta=(DisplayName="Cooperative Attack Module"))
class TERGAME_API UTerCooperativeAttackModuleData : public UTerBurstSlotUpgradeModuleData
{
	GENERATED_BODY()

public:
	UTerCooperativeAttackModuleData();

	virtual void GetPreloadAssets(TArray<FSoftObjectPath>& OutPaths) const override;

	/** 버스트 본 동작에 나가는 협공입니다. 비우면 본 동작에는 협공이 나가지 않습니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cooperative Attack")
	TObjectPtr<UTerCooperativeAttackPattern> MainPattern;

	/** 후속타(Follow Up)마다 나가는 협공입니다. 순서는 버스트 모션의 후속타 목록과 같습니다. 비운 칸이나 없는 칸의 후속타에는 협공이 나가지 않습니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cooperative Attack")
	TArray<TObjectPtr<UTerCooperativeAttackPattern>> FollowUpPatterns;

	/** INDEX_NONE is the Burst's own motion; 0 and up are its follow-up attacks. */
	UTerCooperativeAttackPattern* GetPattern(int32 FollowUpIndex) const;
};
