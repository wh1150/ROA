#pragma once

#include "CoreMinimal.h"
#include "GameFeatureAction.h"
#include "TerExperienceActionAsync.generated.h"

/**
 * Idempotent activation barrier used by the experience manager.
 * Tokens may complete synchronously while actions are still being dispatched.
 */
class TERGAME_API FTerExperienceActionActivationBarrier
	: public TSharedFromThis<FTerExperienceActionActivationBarrier>
{
public:
	explicit FTerExperienceActionActivationBarrier(FSimpleDelegate InOnComplete);

	FSimpleDelegate AddPendingAction();
	void Seal();
	int32 GetPendingActionCount() const { return PendingActionCount; }
	bool IsComplete() const { return bCompleted; }

private:
	struct FCompletionToken
	{
		explicit FCompletionToken(TWeakPtr<FTerExperienceActionActivationBarrier> InBarrier)
			: Barrier(MoveTemp(InBarrier))
		{
		}

		void Complete();

		TWeakPtr<FTerExperienceActionActivationBarrier> Barrier;
		bool bCompleted = false;
	};

	void NotifyActionCompleted();
	void TryComplete();

	FSimpleDelegate OnComplete;
	int32 PendingActionCount = 0;
	bool bSealed = false;
	bool bCompleted = false;
};

/** Game Feature Action that may delay experience readiness until it calls OnComplete. */
UCLASS(Abstract, EditInlineNew)
class TERGAME_API UTerExperienceActionAsync : public UGameFeatureAction
{
	GENERATED_BODY()

public:
	virtual void OnGameFeatureActivatingAsync(
		FGameFeatureActivatingContext& Context,
		FSimpleDelegate OnComplete);

protected:
	/** Terminal failure for the matching Experience, rather than an uncompleted success token. */
	static void FailActivation(const struct FGameFeatureStateChangeContext& Context, const FString& Error);
	static void FailActivation(UWorld* World, const FString& Error);
};
