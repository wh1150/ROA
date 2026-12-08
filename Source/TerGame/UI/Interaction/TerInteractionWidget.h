#pragma once

#include "UI/TerUIUserWidget.h"
#include "MVVMViewModelBase.h"
#include "TerInteractionWidget.generated.h"

class UTerInteractionViewModel;
class UTerInteractionTargetViewModel;
class UDynamicEntryBox;
class UCurveFloat;

// --- BP가 배치한 대상 엔트리를 관리한다. HUD Full Extension에 배치하며 입력을 소비하지 않는다.
UCLASS(Blueprintable)
class TERGAME_API UTerInteractionWidget : public UTerUIUserWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UDynamicEntryBox> TargetEntries;

private:
	void SynchronizeTargets(UObject* Object, UE::FieldNotification::FFieldId Field);
	void UpdatePresentationVisibility(UObject* Object, UE::FieldNotification::FFieldId Field);
	UPROPERTY(Transient)
	TObjectPtr<UTerInteractionViewModel> ViewModel;
};

// --- 코너·리드라인은 계산해서 그리고, 입력 안내의 위젯 구성과 프레임 적용은 BP가 담당한다.
UCLASS(Blueprintable)
class TERGAME_API UTerInteractionTargetWidget : public UTerUIUserWidget
{
	GENERATED_BODY()

public:
	void SetSourceModel(UTerInteractionTargetViewModel* Model);
	bool HasFinishedExit() const { return bExitFinished; }
	AActor* GetTargetActor() const;

	// --- 코너가 동시에 점멸한 뒤 축소한다. 시간 단위는 게임 초다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Interaction|Animation", meta=(ClampMin="0"))
	float AppearBlinkDuration = 0.18f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Interaction|Animation", meta=(ClampMin="1"))
	int32 BlinkCount = 3;
	// --- 블링크 종료 후 대상 크기에 도착하는 시간(초). 0이면 즉시 축소한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Interaction|Animation", meta=(ClampMin="0"))
	float ShrinkDuration = 0.12f;
	// --- 블링크 중 박스 배율. 1.15면 대상 외곽보다 15% 크게 시작하여 1배로 축소한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Interaction|Animation", meta=(ClampMin="1"))
	float StartScale = 1.15f;
	// --- X=축소 진행 0~1, Y=도착률 0~1. None이면 선형이며 종료 시 정확히 1배가 된다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Interaction|Animation")
	TObjectPtr<UCurveFloat> ShrinkCurve;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Interaction|Animation", meta=(ClampMin="0"))
	float LeaderDuration = 0.15f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Interaction|Animation", meta=(ClampMin="0"))
	float ExitBlinkDuration = 0.18f;

	// --- 두께·길이·패딩·간격은 위젯 로컬 단위다. 실제 프롬프트 크기는 BP가 결정한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Interaction|Style", meta=(ClampMin="0"))
	float CornerLength = 12.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Interaction|Style", meta=(ClampMin="0"))
	float CornerThickness = 1.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Interaction|Style", meta=(ClampMin="0"))
	float LeaderThickness = 1.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Interaction|Style")
	FLinearColor Color = FLinearColor(0.35f, 0.85f, 1.0f);
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Interaction|Style")
	FLinearColor SelectedColor = FLinearColor::White;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Interaction|Style", meta=(ClampMin="0.0", ClampMax="1.0", UIMin="0.0", UIMax="1.0"))
	float DisabledPromptOpacity = 0.45f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Interaction|Layout")
	FVector2D BoxPadding = FVector2D(6, 6);
	// --- 대상 외곽에 적용할 최종 박스 배율. 0.8이면 원래 외곽의 80% 크기이며 패딩은 이후 적용한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Interaction|Layout", meta=(ClampMin="0.01"))
	float BoxScale = 0.8f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Interaction|Layout")
	FVector2D PromptOffset = FVector2D(100, -20);
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Interaction|Layout", meta=(ClampMin="0"))
	float ScreenPadding = 24.0f;

protected:
	// --- BP가 구성한 입력 안내. 내부의 두 텍스트는 이 대상의 ViewModel을 직접 바인딩한다.
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UUserWidget> InteractionHint;

	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;
	virtual void NativeDestruct() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry,
		const FSlateRect& Culling, FSlateWindowElementList& Elements, int32 Layer,
		const FWidgetStyle& Style, bool bEnabled) const override;

	// --- BP가 PromptPanel의 Render Translation과 Render Opacity에 적용한다. 레이아웃을 생성하지 않는다.
	UFUNCTION(BlueprintImplementableEvent, Category="Interaction")
	void ApplyPromptFrame(FVector2D Position, float Opacity);

private:
	void HandleModelChanged(UObject* Object, UE::FieldNotification::FFieldId Field);
	bool ProjectBounds(const FGeometry& Geometry, FBox2D& Bounds) const;
	UPROPERTY(Transient)
	TObjectPtr<UTerInteractionTargetViewModel> ViewModel;
	FBox2D LastBounds = FBox2D(ForceInit);
	FVector2D PromptPosition = FVector2D::ZeroVector;
	FVector2D LeaderEnd = FVector2D::ZeroVector;
	float Elapsed = 0.0f;
	float LeaderElapsed = 0.0f;
	float ExitElapsed = -1.0f;
	float CornerAlpha = 0.0f;
	float PromptAlpha = -1.0f;
	float LeaderProgress = 0.0f;
	bool bExitFinished = false;
	mutable TArray<FVector2D> StrokePoints;
};
