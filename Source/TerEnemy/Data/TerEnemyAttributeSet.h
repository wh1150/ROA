#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/TerCharacterAttributeSet.h"
#include "TerEnemyAttributeSet.generated.h"

struct FGameplayEffectSpec;

DECLARE_MULTICAST_DELEGATE_TwoParams(FTerIncomingDamageDelegate, const FGameplayEffectSpec&, float);

#define TER_CHARACTER_ATTRIBUTE_ACCESSORS(Name) \
GAMEPLAYATTRIBUTE_PROPERTY_GETTER(UTerCharacterAttributeSet, Name) \
GAMEPLAYATTRIBUTE_VALUE_GETTER(Name) \
GAMEPLAYATTRIBUTE_VALUE_SETTER(Name) \
GAMEPLAYATTRIBUTE_VALUE_INITTER(Name)

UCLASS()
class TERENEMY_API UTerEnemyAttributeSet : public UTerCharacterAttributeSet {
	GENERATED_BODY()
	
};
