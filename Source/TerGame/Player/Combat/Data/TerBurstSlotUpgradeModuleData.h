#pragma once

#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "Templates/SubclassOf.h"
#include "UObject/SoftObjectPath.h"
#include "TerBurstSlotUpgradeModuleData.generated.h"

class UNiagaraSystem;
class UTerGameplayAbility_EquipmentScript;

UCLASS(BlueprintType, meta=(DisplayName="Burst Slot Upgrade Module"))
class TERGAME_API UTerBurstSlotUpgradeModuleData : public UDataAsset
{
	GENERATED_BODY()

public:
	/** Shared by item Equipped bundles and the module ability residency request. */
	virtual void GetPreloadAssets(TArray<FSoftObjectPath>& OutPaths) const {}

	/** Granted while this module is equipped in a numbered BurstModule slot. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Burst Slot Upgrade Module")
	TSubclassOf<UTerGameplayAbility_EquipmentScript> GrantedAbility;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Burst Slot Upgrade Module")
	FText Name;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Burst Slot Upgrade Module")
	FText Description;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Burst Slot Upgrade Module|Effects")
	TMap<TObjectPtr<UNiagaraSystem>, TObjectPtr<UNiagaraSystem>> NiagaraOverrides;

	/** 이 모듈이 장착돼 있는 동안 플레이어에게 필요한 장비 액터입니다. 클래스는 Equipment Manager의 Equipment Actor Registry에서 찾습니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Burst Slot Upgrade Module", meta=(Categories="Ter.Item.Equipment.Actor"))
	FGameplayTagContainer EquipmentActors;
};
