#pragma once

#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "TerEquipmentActorRegistry.generated.h"

/** Equipment actor tag -> actor class. Equipped content requests actors by tag; the pawn's EquipmentActorComponent spawns them. */
UCLASS(BlueprintType, Const)
class TERGAME_API UTerEquipmentActorRegistry : public UDataAsset
{
	GENERATED_BODY()

public:
	/** 장비가 요청하는 액터 태그와 실제로 스폰할 액터 클래스입니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Equipment Actors", meta=(ForceInlineRow, Categories="Ter.Item.Equipment.Actor"))
	TMap<FGameplayTag, TSoftClassPtr<AActor>> ActorClasses;

	/** Loads the class synchronously; null when the tag is not registered. */
	TSubclassOf<AActor> LoadActorClass(FGameplayTag ActorTag) const;
};
