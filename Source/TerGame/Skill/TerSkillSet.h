#pragma once

#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "TerSkillSet.generated.h"

class UTerSkillDefinition;

/** The skill definitions available to a player. Shared by every PlayerState that uses it. */
UCLASS(BlueprintType)
class TERGAME_API UTerSkillSet : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Skill")
	TArray<TObjectPtr<UTerSkillDefinition>> Skills;

	/** Returns the definition with this tag, or null when it is missing or registered more than once. */
	UFUNCTION(BlueprintPure, Category="Ter|Skills")
	const UTerSkillDefinition* FindDefinition(FGameplayTag SkillTag) const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};
