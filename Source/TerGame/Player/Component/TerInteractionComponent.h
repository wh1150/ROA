#pragma once

#include "Components/ActorComponent.h"
#include "Engine/OverlapResult.h"
#include "Interaction/TerInteractionTypes.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "TerInteractionComponent.generated.h"

UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerInteractionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerInteractionComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	const FTerInteractionOption* GetSelectedOption() const;
	bool IsCurrentOptionValid(const FTerInteractionOption& Option) const;
	bool HasOptions() const { return !Options.IsEmpty(); }
	void CycleSelection(int32 Direction);

private:
	friend class FTerInteractionSortCacheTest;
	void RefreshOptions();
	void UpdateSortedOptions(const FVector& Location);
	int32 FindScreenCenteredOption() const;
	void BroadcastPrompt(bool bForceClear = false, bool bForceBroadcast = false);
	void HandlePromptRequest(FGameplayTag Channel, const FTerInteractionPromptRequest& Request);
	bool IsLocallyControlledCharacter() const;
	bool IsPromptUnchanged(const FTerInteractionPromptMessage& Message) const;

#if !UE_BUILD_SHIPPING
	void DrawDebugOverlay();
#endif

	UPROPERTY(EditDefaultsOnly, Category="Ter|Interaction", meta=(ClampMin="1.0"))
	float SearchRadius = 250.0f;

	UPROPERTY(EditAnywhere, Category="Ter|Interaction|Debug")
	bool bShowDebug = false;

	FTimerHandle RefreshTimer;

	UPROPERTY(Transient)
	TArray<FTerInteractionOption> Options;
	UPROPERTY(Transient)
	TArray<FTerInteractionOption> PendingOptions;
	UPROPERTY(Transient)
	TArray<FTerInteractionOption> TargetOptions;
	UPROPERTY(Transient)
	TArray<TObjectPtr<AActor>> NearbyTargets;
	FGameplayMessageListenerHandle PromptRequestListener;
	TArray<FOverlapResult> OverlapScratch;
	TSet<TWeakObjectPtr<AActor>> ProcessedTargets;
	struct FSortKey
	{
		int32 Priority = 0;
		float Distance = 0;
		FName StableId;
	};
	TArray<FSortKey> SortKeys;
	TArray<int32> SortedIndices;

	UPROPERTY(Transient)
	FTerInteractionPromptMessage LastPromptMessage;

	int32 SelectedIndex = INDEX_NONE;
	int32 WindowOffset = 0;
	bool bHasBroadcastPrompt = false;

#if !UE_BUILD_SHIPPING
	int32 DebugRefreshCount = 0;
	int32 DebugPromptBroadcastCount = 0;
	int32 LastDebugWheelDirection = 0;
#endif
};
