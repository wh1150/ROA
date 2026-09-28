#include "GameModes/TerExperienceActionAsync.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerExperienceActionAsync)

FTerExperienceActionActivationBarrier::FTerExperienceActionActivationBarrier(
	FSimpleDelegate InOnComplete)
	: OnComplete(MoveTemp(InOnComplete))
{
}

FSimpleDelegate FTerExperienceActionActivationBarrier::AddPendingAction()
{
	check(IsInGameThread());
	check(!bSealed);
	++PendingActionCount;

	const TSharedRef<FCompletionToken> Token =
		MakeShared<FCompletionToken>(AsShared());
	return FSimpleDelegate::CreateLambda([Token]()
	{
		Token->Complete();
	});
}

void FTerExperienceActionActivationBarrier::Seal()
{
	check(IsInGameThread());
	if (!bSealed)
	{
		bSealed = true;
		TryComplete();
	}
}

void FTerExperienceActionActivationBarrier::FCompletionToken::Complete()
{
	check(IsInGameThread());
	if (bCompleted)
	{
		return;
	}
	bCompleted = true;
	if (const TSharedPtr<FTerExperienceActionActivationBarrier> PinnedBarrier = Barrier.Pin())
	{
		PinnedBarrier->NotifyActionCompleted();
	}
}

void FTerExperienceActionActivationBarrier::NotifyActionCompleted()
{
	check(IsInGameThread());
	check(PendingActionCount > 0);
	--PendingActionCount;
	TryComplete();
}

void FTerExperienceActionActivationBarrier::TryComplete()
{
	if (!bCompleted && bSealed && PendingActionCount == 0)
	{
		const TSharedRef<FTerExperienceActionActivationBarrier> KeepAlive = AsShared();
		bCompleted = true;
		FSimpleDelegate Completion = MoveTemp(OnComplete);
		Completion.ExecuteIfBound();
	}
}

void UTerExperienceActionAsync::OnGameFeatureActivatingAsync(
	FGameFeatureActivatingContext& Context,
	FSimpleDelegate OnComplete)
{
	OnGameFeatureActivating(Context);
	OnComplete.ExecuteIfBound();
}
