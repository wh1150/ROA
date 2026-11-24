#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "TerWalkerSquadConfig.generated.h"

class UTerARFirePolicy;

// Walker 스쿼드 시스템에서 사용하는 데이터를 지정하는 데이터 에셋. 프로젝트 세팅에서 등록하여 사용함.
UCLASS()
class TERENEMY_API UTerWalkerSquadConfig : public UDataAsset
{
	GENERATED_BODY()

public:
	// Key는 최소 스쿼드 인원, Value는 최대 공격권 수.
	UPROPERTY(EditAnywhere, Category="Melee Squad Attack Token")
	TMap<int32, int32> MaxAttackTokenBySquadSize = {{1, 1}, {5, 2}, {7, 3}, {10, 4}};
	
	// AR 스쿼드 정책
	UPROPERTY(EditAnywhere, Instanced, Category="AR Squad")
	TObjectPtr<UTerARFirePolicy> ARFirePolicy;
	
	UPROPERTY(EditAnywhere, Category="AR Squad | A: Precision Token")
	TMap<int32, int32> MaxPerfectAttackTokenBySquadSize = {{1, 1}, {5, 2}, {7, 3}, {10, 4}};
	
	// A안에서 필중사격 아닌 사격에서의 min / max 명중률
	UPROPERTY(EditAnywhere, Category="AR Squad | A: Precision Token", meta = (ClampMin = "0.0"))
	float MinNotPerfectShotAccuracy = 0.2f;

	UPROPERTY(EditAnywhere, Category="AR Squad | A: Precision Token", meta = (ClampMin = "0.0"))
	float MaxNotPerfectShotAccuracy = 0.4f;

	// A안에서 필중사격 아닌 사격의 명중률이 이 값 이상이면 집중 사격, 미만이면 일반 사격
	UPROPERTY(EditAnywhere, Category="AR Squad | A: Precision Token", meta = (ClampMin = "0.0"))
	float FocusedAccuracyThreshold = 0.3f;

	UPROPERTY(EditAnywhere, Category="AR Squad | B: Perfect Rotation", meta = (ClampMin = "0.0"))
	float MinRotationDelay = 1.f;
	
	UPROPERTY(EditAnywhere, Category="AR Squad | B: Perfect Rotation", meta = (ClampMin = "0.0"))
	float MaxRotationDelay = 3.f;
	
	UPROPERTY(EditAnywhere, Category="AR Squad | B: Perfect Rotation", meta = (ClampMin = "0.0"))
	float AttackTimeLimit = 5.f;

	// 명중 횟수를 맞추는 구간 길이
	UPROPERTY(EditAnywhere, Category="AR Squad | C: Hit Budget", meta = (ClampMin = "1.0", Units = "s"))
	float HitWindowDuration = 30.f;

	// 1인 스쿼드의 구간당 최소 / 최대 명중 수 (탄 단위)
	UPROPERTY(EditAnywhere, Category="AR Squad | C: Hit Budget", meta = (ClampMin = "0"))
	int32 MinHitCountBase = 6;

	UPROPERTY(EditAnywhere, Category="AR Squad | C: Hit Budget", meta = (ClampMin = "0"))
	int32 MaxHitCountBase = 10;

	// 인원 n일 때 최소/최대 명중 수 = 기본값 × (1 + 계수 × ln n)
	UPROPERTY(EditAnywhere, Category="AR Squad | C: Hit Budget", meta = (ClampMin = "0.0"))
	float HitCountLogScale = 0.5f;

	// 명중률을 정할 때 미리 보는 시간. 공격 시작부터 실제 사격까지 걸리는 시간 정도로 둔다.
	UPROPERTY(EditAnywhere, Category="AR Squad | C: Hit Budget", meta = (ClampMin = "0.1", Units = "s"))
	float HitLookaheadTime = 6.f;

	// 정책이 부여하는 명중률의 하한 / 상한
	UPROPERTY(EditAnywhere, Category="AR Squad | C: Hit Budget", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MinHitAccuracy = 0.05f;

	UPROPERTY(EditAnywhere, Category="AR Squad | C: Hit Budget", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MaxHitAccuracy = 1.f;

	// 개체별 명중률 편차(정규분포 표준편차). 이번 구간 평균 명중률에 대한 비율
	UPROPERTY(EditAnywhere, Category="AR Squad | C: Hit Budget", meta = (ClampMin = "0.0"))
	float HitAccuracyDeviationRatio = 0.4f;

	// 명중률이 이번 구간 평균 명중률의 이 배수 이상이면 집중 사격
	UPROPERTY(EditAnywhere, Category="AR Squad | C: Hit Budget", meta = (ClampMin = "1.0"))
	float FocusedAccuracyRatio = 1.25f;

	// 명중률이 이번 구간 평균 명중률의 이 배수 이상이면 명중률 1의 필중 사격
	UPROPERTY(EditAnywhere, Category="AR Squad | C: Hit Budget", meta = (ClampMin = "1.0"))
	float PerfectAccuracyRatio = 1.6f;

	// 사격 기록이 없을 때 쓰는 1명당 사격 속도 (발/초)
	UPROPERTY(EditAnywhere, Category="AR Squad | C: Hit Budget", meta = (ClampMin = "0.01"))
	float DefaultShotRatePerMember = 0.43f;

	// 구간 끝 이 시간 동안 최소 명중 수에 못 미치면 남은 탄에 나눠 강제 명중
	UPROPERTY(EditAnywhere, Category="AR Squad | C: Hit Budget", meta = (ClampMin = "0.0", Units = "s"))
	float HitCatchUpTime = 5.f;
};