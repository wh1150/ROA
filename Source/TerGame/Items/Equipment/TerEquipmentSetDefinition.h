#pragma once
#include "Engine/DataAsset.h"
#include "Items/Equipment/TerEquipmentEffectSource.h"
#include "Items/Equipment/TerEquipmentSetTypes.h"
#include "TerEquipmentSetDefinition.generated.h"

struct FTerItemInfoContext;

USTRUCT(BlueprintType)
struct TERGAME_API FTerEquipmentSetStage
{
	GENERATED_BODY()
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta=(ClampMin="1"))
	int32 RequiredCount = 2;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta=(DisplayName="Effects"))
	TArray<FTerEquipmentEffectDefinition> EffectDefinitions;

	/** Hard references keep stage abilities resident with this directly referenced definition. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	TArray<TSubclassOf<UTerGameplayAbility_EquipmentPassive>> PassiveAbilities;
};

UCLASS(BlueprintType)
class TERGAME_API UTerEquipmentSetDefinition : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta=(Categories="Ter.Item.Set"))
	FGameplayTag SetTag;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	FText DisplayName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	TObjectPtr<UTerEquipmentEffectRegistry> EffectRegistry;

	/** Strictly increasing thresholds. All satisfied stages apply. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	TArray<FTerEquipmentSetStage> Stages;
	FTerEquipmentEffectSource GetEffectSource(int32 Index) const;

	FTerEquipmentSetSummary MakeSummary(int32 Count) const;

	void GetInfoRows(const FTerItemInfoContext& Context, TArray<FTerItemInfoRow>& Rows) const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif

private:
	friend class UTerEquipmentManagerComponent;
	FTerEquipmentSetSummary MakeSummary(int32 Count, TConstArrayView<const FTerEquipmentEffectSource*> ActiveSources) const;
};
