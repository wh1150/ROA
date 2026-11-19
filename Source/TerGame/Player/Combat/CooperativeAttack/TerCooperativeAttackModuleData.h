#pragma once

#include "Player/Combat/Data/TerBurstSlotUpgradeModuleData.h"
#include "TerCooperativeAttackModuleData.generated.h"

class UTerCooperativeAttackPattern;

USTRUCT(BlueprintType)
struct TERGAME_API FTerCooperativeAttackBurstPatterns
{
	GENERATED_BODY()

	/** 버스트 본 동작에 나가는 협공입니다. 비우면 본 동작에는 협공이 나가지 않습니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cooperative Attack")
	TObjectPtr<UTerCooperativeAttackPattern> MainPattern;

	/** 후속타(Follow Up)마다 나가는 협공입니다. 순서는 버스트 모션의 후속타 목록과 같습니다. 비운 칸이나 없는 칸의 후속타에는 협공이 나가지 않습니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cooperative Attack")
	TArray<TObjectPtr<UTerCooperativeAttackPattern>> FollowUpPatterns;
};

/** One equipped module supplies cooperative attacks for all four Bursts. */
UCLASS(BlueprintType, meta=(DisplayName="Cooperative Attack Module"))
class TERGAME_API UTerCooperativeAttackModuleData : public UTerBurstSlotUpgradeModuleData
{
	GENERATED_BODY()

public:
	UTerCooperativeAttackModuleData();

	virtual void GetPreloadAssets(TArray<FSoftObjectPath>& OutPaths) const override;

	/** Entries 0 through 3 configure Burst 1 through 4, including each Burst's follow-ups. */
	UPROPERTY(EditAnywhere, EditFixedSize, BlueprintReadOnly, Category="Cooperative Attack")
	TArray<FTerCooperativeAttackBurstPatterns> BurstPatterns;

	/** INDEX_NONE is the Burst's own motion; 0 and up are its follow-up attacks. */
	UTerCooperativeAttackPattern* GetPattern(int32 BurstNumber, int32 FollowUpIndex) const;
};
