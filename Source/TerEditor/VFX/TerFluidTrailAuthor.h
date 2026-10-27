#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TerFluidTrailAuthor.generated.h"

class UTerFluidTrailPath;
class USplineComponent;
class USkeletalMeshComponent;
class UAnimSequence;

/** Editor-only curve authoring; this actor is never required in a packaged level. */
UCLASS()
class TEREDITOR_API ATerFluidTrailAuthor : public AActor
{
	GENERATED_BODY()
public:
	ATerFluidTrailAuthor();
	virtual bool IsEditorOnly() const override { return true; }
	virtual bool ShouldTickIfViewportsOnly() const override { return true; }
	virtual void Tick(float DeltaSeconds) override;
	virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
	UPROPERTY(EditAnywhere, Category="Trail Author") TObjectPtr<UTerFluidTrailPath> Path;
	UPROPERTY(EditAnywhere, Category="Trail Author", meta=(ClampMin="2", ClampMax="13")) int32 SampleCount = 9;
	UPROPERTY(EditAnywhere, Category="Trail Author", meta=(ClampMin="1", Units="cm")) float StartRadius = 130;
	UPROPERTY(EditAnywhere, Category="Trail Author", meta=(ClampMin="1", Units="cm")) float EndRadius = 65;
	/** Montage time. Scrub this value to compare the hand against the saved path. */
	UPROPERTY(EditAnywhere, Category="Preview", meta=(ClampMin="0")) float PreviewTime = 0;
	UPROPERTY(EditAnywhere, Category="Preview") bool bPlayPreview = false;
	/** Preview holding and progressive recovery after the authored window. */
	UPROPERTY(EditAnywhere, Category="Preview") bool bPreviewRecovery = true;
	UPROPERTY(VisibleAnywhere, Category="Preview") TObjectPtr<USplineComponent> Spline;
	UPROPERTY(VisibleAnywhere, Category="Preview") TObjectPtr<USkeletalMeshComponent> Mesh;
	UPROPERTY(VisibleAnywhere, Category="Trail Author") FString Status;

	UFUNCTION(CallInEditor, BlueprintCallable, Category="Trail Author") bool BakeFromAnimation();
	UFUNCTION(CallInEditor, BlueprintCallable, Category="Trail Author") void LoadPath();
	/** Commits moved spline points and point-scale X (radius multiplier) to the path. */
	UFUNCTION(CallInEditor, BlueprintCallable, Category="Trail Author") bool StoreSplineEdits();
	UFUNCTION(CallInEditor, BlueprintCallable, Category="Trail Author") bool ApplyToMontage();
private:
	bool SampleSocket(float Time, FVector& Position, FTransform* Root = nullptr) const;
	UAnimSequence* SequenceAt(float Time, float& SequenceTime) const;
	void UpdatePose();
	void DrawPreview() const;
	FTransform PreviewRoot = FTransform::Identity;
};
