#pragma once

#include "UI/TerUIUserWidget.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "UI/Foundation/TerUITextRevealExtension.h"
#include "TerLowHealthWidget.generated.h"

class UImage;
class UCurveFloat;
class UMaterialInstanceDynamic;
class URetainerBox;
class UTerCameraModifier_LowHealth;
class APlayerCameraManager;
class UTerPlayerHealthViewModel;
struct FTerPlayerUIHealthMessage;

// --- Experience Extension이 수명을 소유하는 저체력 연출. 위젯 계층·외형은 BP에만 둔다.
UCLASS(Blueprintable)
class TERGAME_API UTerLowHealthWidget : public UTerUIUserWidget
{
	GENERATED_BODY()

public:
	UTerLowHealthWidget(const FObjectInitializer& ObjectInitializer);

	// --- MVVM HPPercent 바인딩 대상. BP에 배치한 HealthRadialImage의 Percent만 갱신한다.
	UFUNCTION(BlueprintCallable, Category="Low Health|Health")
	void SetHealthGaugePercent(float Percent);

	// --- 이 HP 비율 이하에서 경고가 시작된다(0~1). 체력이 낮을수록 최대 강도에 가까워진다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Low Health|Health", meta=(ClampMin="0.01", ClampMax="1"))
	float WarningThreshold = 0.3f;

	// --- 이 HP 비율 이하에서 월드만 탈색한다(0~1). HUD·메뉴의 색은 바꾸지 않는다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Low Health|Health", meta=(ClampMin="0.01", ClampMax="1"))
	float DesaturationThreshold = 0.15f;

	// --- 가장 심한 저체력에서 경고 위젯의 최대 불투명도(0~1).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Low Health|Intensity", meta=(ClampMin="0", ClampMax="1"))
	float MaximumWarningOpacity = 0.85f;

	// --- 가장 심한 저체력에서 월드 채도를 낮추는 양. 0=원색, 1=완전 흑백.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Low Health|Intensity", meta=(ClampMin="0", ClampMax="1"))
	float MaximumDesaturation = 0.8f;

	// --- 피해·회복 후 현재 강도에서 새 목표에 도착하는 시간(게임 초).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Low Health|Animation", meta=(ClampMin="0", Units="s"))
	float BlendDuration = 0.35f;

	// --- X=정규화 시간, Y=목표 강도 도착률. 미지정이면 선형이며 전환 도중 재요청도 현재값에서 잇는다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Low Health|Animation")
	TObjectPtr<UCurveFloat> BlendCurve;

	// --- 경고가 새로 활성화될 때 공통 복호화를 한 번 재생한다. 원문·글꼴·색상은 BP를 따른다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Low Health|Text")
	FTerUITextRevealSettings TextReveal;

	// --- 텍스트별 복호화 시작 간격(게임 초). 같은 경고 중 추가 피해로 재시작하지 않는다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Low Health|Text", meta=(ClampMin="0", Units="s"))
	float TextRevealInterval = 0.04f;

	// --- 요소별 등장 순서를 매 경고 진입마다 섞고, 이 시간 안에 시작점을 분산한다(게임 초).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Low Health|Appearance", meta=(ClampMin="0", Units="s"))
	float AppearMaxDelay = 0.35f;

	// --- 각 요소가 등장하며 공용 블링크를 재생하는 시간(게임 초). 0이면 점멸 없이 등장한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Low Health|Appearance", meta=(ClampMin="0", Units="s"))
	float AppearBlinkDuration = 0.18f;

	// --- 등장 블링크의 주기(게임 초). 작을수록 빠르게 깜빡인다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Low Health|Appearance", meta=(ClampMin="0.01", Units="s"))
	float AppearBlinkInterval = 0.06f;

	// --- 전체 비네팅 앰비언트의 페이드 인 시간(게임 초). 등장 점멸과 무작위 지연은 적용하지 않는다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Low Health|Appearance", meta=(ClampMin="0", Units="s"))
	float AmbientFadeInDuration = 0.35f;

	// --- 회복 시 각 인디케이터가 역순으로 점멸하며 사라지는 시간(게임 초). 앰비언트에는 적용하지 않는다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Low Health|Dismissal", meta=(ClampMin="0", Units="s"))
	float DismissBlinkDuration = 0.25f;

	// --- 소멸 기간 안에 반복할 블링크 횟수. 공용 UI 블링크를 사용하며 마지막은 꺼진 상태로 유지한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Low Health|Dismissal", meta=(ClampMin="1"))
	int32 DismissBlinkCount = 3;

	// --- 첫 요소와 마지막 요소의 소멸 블링크 시작 시각 차이(게임 초). 등장 지연과 독립적이다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Low Health|Dismissal", meta=(ClampMin="0", Units="s"))
	float DismissStaggerDuration = 0.35f;

