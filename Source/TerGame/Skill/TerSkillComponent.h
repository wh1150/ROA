#pragma once

#include "Components/ActorComponent.h"
#include "GameplayEffectTypes.h"
#include "GameplayTagContainer.h"
#include "Save/TerSaveSectionParticipant.h"
#include "TerSkillComponent.generated.h"

class UAbilitySystemComponent;
class UTerSkillDefinition;
class UTerSkillSet;
class UTerSaveGameSubsystem;

USTRUCT()
struct FTerSkillSaveData
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FString> LearnedSkills;
};

DECLARE_MULTICAST_DELEGATE(FTerSkillsChanged);

/** PlayerState-owned learned skills and their removable GameplayEffects. */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerSkillComponent : public UActorComponent, public ITerSaveSectionParticipant
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintPure, Category="Ter|Skills")
	const UTerSkillDefinition* GetSkillDefinition(FGameplayTag SkillTag) const;

	/** Success means the skill was learned; save acceptance is reported separately. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Ter|Skills")
	bool LearnSkill(FGameplayTag SkillTag, bool& bOutSaveRequested, FString& OutError);

#if !UE_BUILD_SHIPPING
	/** Learns all missing skills in the assigned set for free, with one change notification and save request. */
	bool LearnAllSkills(int32& OutLearnedCount, bool& bOutSaveRequested, FString& OutError);
#endif

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Ter|Skills")
	bool ResetSkills(bool& bOutSaveRequested, FString& OutError);

	UFUNCTION(BlueprintPure, Category="Ter|Skills")
	bool HasSkill(FGameplayTag SkillTag) const { return LearnedSkills.HasTagExact(SkillTag); }

	UFUNCTION(BlueprintPure, Category="Ter|Skills")
	FGameplayTagContainer GetLearnedSkills() const { return LearnedSkills; }

	/** Broadcast after the learned set changes: learn, reset, default grants and save restore. */
	FTerSkillsChanged OnSkillsChanged;

	virtual FName GetSaveCategory() const override;
	virtual FName GetSaveSectionName() const override;
	virtual int32 GetSaveSectionVersion() const override { return 1; }
	virtual int32 GetSaveLoadPriority() const override { return 150; }
	virtual bool CaptureSaveData(FString& OutDataJson, FString& OutError) const override;
	virtual bool CollectSaveAssets(const FString& DataJson, bool bResetToDefault,
		const FTerSaveAssetCollectionContext& Context, FTerSaveAssetRequests& OutRequests, FString& OutError) const override;
	virtual bool PrepareSaveData(const FString& DataJson, bool bResetToDefault, FString& OutError) override;
	virtual bool ValidatePreparedSaveData(FString& OutError) const override;
	virtual void ApplyPreparedSaveData() override;
	virtual void DiscardPreparedSaveData() override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	friend class FTerSkillSaveLoadTest;

	/** Shared list of learnable skills; one asset is assigned to every PlayerState that uses it. */
	UPROPERTY(EditDefaultsOnly, Category="Ter|Skills")
	TObjectPtr<UTerSkillSet> SkillSet;

	UPROPERTY(Transient)
	FGameplayTagContainer LearnedSkills;

	TMap<FGameplayTag, FActiveGameplayEffectHandle> AppliedEffects;
	TMap<FGameplayTag, FGameplayEffectSpecHandle> PreparedEffects;
	bool bHasPreparedSaveData = false;
	bool bChangingSkills = false;

	UAbilitySystemComponent* GetAbilitySystem() const;
	UTerSaveGameSubsystem* GetSaveSubsystem() const;
	bool CanChangeSkills(FString& OutError) const;
	bool BuildSkillSpec(FGameplayTag SkillTag, FGameplayEffectSpecHandle& OutSpec, FString& OutError) const;
	/** The skill set's Default Skills (granted for free). */
	void GetDefaultSkills(FGameplayTagContainer& OutTags) const;
	/** Applies missing default skills for free. Used at game start and after a reset. */
	void GrantDefaultSkills();
};
