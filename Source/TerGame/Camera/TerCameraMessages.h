#pragma once

#include "Camera/TerCameraPriority.h"
#include "GameplayTagContainer.h"
#include "TerCameraMessages.generated.h"

class AActor;
class UTerCameraMode;
class APlayerController;
class UMaterialInterface;
class UCurveFloat;

/** Adds or updates the single external request identified by Requester + ModeClass. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerCameraPushRequestMessage
{
	GENERATED_BODY()

	/** Owner of the camera component that should receive this local presentation request. */
	UPROPERTY(BlueprintReadWrite, Category="Ter|Camera")
	TObjectPtr<AActor> CameraOwner = nullptr;

	/** Actual producer instance whose lifetime owns the request (for example, a GA or volume). */
	UPROPERTY(BlueprintReadWrite, Category="Ter|Camera")
	TObjectPtr<UObject> Requester = nullptr;

	UPROPERTY(BlueprintReadWrite, Category="Ter|Camera")
	TSubclassOf<UTerCameraMode> ModeClass;

	UPROPERTY(BlueprintReadWrite, Category="Ter|Camera", meta=(Categories="Ter.Camera.Profile"))
	FGameplayTag ProfileTag;

	UPROPERTY(BlueprintReadWrite, Category="Ter|Camera")
	ETerCameraRequestPriority Priority = ETerCameraRequestPriority::Exploration;

	/** Reserved for target-aware modes such as Focus. */
	UPROPERTY(BlueprintReadWrite, Category="Ter|Camera")
	TObjectPtr<AActor> TargetActor = nullptr;

	/** Reserved for anchored modes such as fixed cameras. Focus reads GetActorEyesViewPoint (Pawn: eye height + control rotation). */
	UPROPERTY(BlueprintReadWrite, Category="Ter|Camera")
	TObjectPtr<AActor> AnchorActor = nullptr;
};

/** Removes the external request identified by Requester + ModeClass. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerCameraRemoveRequestMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category="Ter|Camera")
	TObjectPtr<AActor> CameraOwner = nullptr;

	UPROPERTY(BlueprintReadWrite, Category="Ter|Camera")
	TObjectPtr<UObject> Requester = nullptr;

	UPROPERTY(BlueprintReadWrite, Category="Ter|Camera")
	TSubclassOf<UTerCameraMode> ModeClass;
};

/** Changes only the profile of the external request identified by Requester + ModeClass. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerCameraSetRequestProfileMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category="Ter|Camera")
	TObjectPtr<AActor> CameraOwner = nullptr;

	UPROPERTY(BlueprintReadWrite, Category="Ter|Camera")
	TObjectPtr<UObject> Requester = nullptr;

	UPROPERTY(BlueprintReadWrite, Category="Ter|Camera")
	TSubclassOf<UTerCameraMode> ModeClass;

	UPROPERTY(BlueprintReadWrite, Category="Ter|Camera", meta=(Categories="Ter.Camera.Profile"))
	FGameplayTag ProfileTag;
};

/** Plays one named, data-driven camera effect from the actor that triggered it. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerCameraPlayEffectMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category="Ter|Camera")
	TObjectPtr<AActor> Instigator = nullptr;

	UPROPERTY(BlueprintReadWrite, Category="Ter|Camera", meta=(Categories="Ter.Camera.Effect"))
	FGameplayTag EffectTag;

	/** Real-time duration of the successful dodge overlay, including its curve-driven fade-out. */
	UPROPERTY(BlueprintReadWrite, Category="Ter|Camera", meta=(ClampMin="0.0", Units="s"))
	float PostProcessDuration = 0.0f;
};

/** Stops one playing camera effect. Offset effects fade out over their StopBlendTime; other kinds stop at once. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerCameraStopEffectMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category="Ter|Camera")
	TObjectPtr<AActor> Instigator = nullptr;

	UPROPERTY(BlueprintReadWrite, Category="Ter|Camera", meta=(Categories="Ter.Camera.Effect"))
	FGameplayTag EffectTag;
};

// --- 화면 노이즈의 BP 설정. 머티리얼은 Extension 위젯과 함께 선로딩한다.
USTRUCT(BlueprintType)
struct TERGAME_API FTerCameraScreenNoiseSettings
{
	GENERATED_BODY()

	// --- 월드 화면을 샘플링할 Post Process 도메인 MI. 비어 있으면 효과를 생략한다.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Screen Noise")
	TObjectPtr<UMaterialInterface> Material;
	// --- 시작 찢김 강도. 1 초과 값도 허용한다.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Screen Noise", meta=(ClampMin="0", UIMax="2"))
	float StartStrength = 0.9f;
	// --- 종료 찢김 강도. 재생이 끝나면 값과 무관하게 효과를 해제한다.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Screen Noise", meta=(ClampMin="0", UIMax="2"))
	float EndStrength = 0.0f;
	// --- 전체 재생 시간(실제 초). Death Screen의 기존 시계처럼 게임 일시정지 중에도 진행한다.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Screen Noise", meta=(ClampMin="0", Units="s"))
	float Duration = 0.7f;
	// --- X=시간 0~1, Y=시작→종료 진행률. 비어 있으면 선형으로 감소한다.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Screen Noise")
	TObjectPtr<UCurveFloat> Curve;

	float EvaluateStrength(float Age) const;
};

// --- 실제 화면 활성화/종료 요청. Source별 해제로 이전 위젯이 새 효과를 끄지 않게 한다.
USTRUCT(BlueprintType)
struct TERGAME_API FTerCameraScreenNoiseMessage
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadWrite)
	TObjectPtr<APlayerController> PlayerController;
	UPROPERTY(BlueprintReadWrite)
	TObjectPtr<UObject> Source;
	UPROPERTY(BlueprintReadWrite)
	FTerCameraScreenNoiseSettings Settings;
	UPROPERTY(BlueprintReadWrite)
	bool bStop = false;
};
