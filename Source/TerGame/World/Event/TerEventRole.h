#pragma once

#include "CoreMinimal.h"
#include "TerEventRole.generated.h"

class AActor;

/** Authoring classification only; a category does not search for or cast actors. */
UENUM(BlueprintType)
enum class ETerEventRoleType : uint8
{
	Player,
	Boss,
	Enemy,
	EventObject
};

/** Value-only role reference supported by the Dialogue payload codec. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerEventRole
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Event Role")
	FName Key;
};

/** Lives on the placed host, never inside a Dialogue Action payload. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerEventRoleBinding
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Event Role")
	ETerEventRoleType Type = ETerEventRoleType::EventObject;

	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Event Role")
	TArray<TObjectPtr<AActor>> Actors;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerEventSetActivePayload
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Event Action")
	FTerEventRole Role;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Event Action")
	bool bActive = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Event Action")
	bool bImmediate = false;
};

/** Shared key-only payload for the three spawner Actions (schema version 1). */
USTRUCT(BlueprintType)
struct TERGAME_API FTerEventSpawnerPayload
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Event Action")
	FTerEventRole Role;
};
