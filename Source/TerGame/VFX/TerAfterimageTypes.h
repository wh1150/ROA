#pragma once

#include "CoreMinimal.h"
#include "Combat/TerTimeTypes.h"
#include "TerAfterimageTypes.generated.h"

class UMaterialInterface;
class UNiagaraSystem;

UENUM(BlueprintType)
enum class ETerAfterimageType : uint8
{
	Mesh,
	Niagara
};

/** How afterimages look while a request runs. When and how long they run stays with the request. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerAfterimageSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Afterimage")
	ETerAfterimageType Type = ETerAfterimageType::Mesh;

	/** 생성 간격과 시간 기준입니다. 값이 작을수록 잔상이 촘촘해집니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Afterimage|Timing")
	FTerTimeValue SpawnTiming = {0.05f, ETerTimeBasis::World};

	/** 잔상 수명과 페이드·Dissolve·Niagara 소멸에 사용하는 시간입니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Afterimage|Timing")
	FTerTimeValue LifetimeTiming = {0.3f, ETerTimeBasis::World};

	/** 이전 값 확인용입니다. 런타임에서 사용하지 않습니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Afterimage|Legacy", meta=(DisplayName="Time Basis (Legacy)"))
	ETerTimeBasis TimeBasis = ETerTimeBasis::World;

	/** 이전 값 확인용입니다. 런타임에서 사용하지 않습니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Afterimage|Legacy",
		meta=(DisplayName="Spawn Interval (Legacy)", ClampMin="0.01", Units="s"))
	float SpawnInterval = 0.05f;

	/** 이전 값 확인용입니다. 런타임에서 사용하지 않습니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Afterimage|Legacy",
		meta=(DisplayName="Lifetime (Legacy)", ClampMin="0.01", Units="s"))
	float Lifetime = 0.3f;

	/** 비우면 잔상 컴포넌트의 기본 머티리얼을 씁니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Afterimage", meta=(EditCondition="Type == ETerAfterimageType::Mesh"))
	TObjectPtr<UMaterialInterface> MaterialOverride;

	/** 비우면 잔상 컴포넌트의 본체 Niagara를 씁니다. 추가 부위와 무기는 컴포넌트 설정을 그대로 씁니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Afterimage", meta=(EditCondition="Type == ETerAfterimageType::Niagara"))
	TObjectPtr<UNiagaraSystem> NiagaraOverride;

	/** Mesh 전용. 각 잔상의 본체가 이 Niagara로 흩어지며 사라집니다. 비우면 머티리얼로만 사라집니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Afterimage", meta=(EditCondition="Type == ETerAfterimageType::Mesh"))
	TObjectPtr<UNiagaraSystem> DissolveNiagara;

	/** 수명과 같은 시간 기준입니다. 수명보다 크면 수명에 맞춰 시작합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Afterimage",
		meta=(ClampMin="0.0", Units="s", EditCondition="Type == ETerAfterimageType::Mesh && DissolveNiagara != nullptr"))
	float DissolveStartTime = 0.3f;
};
