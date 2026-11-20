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
	UPROPERTY(EditAnywhere, Category="AR Squad | A: Precision Token")
	float MinNotPerfectShotAccuracy = 0.2f;

	UPROPERTY(EditAnywhere, Category="AR Squad | A: Precision Token")
	float MaxNotPerfectShotAccuracy = 0.4f;

	// A안에서 필중사격 아닌 사격의 명중률이 이 값 이상이면 집중 사격, 미만이면 일반 사격
	UPROPERTY(EditAnywhere, Category="AR Squad | A: Precision Token")
	float FocusedAccuracyThreshold = 0.3f;

	UPROPERTY(EditAnywhere, Category="AR Squad | B: Perfect Rotation")
	float MinRotationDelay = 1.f;
	
	UPROPERTY(EditAnywhere, Category="AR Squad | B: Perfect Rotation")
	float MaxRotationDelay = 3.f;
	
	UPROPERTY(EditAnywhere, Category="AR Squad | B: Perfect Rotation")
	float AttackTimeLimit = 5.f;
};