#pragma once

#include "CameraRig_Rail.h"
#if WITH_EDITOR
#include "Containers/Ticker.h"
#endif
#include "TerSequenceCameraRail.generated.h"

class ACineCameraActor;

// --- 시퀀스 레일과 대상 구도 -----------------------------
/** 레일은 위치를, 추적 설정은 최종 촬영 방향을 결정한다. 대상은 카메라 요청에서 전달한다. */
UCLASS(Blueprintable)
class TERGAME_API ATerSequenceCameraRail : public ACameraRig_Rail
{
	GENERATED_BODY()

public:
	ATerSequenceCameraRail(const FObjectInitializer& ObjectInitializer);

	// --- 편집·시퀀서 변경을 즉시 프리뷰에 반영 -----------------------------
	UFUNCTION(BlueprintCallable, CallInEditor, Category="Camera Framing")
	void SetCurrentPositionOnRail(float Value);

	UFUNCTION(BlueprintCallable, CallInEditor, Category="Camera Framing")
	void SetInfluence(float Value);

	UFUNCTION(BlueprintCallable, CallInEditor, Category="Camera Framing")
	void SetTargetOffset(FVector Value);

	UFUNCTION(BlueprintCallable, CallInEditor, Category="Camera Framing|Preview")
	void RefreshPreview();

	// --- 레일의 현재 위치와 기본 방향 -----------------------------
	UFUNCTION(BlueprintPure, Category="Camera Framing")
	FTransform GetRailCameraTransform() const;

	UFUNCTION(BlueprintPure, Category="Camera Framing")
	FRotator CalculateFramedRotation(const AActor* Target, FVector CameraLocation,
		FRotator AuthoredRotation, float HorizontalFieldOfView, float AspectRatio) const;

	// --- 시퀀서에서 조절하는 추적 설정 -----------------------------
	UPROPERTY(Interp, EditAnywhere, BlueprintReadWrite, Category="Camera Framing",
		meta=(Units="cm", ToolTip="대상 액터의 로컬 공간에서 더할 추적 기준점 오프셋(cm). 기본값: 0."))
	FVector TargetOffset = FVector::ZeroVector;

	UPROPERTY(Interp, EditAnywhere, BlueprintReadWrite, Category="Camera Framing",
		meta=(ClampMin="0.0", ClampMax="1.0", ToolTip="화면 왼쪽 위 (0,0), 오른쪽 아래 (1,1). 기본값은 왼쪽 1/3, 세로 중앙."))
	FVector2D TargetScreenPosition = FVector2D(1.0 / 3.0, 0.5);

	UPROPERTY(Interp, EditAnywhere, BlueprintReadWrite, Category="Camera Framing",
		meta=(ClampMin="0.0", ClampMax="1.0", ToolTip="0: 시퀀스 원래 회전, 1: 지정한 화면 구도로 완전히 추적. 기본값: 1."))
	float Influence = 1.0f;

#if WITH_EDITORONLY_DATA
	// --- 시퀀서 프리뷰의 추적 대상 -----------------------------
	UPROPERTY(EditAnywhere, Category="Camera Framing|Preview",
		meta=(ToolTip="시퀀서 프리뷰에서만 사용할 현재 레벨의 대상입니다. 로드된 액터만 사용하며 게임에서는 카메라 요청 대상이 우선합니다."))
	TSoftObjectPtr<AActor> PreviewTarget;
#endif

protected:
#if WITH_EDITOR
	virtual void PostRegisterAllComponents() override;
	virtual void PostUnregisterAllComponents() override;
	virtual void BeginDestroy() override;
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

private:
	TWeakObjectPtr<ACineCameraActor> PreviewCamera;
#if WITH_EDITOR
	bool TickEditorPreview(float DeltaSeconds);
	void StopEditorPreview();
	FTSTicker::FDelegateHandle EditorPreviewTicker;
#endif
};
