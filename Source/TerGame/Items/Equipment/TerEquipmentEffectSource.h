#pragma once
#include "CoreMinimal.h"
#include "Combat/TerTimeTypes.h"
#include "GameplayEffectTypes.h"
#include "Engine/DataTable.h"
#include "UObject/SoftObjectPtr.h"
#include "TerEquipmentEffectSource.generated.h"
class UAbilitySystemComponent;
class UTerEquipmentEffectRegistry;
class UTerGameplayAbility_EquipmentPassive;
class UGameplayEffect;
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

namespace TerEquipmentEffects
{
#if WITH_EDITOR
	/** Registry-only shape checks infer the supported timing from the GE's own policy. */
	TERGAME_API void CollectEffectShapeErrors(const UGameplayEffect& Effect, FGameplayTag SetByCallerTag,
		const FString& Path, TArray<FString>& Errors);
#endif
	inline bool IsEventEffect(ETerEquipmentEffectTiming Timing)
	{
		return Timing == ETerEquipmentEffectTiming::EventDuration || Timing == ETerEquipmentEffectTiming::EventInstant
			|| Timing == ETerEquipmentEffectTiming::EventStack;
	}
}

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

	/** World uses the GAS duration. Player/Real keep the GE infinite and expire it on the TimeControl clock (EventDuration only). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Effect|Event",
		meta=(EditCondition="Timing == ETerEquipmentEffectTiming::EventDuration || Timing == ETerEquipmentEffectTiming::EventStack"))
	FTerTimeValue Duration;

	/** EventDuration only. Blocks retriggering while active; Cooldown starts when the effect is removed. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Effect|Event",
		meta=(EditCondition="Timing == ETerEquipmentEffectTiming::EventDuration", EditConditionHides))
	bool bCooldownAfterDuration = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Effect", meta=(MultiLine=true))
	FText Description;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Effect|Event", meta=(Categories="Ter.Player.Event"))
	FGameplayTag EventTag;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Effect|Event", meta=(Categories="Ter"))
	FGameplayTagQuery EventTagConditions;

	/** Normalized item-only option; intentionally not editable on set stages. */
	UPROPERTY()
	bool bMatchEquippedBurstNumber = false;

	/** Measured on its own basis, independent of the GE and Duration. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Effect|Event")
	FTerTimeValue Cooldown;

	/** Diagnostic locator; never used to choose gameplay data. */
	UPROPERTY()
	FString SourceLabel;

	/** Equip-time resolution snapshot, retained by the existing EffectRuntime source. */
	UPROPERTY(Transient)
	TSubclassOf<UGameplayEffect> ResolvedEffectClass;

	UPROPERTY(Transient)
	FGameplayTag ResolvedSetByCallerTag;

	static FTerEquipmentEffectDefinition FromRow(const FTerEquipmentEffectEntry& Entry,
		const FTerEquipmentEffectRow& Row);

private:
	friend class UTerItemFragment_EquipmentEffects;
	static FTerEquipmentEffectDefinition FromRow(const FTerEquipmentEffectEntry& Entry,
		const FTerEquipmentEffectRow& Row, FString SourceLabel);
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

	UPROPERTY()
	FString SourceLabel;
	
	bool BuildEffectSpecs(UAbilitySystemComponent& ASC, UObject* SourceObject,
	                      TArray<FGameplayEffectSpecHandle>& OutSpecs, FString& OutError);
	bool BuildEventEffectSpec(const FTerEquipmentEffectDefinition& Entry, UAbilitySystemComponent& SourceASC,
	                          UAbilitySystemComponent& TargetASC, UObject* SourceObject,
	                          FGameplayEffectSpecHandle& OutSpec, FString& OutError) const;
	void GetInfoRows(TArray<FTerItemInfoRow>& OutRows) const;
	
#if WITH_EDITOR
	EDataValidationResult ValidateData(FDataValidationContext& Context, bool bHasMagnitudeData = true) const;
#endif

private:
	friend class UTerEquipmentEffectRuntime;
	bool ValidateEventEffectTarget(const FTerEquipmentEffectDefinition& Entry,
		UAbilitySystemComponent& TargetASC, FString& OutError) const;
};
