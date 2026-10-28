#pragma once

#include "Interaction/Action/TerInteractionAction.h"
#include "TerInteractionAction_Rest.generated.h"

UENUM(BlueprintType)
enum class ETerRestSeatMode : uint8
{
	FaceCenter,
	Chair
};

/** Rest-point configuration. The PlayerState ASC owns each runtime rest session. */
UCLASS(Blueprintable, EditInlineNew)
class TERGAME_API UTerInteractionAction_Rest : public UTerInteractionAction
{
	GENERATED_BODY()

public:
	UTerInteractionAction_Rest();

	virtual bool CanExecute_Implementation(const ATerCharacter* Interactor, const AActor* Target) const override;
	virtual void Execute_Implementation(ATerCharacter* Interactor, AActor* Target) override;

	/** Starts covered/seated and waits for exit input. Callers may hold input until their fade completes. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Ter|Rest")
	bool StartSeated(ATerCharacter* Interactor, AActor* Target, bool bPerformRestProcessing = false, bool bDeferExitInput = false);

	/** Resolves the first available rest action through the rest point's public interaction API. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Ter|Rest")
	static bool StartSeatedAtRestPoint(ATerCharacter* Interactor, AActor* Target, bool bPerformRestProcessing = false, bool bDeferExitInput = false);
	static UTerInteractionAction_Rest* FindRestAction(ATerCharacter* Interactor, AActor* Target, bool bRequireExecutable = true);

	FTransform GetSeatTransform(const ATerCharacter* Interactor, const AActor* Target) const;
	UAnimMontage* GetSeatedLoopMontage() const { return SeatedLoopMontage; }
	UAnimMontage* GetStandMontage() const { return StandMontage; }
	float GetCoverTimeout() const { return CoverTimeout; }
	float GetRevealTimeout() const { return RevealTimeout; }
	float GetCoveredHoldDuration() const { return CoveredHoldDuration; }

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="RestAction|Seat")
	ETerRestSeatMode SeatMode = ETerRestSeatMode::FaceCenter;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="RestAction|Seat", meta=(ClampMin="1.0", EditCondition="SeatMode == ETerRestSeatMode::FaceCenter"))
	float CenterSeatRadius = 120.0f;

	/** Added to the character capsule half-height above the rest-point origin. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="RestAction|Seat", meta=(EditCondition="SeatMode == ETerRestSeatMode::FaceCenter"))
	float CenterSeatHeightOffset = 0.0f;

	/** Local capsule-origin transform, not the mesh's seated pelvis position. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="RestAction|Seat", meta=(MakeEditWidget, EditCondition="SeatMode == ETerRestSeatMode::Chair"))
	FTransform ChairTransform = FTransform(FRotator::ZeroRotator, FVector(120.0, 0.0, 88.0));

	/** Existing Action.Montage is the sit-down montage. All rest montages are resident hard references. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="RestAction|Animation")
	TObjectPtr<UAnimMontage> SeatedLoopMontage;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="RestAction|Animation")
	TObjectPtr<UAnimMontage> StandMontage;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="RestAction|Fog", meta=(ClampMin="0.01"))
	float CoverTimeout = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="RestAction|Fog", meta=(ClampMin="0.01"))
	float RevealTimeout = 1.0f;

	/** Minimum covered hold after seating and rest processing, before revealing the seated player. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="RestAction|Fog", meta=(ClampMin="0.0", Units="s"))
	float CoveredHoldDuration = 0.5f;
};
