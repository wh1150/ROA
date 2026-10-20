#pragma once

#include "CoreMinimal.h"
#include "TerAnimSpeedMatch.generated.h"

/** 설정 이동속도와 GASP 애니메이션 원본 속도의 차이를 모션 매칭에서 보정하는 값입니다. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerAnimSpeedMatch
{
	GENERATED_BODY()

	FTerAnimSpeedMatch() = default;
	/** InMaxPlayRateMultiplier가 0보다 크면 재생 속도를 그 값 이하로 제한합니다. */
	FTerAnimSpeedMatch(float InSpeedRatio, float InStrideScale, float InMaxPlayRateMultiplier = 0.0f);

	/** 설정 속도 / 애니메이션 원본 속도. 1이면 보정 없음입니다. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Anim Speed Match")
	float SpeedRatio = 1.0f;

	/** Pose History의 Trajectory Speed Multiplier에 넣는 값입니다. 1 / SpeedRatio. 모션 선택을 원본 속도 기준으로 맞춥니다. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Anim Speed Match")
	float QuerySpeedMultiplier = 1.0f;

	/** Motion Matching의 Play Rate Multiplier에 넣는 값입니다. SpeedRatio / StrideScale (재생 속도 상한 적용). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Anim Speed Match")
	float PlayRateMultiplier = 1.0f;

	/** Stride Warping의 Stride Scale에 넣는 값입니다. 재생 속도 상한이 없으면 PlayRateMultiplier x StrideScale = SpeedRatio. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Anim Speed Match")
	float StrideScale = 1.0f;

	/** Stride Warping의 Stride Direction에 넣는 값입니다. 메시 컴포넌트 공간의 이동 방향입니다. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Anim Speed Match")
	FVector StrideDirection = FVector(0.0, 1.0, 0.0);
};

/** 프로필 에디터에서 보정 수치를 확인하기 위한 미리보기 행입니다. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerAnimSpeedMatchPreview
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, Category="Anim Speed Match")
	FString Label;

	UPROPERTY(VisibleAnywhere, Category="Anim Speed Match", meta=(Units="cm/s"))
	float MoveSpeed = 0.0f;

	UPROPERTY(VisibleAnywhere, Category="Anim Speed Match", meta=(Units="cm/s"))
	float AnimSpeed = 0.0f;

	UPROPERTY(VisibleAnywhere, Category="Anim Speed Match", meta=(ShowOnlyInnerProperties))
	FTerAnimSpeedMatch Match;
};
