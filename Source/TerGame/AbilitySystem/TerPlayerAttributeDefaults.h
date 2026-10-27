#pragma once

#include "Engine/DataAsset.h"
#include "TerPlayerAttributeDefaults.generated.h"

/** Initial player attribute base values. Runtime values remain in the AttributeSet. */
UCLASS(BlueprintType)
class TERGAME_API UTerPlayerAttributeDefaults : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Player Attributes", meta=(ClampMin="0.0"))
	float MaxPower = 100.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Player Attributes", meta=(ClampMin="1.0"))
	float MaxHealth = 100.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Player Attributes", meta=(ClampMin="1.0"))
	float MaxPoise = 100.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Player Attributes", meta=(ClampMin="0.0"))
	float MaxRegenerativeArmor = 50.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Player Attributes", meta=(ClampMin="0.0"))
	float AttackPower = 300.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Player Attributes|Attack Speed", meta=(ClampMin="0.01"))
	float AttackSpeedMultiplier = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Player Attributes", meta=(ClampMin="0.0"))
	float ImpactPower = 30.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Player Attributes|Dash", meta=(ClampMin="0.0", ClampMax="100.0"))
	float DashMaxChargesBonus = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Player Attributes|Dash", meta=(ClampMin="0.1", ClampMax="3.0"))
	float DashDistanceMultiplier = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Player Attributes|Guard", meta=(ClampMin="0.0", ClampMax="1.0"))
	float PerfectGuardDurationBonus = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Player Attributes|Damage", meta=(ClampMin="0.0", ClampMax="10.0"))
	float NormalTargetDamageBonus = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Player Attributes|Damage", meta=(ClampMin="0.0", ClampMax="10.0"))
	float EliteTargetDamageBonus = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Player Attributes|Damage", meta=(ClampMin="0.0", ClampMax="10.0"))
	float BossTargetDamageBonus = 0.0f;
};
