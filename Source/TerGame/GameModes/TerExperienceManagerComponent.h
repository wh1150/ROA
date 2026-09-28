// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Components/GameStateComponent.h"
#include "LoadingProcessInterface.h"

#include "TerExperienceManagerComponent.generated.h"



namespace UE::GameFeatures { struct FResult; }

class UTerExperienceDefinition;

DECLARE_MULTICAST_DELEGATE_OneParam(FOnTerExperienceLoaded, const UTerExperienceDefinition* /*Experience*/);

enum class ETerExperienceLoadState
{
	Unloaded,
	Loading,
	LoadingGameFeatures,
	LoadingChaosTestingDelay,
	ExecutingActions,
	WaitingForAsyncActions,
	Loaded,
	Deactivating
};

UCLASS(MinimalAPI)
class UTerExperienceManagerComponent final : public UGameStateComponent, public ILoadingProcessInterface
{
	GENERATED_BODY()

public:

	TERGAME_API UTerExperienceManagerComponent(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	//~UActorComponent interface
	TERGAME_API virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	//~End of UActorComponent interface

	//~ILoadingProcessInterface interface
	TERGAME_API virtual bool ShouldShowLoadingScreen(FString& OutReason) const override;
	//~End of ILoadingProcessInterface

	// Tries to set the current experience, either a UI or gameplay one
	TERGAME_API void SetCurrentExperience(FPrimaryAssetId ExperienceId);

	// Ensures the delegate is called once the experience has been loaded,
	// before others are called.
	// However, if the experience has already loaded, calls the delegate immediately.
	TERGAME_API void CallOrRegister_OnExperienceLoaded_HighPriority(FOnTerExperienceLoaded::FDelegate&& Delegate);

	// Ensures the delegate is called once the experience has been loaded
	// If the experience has already loaded, calls the delegate immediately
	TERGAME_API void CallOrRegister_OnExperienceLoaded(FOnTerExperienceLoaded::FDelegate&& Delegate);

	// Ensures the delegate is called once the experience has been loaded
	// If the experience has already loaded, calls the delegate immediately
	TERGAME_API void CallOrRegister_OnExperienceLoaded_LowPriority(FOnTerExperienceLoaded::FDelegate&& Delegate);

	// This returns the current experience if it is fully loaded, asserting otherwise
	// (i.e., if you called it too soon)
	TERGAME_API const UTerExperienceDefinition* GetCurrentExperienceChecked() const;

	// Returns true if the experience is fully loaded
	TERGAME_API bool IsExperienceLoaded() const;

private:
	UFUNCTION()
	void OnRep_CurrentExperience();

	void StartExperienceLoad();
	void OnExperienceLoadComplete();
	void OnGameFeaturePluginLoadComplete(const UE::GameFeatures::FResult& Result);
	void OnExperienceFullLoadCompleted();
	void OnExperienceActionsCompleted();

	void OnActionDeactivationCompleted();
	void OnAllActionsDeactivated();

private:
	UPROPERTY(ReplicatedUsing=OnRep_CurrentExperience)
	TObjectPtr<const UTerExperienceDefinition> CurrentExperience;

	ETerExperienceLoadState LoadState = ETerExperienceLoadState::Unloaded;

	int32 NumGameFeaturePluginsLoading = 0;
	TArray<FString> GameFeaturePluginURLs;

	int32 NumObservedPausers = 0;
	int32 NumExpectedPausers = 0;
	TSharedPtr<class FTerExperienceActionActivationBarrier> ActionActivationBarrier;

	/**
	 * Delegate called when the experience has finished loading just before others
	 * (e.g., subsystems that set up for regular gameplay)
	 */
	FOnTerExperienceLoaded OnExperienceLoaded_HighPriority;

	/** Delegate called when the experience has finished loading */
	FOnTerExperienceLoaded OnExperienceLoaded;

	/** Delegate called when the experience has finished loading */
	FOnTerExperienceLoaded OnExperienceLoaded_LowPriority;
};

