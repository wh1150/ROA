#pragma once

#include "CoreMinimal.h"
#include "Dialogue/TerDialogueTypes.h"
#include "TerDialogueSnapshot.generated.h"

UENUM(BlueprintType)
enum class ETerDialogueSnapshotPresentation : uint8
{
	Line,
	Choice
};

/** No live UObject, request ID, timer handle or translated presentation string is saved. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerDialogueSnapshotFrame
{
	GENERATED_BODY()
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Dialogue|Save")
	FSoftObjectPath Script;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Dialogue|Save")
	FName DialogueId;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Dialogue|Save")
	FString RuntimeFingerprint;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Dialogue|Save")
	FName CurrentNodeId;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Dialogue|Save")
	FName ReturnNodeId;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Dialogue|Save")
	bool bUIVisible = true;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Dialogue|Save")
	TMap<FName, FTerDialogueStoredActionResult> Results;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerDialogueSnapshotValue
{
	GENERATED_BODY()
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Dialogue|Save")
	FName Key;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Dialogue|Save")
	ENKMTextFormatArgumentType Type = ENKMTextFormatArgumentType::Text;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Dialogue|Save")
	FText Text;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Dialogue|Save")
	int64 Integer = 0;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Dialogue|Save")
	double Number = 0.0;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Dialogue|Save")
	ENKMTextGender Gender = ENKMTextGender::Neuter;
};

/** Only dialogue-local ValueMap providers are copied; other providers belong to the game save. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerDialogueSnapshotProvider
{
	GENERATED_BODY()
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Dialogue|Save")
	FName ProviderId;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Dialogue|Save")
	FSoftClassPath ProviderClass;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Dialogue|Save")
	TArray<FTerDialogueSnapshotValue> Values;
};

/** Embed in the project's USaveGame. Version/graph mismatches require an explicit game migration. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerDialogueSnapshot
{
	GENERATED_BODY()
	static constexpr int32 CurrentVersion = 3;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Dialogue|Save")
	int32 Version = CurrentVersion;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Dialogue|Save")
	ETerDialogueSnapshotPresentation Presentation = ETerDialogueSnapshotPresentation::Line;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Dialogue|Save")
	TArray<FTerDialogueSnapshotFrame> Frames;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Dialogue|Save")
	float RemainingDisplaySeconds = 0.0f;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Dialogue|Save")
	FGameplayTagContainer DialogueTags;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Dialogue|Save")
	TArray<FTerDialogueSnapshotProvider> LocalProviders;
};
