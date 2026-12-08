#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "TerWorldProgressTypes.generated.h"

/** A placed actor may own several independent kinds of permanent completion. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerWorldProgressKey
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|World Progress")
	FGameplayTag Kind;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|World Progress")
	FGuid Id;

	bool IsValid() const { return Kind.IsValid() && Id.IsValid(); }
	bool operator==(const FTerWorldProgressKey& Other) const { return Kind == Other.Kind && Id == Other.Id; }
	friend uint32 GetTypeHash(const FTerWorldProgressKey& Key)
	{
		return HashCombine(GetTypeHash(Key.Kind), GetTypeHash(Key.Id));
	}
};

UENUM(BlueprintType)
enum class ETerWorldProgressChange : uint8
{
	Completed,
	LastRest,
	Loaded,
	IgnoreCompletionChanged
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerWorldProgressRestPoint
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Ter|World Progress")
	FString MapPackage;

	UPROPERTY(BlueprintReadOnly, Category="Ter|World Progress")
	FGuid Id;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerWorldProgressChangedMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Ter|World Progress")
	ETerWorldProgressChange Change = ETerWorldProgressChange::Loaded;

	UPROPERTY(BlueprintReadOnly, Category="Ter|World Progress")
	FTerWorldProgressKey Key;

	UPROPERTY(BlueprintReadOnly, Category="Ter|World Progress")
	FGuid LastRestId;

	UPROPERTY(BlueprintReadOnly, Category="Ter|World Progress")
	bool bIgnoreCompletedProgress = false;

	UPROPERTY(BlueprintReadOnly, Category="Ter|World Progress")
	FString MapPackage;

	UPROPERTY(BlueprintReadOnly, Category="Ter|World Progress")
	FString LastRestMap;
};

/** Legacy development v1 payload; new captures use FTerGlobalWorldProgressSaveData. */
USTRUCT()
struct FTerWorldProgressSaveData
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FTerWorldProgressKey> Completed;

	UPROPERTY()
	FGuid LastRestId;
};

USTRUCT()
struct FTerWorldProgressMapSaveData
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FTerWorldProgressKey> Completed;

	/** Spawner GUID and item PrimaryAssetId, joined into a JSON map key. */
	UPROPERTY()
	TMap<FString, int32> DropCounts;
};

/** World.Progress replaces every map's records as one atomic section. */
USTRUCT()
struct FTerGlobalWorldProgressSaveData
{
	GENERATED_BODY()

	UPROPERTY()
	TMap<FString, FTerWorldProgressMapSaveData> Maps;

	UPROPERTY()
	FTerWorldProgressRestPoint LastRest;

	/** Persistent map the player was last sent to by a level transition; empty means use LastRest's map. */
	UPROPERTY()
	FString CurrentMap;
};
