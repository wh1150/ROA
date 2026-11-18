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

	/**
	 * 처음부터 배운 상태로 시작하는 스킬(무료 지급, 스킬 초기화 후에도 유지).
	 * 여기서는 수정할 수 없다. WBP_SkillTree의 노드에서 Learned By Default를 켜거나 끄면 자동으로 들어가고 빠진다.
	 * (트리의 Default Skill Set에 이 DA가 지정돼 있어야 한다. 바뀐 뒤 이 DA도 저장할 것)
	 * 구글 시트 가져오기는 이 값을 건드리지 않는다.
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Skill")
	FGameplayTagContainer DefaultSkills;

	/** Returns the definition with this tag, or null when it is missing or registered more than once. */
	UFUNCTION(BlueprintPure, Category="Ter|Skills")
	const UTerSkillDefinition* FindDefinition(FGameplayTag SkillTag) const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};
