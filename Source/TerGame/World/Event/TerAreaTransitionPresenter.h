#pragma once

#include "GameFramework/Actor.h"
#include "TerAreaTransitionPresenter.generated.h"

DECLARE_MULTICAST_DELEGATE_TwoParams(FTerAreaTransitionPhaseReported, FGuid, FGuid);

/** Visuals belong to BP. Always neutralize MPC/overlays/screen effects in EndPlay, including external destruction. */
UCLASS(Abstract, Blueprintable)
class TERGAME_API ATerAreaTransitionPresenter : public AActor
{
	GENERATED_BODY()

public:
	ATerAreaTransitionPresenter();

	/** Moves the existing presentation before the pawn. Active effects isolate the new location synchronously.
	 * Also used with the inverse offset when movement fails or the transition rolls back. */
	virtual void ApplySpatialOffset(const FVector& Offset);

	UFUNCTION(BlueprintNativeEvent, Category="Ter|Area Transition")
	void StartCover(FGuid RequestId, FGuid PhaseId);
	virtual void StartCover_Implementation(FGuid RequestId, FGuid PhaseId);

	UFUNCTION(BlueprintNativeEvent, Category="Ter|Area Transition")
	void StartReveal(FGuid RequestId, FGuid PhaseId);
	virtual void StartReveal_Implementation(FGuid RequestId, FGuid PhaseId);

	UFUNCTION(BlueprintNativeEvent, Category="Ter|Area Transition")
	void Abort(FGuid RequestId);
	virtual void Abort_Implementation(FGuid RequestId);

	/** Return the IDs received by that invocation, never IDs read from a newer phase. */
	UFUNCTION(BlueprintCallable, Category="Ter|Area Transition")
	void ReportPhaseComplete(FGuid RequestId, FGuid PhaseId);

	FTerAreaTransitionPhaseReported OnPhaseReported;
};
