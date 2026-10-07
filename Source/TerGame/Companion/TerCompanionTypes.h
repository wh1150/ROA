// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"

#include "TerCompanionTypes.generated.h"

class AActor;

UENUM(BlueprintType)
enum class ETerCompanionService : uint8
{
	None,
	Inventory,
	Settings,
};

UENUM(BlueprintType)
enum class ETerCompanionServiceResponse : uint8
{
	AvailableNow,
	Returning,
	Delayed,
	BlockedByCombat,
	Unavailable,
};

/** A behavior the companion may choose while several world and player requests compete. */
USTRUCT(BlueprintType)
struct FTerCompanionBehaviorRequest
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Companion")
	FName RequestId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Companion")
	FGameplayTag BehaviorTag;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Companion")
	TObjectPtr<AActor> TargetActor = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Companion")
	FVector TargetLocation = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Companion")
	bool bUseTargetLocation = false;

	double SubmittedAtSeconds = 0.0;
};

/** Per-companion personality tuning for one behavior. */
USTRUCT(BlueprintType)
struct FTerCompanionBehaviorPolicy
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Companion")
	FGameplayTag BehaviorTag;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Companion")
	float BasePriority = 0.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Companion", meta=(ClampMin="0.0"))
	float MinimumActiveTime = 0.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Companion", meta=(ClampMin="0.0"))
	float SwitchThreshold = 0.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Companion")
	bool bInterruptible = true;
};