	// --- 회복 시 앰비언트의 페이드 아웃 시간(게임 초). 점멸하지 않는다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Low Health|Dismissal", meta=(ClampMin="0", Units="s"))
	float AmbientFadeOutDuration = 0.35f;

	// --- 회복 시 앰비언트가 바뀔 색상. 재생 쉴드 생성 색상을 기본으로 사용하며 알파는 원본을 유지한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Low Health|Dismissal")
	FLinearColor AmbientRecoveryColor = FLinearColor(0.04f, 0.35f, 1.0f, 1.0f);

	// --- 앰비언트의 회복 색상 전환 시간(게임 초). 색상 전환과 모든 소멸 블링크 완료 후 페이드한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Low Health|Dismissal", meta=(ClampMin="0", Units="s"))
	float AmbientRecoveryColorDuration = 0.25f;

	// --- X=정규화 시간, Y=색상 전환 진행률. 미지정 시 선형이다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Low Health|Dismissal")
	TObjectPtr<UCurveFloat> AmbientRecoveryColorCurve;

	// --- 느낌표 아이콘의 점멸 알파 범위. BP Image의 기본 불투명도에 곱한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Low Health|Error Blink", meta=(ClampMin="0", ClampMax="1"))
	float ErrorBlinkMinOpacity = 0.3f;

	// --- 느낌표가 가장 밝을 때의 알파 배율. 최솟값보다 작게 지정해도 두 값을 정렬해 사용한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Low Health|Error Blink", meta=(ClampMin="0", ClampMax="1"))
	float ErrorBlinkMaxOpacity = 1.0f;

	// --- 느낌표가 어두워졌다 밝아지는 한 주기(게임 초). 월드 정지 시 점멸도 멈춘다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Low Health|Error Blink", meta=(ClampMin="0.01", Units="s"))
	float ErrorBlinkPeriod = 0.8f;

	// --- 카메라 좌우 회전에 따라 가로 눈금만 상하로 흐른다. 디테일·화살표·텍스트는 고정한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Low Health|Indicator Dial")
	bool bIndicatorDialEnabled = true;

	// --- 카메라 회전 1도당 이동할 눈금 간격 수. 양수면 우회전 시 왼쪽은 위로, 오른쪽은 아래로 흐른다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Low Health|Indicator Dial", meta=(ClampMin="0"))
	float IndicatorDialSensitivity = 0.02f;

	// --- 최초 표시에서 벗어날 수 있는 최대 눈금 간격 수. 4이면 위아래 최대 4칸까지 흐른다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Low Health|Indicator Dial", meta=(ClampMin="0"))
	float IndicatorDialMaxTravel = 4.0f;

	// --- 목표 눈금 위치를 따라가는 지수 보간 속도(1/초). 작을수록 천천히 움직인다. 정지 후 위치를 유지한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Low Health|Indicator Dial", meta=(ClampMin="0.01"))
	float IndicatorDialSpeed = 1.5f;

	// --- 엘리 아이콘 영역에 재생할 공용 코너스캔 설정. 아이콘 영역의 배치·크기는 BP가 정한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Low Health|Elly Corner Scan")
	FTerUICornerScanSettings EllyCornerScan;

	// --- 공용 코너스캔 색상·불투명도.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Low Health|Elly Corner Scan")
	FLinearColor EllyCornerColor = FLinearColor(1.0f, 0.015f, 0.035f, 1.0f);

	// --- 공용 코너스캔 선 두께(화면 픽셀).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Low Health|Elly Corner Scan", meta=(ClampMin="0"))
	float EllyCornerThickness = 1.0f;

	// --- Warning 아이콘 앞 리드라인의 수평 구간 길이(화면 px). BP 아이콘 위치를 따라간다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Low Health|Elly Leader", meta=(ClampMin="0"))
	float EllyLeaderElbowLength = 16.0f;

	// --- Warning 아이콘 왼쪽 세로 끝선의 길이(화면 px).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Low Health|Elly Leader", meta=(ClampMin="0"))
	float EllyLeaderCapLength = 10.0f;

	// --- 리드라인 두께(화면 px). 0이면 선을 숨긴다. 색상은 Elly Corner Color를 공유한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Low Health|Elly Leader", meta=(ClampMin="0"))
	float EllyLeaderThickness = 1.0f;

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry,
		const FSlateRect& CullingRect, FSlateWindowElementList& DrawElements, int32 LayerId,
		const FWidgetStyle& Style, bool bParentEnabled) const override;

	// --- BP에 MI를 지정한다. 움직이는 눈금·해칭의 시간만 갱신하며 비네팅·배치는 BP가 소유한다.
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UUserWidget> TopDangerBand;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UUserWidget> BottomDangerBand;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UImage> LeftTelemetryImage;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UImage> RightTelemetryImage;
	UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UWidget> EllyIconFrame;
	UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UImage> EllyWarningIcon;
	UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UImage> HealthRadialImage;

