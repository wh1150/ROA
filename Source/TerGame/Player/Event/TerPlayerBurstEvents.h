#pragma once

#include "Abilities/GameplayAbilityTargetTypes.h"
#include "GameplayTagContainer.h"
#include "TerPlayerBurstEvents.generated.h"

/** Player-event details. SingleTargetHit remains at index zero on hit/kill events. */
USTRUCT()
struct TERGAME_API FTerPlayerBurstEventData : public FGameplayAbilityTargetData
{
	GENERATED_BODY()

	UPROPERTY()
	int32 FollowUpStage = 0;

	UPROPERTY()
	float HealthDamage = 0.0f;

	virtual UScriptStruct* GetScriptStruct() const override { return StaticStruct(); }
	bool NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bOutSuccess)
	{
		Ar << FollowUpStage;
		Ar << HealthDamage;
		bOutSuccess = !Ar.IsError();
		return true;
	}
};

template<> struct TStructOpsTypeTraits<FTerPlayerBurstEventData> : TStructOpsTypeTraitsBase2<FTerPlayerBurstEventData>
{
	enum { WithNetSerializer = true };
};

namespace TerPlayerBurstEvents
{
	TERGAME_API int32 GetNumber(FGameplayTag AttackTag);
	TERGAME_API FGameplayTag GetNumberedTag(FGameplayTag Event, int32 Number);
}
