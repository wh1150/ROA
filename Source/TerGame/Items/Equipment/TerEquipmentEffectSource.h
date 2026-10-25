#pragma once
#include "CoreMinimal.h"
#include "GameplayEffectTypes.h"
#include "Engine/DataTable.h"
#include "UObject/SoftObjectPtr.h"
#include "TerEquipmentEffectSource.generated.h"
class UAbilitySystemComponent;
class UTerEquipmentEffectRegistry;
class UTerGameplayAbility_EquipmentPassive;
struct FTerEquipmentEffectRow;
struct FTerItemInfoRow;

UENUM(BlueprintType)
enum class ETerEquipmentEffectTiming : uint8
{
	Persistent,
	TagConditional,
	EventDuration,
	EventInstant,
	EventStack
};

UENUM(BlueprintType)
enum class ETerEquipmentEffectTarget : uint8
{
	Self,
	EventTarget
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerEquipmentEffectEntry
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Effect")
	ETerEquipmentEffectTiming Timing = ETerEquipmentEffectTiming::Persistent;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Effect")
	ETerEquipmentEffectTarget Target = ETerEquipmentEffectTarget::Self;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Effect",
		meta=(RowType="/Script/TerGame.TerEquipmentEffectRow"))
	FDataTableRowHandle MagnitudeRow;

	/** Matches this tag and its descendants. Only event timings may use event data. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Effect|Event", meta=(Categories="Ter.Player.Event"))
	FGameplayTag EventTag;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Effect|Event", meta=(Categories="Ter"))
	FGameplayTagQuery EventTagConditions;

	/** Only accept numbered burst events matching the physical equipment cell. Number zero never matches. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Effect|Event",
		meta=(EditCondition="Timing == ETerEquipmentEffectTiming::EventDuration || Timing == ETerEquipmentEffectTiming::EventInstant || Timing == ETerEquipmentEffectTiming::EventStack"))
	bool bMatchEquippedBurstNumber = false;

	bool IsEventEffect() const
	{
		return Timing == ETerEquipmentEffectTiming::EventDuration || Timing == ETerEquipmentEffectTiming::EventInstant
			|| Timing == ETerEquipmentEffectTiming::EventStack;
	}
};

/** Directly authored set effect and normalized item/set execution data. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerEquipmentEffectDefinition
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Effect")
	ETerEquipmentEffectTiming Timing = ETerEquipmentEffectTiming::Persistent;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Effect")
	ETerEquipmentEffectTarget Target = ETerEquipmentEffectTarget::Self;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Effect", meta=(Categories="Ter.Item.Effect"))
	FGameplayTag EffectTag;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Effect")
	float Magnitude = 0.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Effect", meta=(MultiLine=true))
	FText Description;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Effect|Event", meta=(Categories="Ter.Player.Event"))
	FGameplayTag EventTag;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Effect|Event", meta=(Categories="Ter"))
	FGameplayTagQuery EventTagConditions;

	/** Normalized item-only option; intentionally not editable on set stages. */
	UPROPERTY()
	bool bMatchEquippedBurstNumber = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Effect|Event", meta=(ClampMin="0", Units="s"))
	float CooldownSeconds = 0.0f;

	/** Diagnostic locator; never used to choose gameplay data. */
	UPROPERTY()
	FString SourceLabel;

	bool IsEventEffect() const
	{
		return Timing == ETerEquipmentEffectTiming::EventDuration || Timing == ETerEquipmentEffectTiming::EventInstant
			|| Timing == ETerEquipmentEffectTiming::EventStack;
	}

	static FTerEquipmentEffectDefinition FromRow(const FTerEquipmentEffectEntry& Entry,
		const FTerEquipmentEffectRow& Row);
};

/** Shared static execution contract. Exactly one owner key is populated. */
USTRUCT()
struct TERGAME_API FTerEquipmentEffectSource
{
	GENERATED_BODY()
	
	UPROPERTY()
	FName ItemRowName;
	
	UPROPERTY()
	FGameplayTag SetTag;
	
	UPROPERTY()
	TObjectPtr<UTerEquipmentEffectRegistry> EffectRegistry;
	
	UPROPERTY()
	TArray<FTerEquipmentEffectDefinition> Effects;
	
	UPROPERTY()
	TArray<TSoftClassPtr<UTerGameplayAbility_EquipmentPassive>> PassiveAbilities;
	
	bool ValidateLoadedEffects(FString& OutError) const;
	bool BuildEffectSpecs(UAbilitySystemComponent& ASC, UObject* SourceObject,
	                      TArray<FGameplayEffectSpecHandle>& OutSpecs, FString& OutError) const;
	bool BuildEventEffectSpec(const FTerEquipmentEffectDefinition& Entry, UAbilitySystemComponent& SourceASC,
	                          UAbilitySystemComponent& TargetASC, UObject* SourceObject,
	                          FGameplayEffectSpecHandle& OutSpec, FString& OutError) const;
	void GetInfoRows(TArray<FTerItemInfoRow>& OutRows) const;
	
#if WITH_EDITOR
	EDataValidationResult ValidateData(FDataValidationContext& Context) const;
#endif
};