private:
	friend class FTerLowHealthPresentationTest;

	// --- 체력 메시지/소유 Pawn 수명과 초기 스냅샷.
	void HandleHealth(FGameplayTag Channel, const FTerPlayerUIHealthMessage& Message);
	UFUNCTION()
	void HandlePawnChanged(APawn* OldPawn, APawn* NewPawn);
	void RequestHealth();
	void SetHealthRatio(float Ratio);
	void ResetEffect();
	void UpdateStrength(float DeltaTime);

	// --- BP 위젯 캐싱 및 공용 연출 구동. 계층·슬롯은 수정하지 않는다.
	void CachePresentation();
	void SetNoiseRendering(bool bEnabled);
	void BeginAppearance();
	void UpdateAppearance();
	// --- true는 숨긴 상태의 재사용 준비·소멸 취소, false는 종료 후 숨김 유지에만 사용한다.
	void ResetPresentation(bool bRestoreOpacity);
	void BeginDismissal();
	void UpdateDismissal(float DeltaTime);
	void SetAmbientColor(const FLinearColor& Color);
	float GetAnimationStartTime(const UWidget* Widget) const;
	void RevealWarningText();
	void UpdateMaterialTimes();
	void UpdateErrorBlink();
	void UpdateIndicatorDial(float DeltaTime);
	void AccumulateIndicatorYaw(float CameraYaw);

	// --- 월드 탈색은 UI 합성과 별도의 카메라 Modifier 수명으로 관리한다.
	void UpdateDesaturation();
	void ReleaseCameraEffect();

	// --- 생성/재사용 때 캐시하고 Destruct에서 해제한다. 시간 구동 MID만 목록에 포함한다.
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> AnimatedMaterials;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> NoiseMaterial;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> LeftDialMaterial;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> RightDialMaterial;
	UPROPERTY(Transient) TObjectPtr<URetainerBox> NoiseRetainer;
	UPROPERTY(Transient) TObjectPtr<UTerPlayerHealthViewModel> HealthViewModel;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> HealthRadialMaterial;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> AmbientMaterial;
	FLinearColor AmbientWarningColor = FLinearColor::White;
	FLinearColor AmbientShownColor = FLinearColor::White;
	FLinearColor AmbientDismissStartColor = FLinearColor::White;
	UPROPERTY(Transient) TArray<TObjectPtr<UWidget>> ErrorIcons;
	TArray<float> ErrorIconOpacities;
	TArray<float> ErrorBlinkStartTimes;
	TArray<float> MaterialStartTimes;
	float EllyAnimationStartTime = 0.0f;
	float DialAnimationStartTime = 0.0f;

	// --- BP 루트의 묶음별 등장·소멸 상태. 완료 시 갱신을 멈추고 기본 opacity는 다음 진입까지 보존한다.
	struct FPresentationState
	{
		TWeakObjectPtr<UWidget> Widget;
		float BaseOpacity = 1.0f;
		float AppearDelay = 0.0f;
		bool bComplete = true;
		bool bAmbient = false;
		float DismissDelay = 0.0f;
		float DismissOpacity = 1.0f;
	};
	TArray<FPresentationState> PresentationStates;
	bool bAppearancePlaying = false;

	FGameplayMessageListenerHandle HealthListener;
	TWeakObjectPtr<APlayerCameraManager> EffectCamera;
	TWeakObjectPtr<UTerCameraModifier_LowHealth> CameraEffect;

	// --- X=경고 불투명도, Y=월드 탈색량. 재요청은 현재 강도를 시작점으로 사용한다.
	FVector2D CurrentStrength = FVector2D::ZeroVector;
	FVector2D StartStrength = FVector2D::ZeroVector;
	FVector2D TargetStrength = FVector2D::ZeroVector;
	float BlendElapsed = 0.0f;
	float EffectTime = 0.0f;
	bool bWarningActive = false;
	bool bDismissing = false;
	float DismissElapsed = 0.0f;

	// --- 카메라 yaw 변화로 누적한 눈금 간격. 정지 후 유지, Reset 때 기준과 함께 초기화한다.
	bool bHasCameraYaw = false;
	float LastCameraYaw = 0.0f;
	float DialOffset = 0.0f;
	float DialTargetOffset = 0.0f;
	TWeakObjectPtr<APlayerCameraManager> DialCamera;

	// --- 공용 그리기 함수의 작업 버퍼. Paint 사이에 배열 용량을 재사용한다.
	mutable TArray<FVector2D> CornerPoints;
	mutable TArray<FVector2D> LeaderPoints;
};
