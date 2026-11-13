#pragma once

#include "Engine/DataAsset.h"
#include "TerWorldStreamingDefinition.generated.h"

class UDataLayerAsset;
class UWorld;

UENUM(BlueprintType)
enum class ETerWorldStreamingMode : uint8
{
	Sublevel,
	WorldPartition
};

/** Authored targets, not mutable world state. Lists live here because Dialogue payloads cannot contain arrays. */
UCLASS(BlueprintType)
class TERGAME_API UTerWorldStreamingDefinition : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="World Streaming")
	ETerWorldStreamingMode Mode = ETerWorldStreamingMode::Sublevel;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="World Streaming", meta=(EditCondition="Mode == ETerWorldStreamingMode::Sublevel"))
	TArray<TSoftObjectPtr<UWorld>> ShowLevels;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="World Streaming", meta=(EditCondition="Mode == ETerWorldStreamingMode::Sublevel"))
	TArray<TSoftObjectPtr<UWorld>> HideLevels;

	/** Opt-in utility unload. False keeps hidden targets resident until restoration/explicit flow cleanup. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="World Streaming")
	bool bUnloadHiddenTargets = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="World Streaming", meta=(EditCondition="Mode == ETerWorldStreamingMode::WorldPartition"))
	TArray<TSoftObjectPtr<UDataLayerAsset>> ShowDataLayers;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="World Streaming", meta=(EditCondition="Mode == ETerWorldStreamingMode::WorldPartition"))
	TArray<TSoftObjectPtr<UDataLayerAsset>> HideDataLayers;

	/** Destination coverage is explicit so it can load before the destination role's actors begin play. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="World Streaming", meta=(EditCondition="Mode == ETerWorldStreamingMode::WorldPartition"))
	FVector StreamingLocation = FVector::ZeroVector;

	/** Baseline destination coverage needed before respawn can resolve/register its original actors. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="World Streaming", meta=(EditCondition="Mode == ETerWorldStreamingMode::WorldPartition"))
	FVector RestorationLocation = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="World Streaming", meta=(ClampMin="1.0", Units="cm", EditCondition="Mode == ETerWorldStreamingMode::WorldPartition"))
	float StreamingRadius = 10000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="World Streaming", meta=(ClampMin="0.1", Units="s"))
	float LoadTimeout = 60.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="World Streaming", meta=(ClampMin="0.1", Units="s"))
	float ActivationTimeout = 60.0f;
};
