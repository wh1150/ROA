#pragma once

#include "Animation/AnimNotifies/AnimNotify.h"
#include "TerBossGroundDecalNotify.generated.h"

class UMaterialInterface;

// 발(소켓) 바로 아래 바닥에 크레이터 같은 데칼을 하나 찍는다. 소켓마다 하나, 재질은 목록에서 무작위, 크기·회전도
// 무작위로 흔든다. 일정 시간 뒤 서서히 사라진다. 바닥을 못 찾으면(공중 등) 찍지 않는다.
// 에셋 레벨 배치용 데칼 스포너(Crater_Decals의 BP_Decal_Spawner_*)와 달리 게임 중 공격 순간에 쓴다.
UCLASS(meta=(DisplayName="Boss Ground Decal"))
class TERGAME_API UBossAnimNotify_GroundDecal : public UAnimNotify
{
	GENERATED_BODY()

public:
	// 데칼을 찍을 소켓(본). 여러 개면 각각 하나씩.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Decal")
	TArray<FName> Sockets = {TEXT("ball_l")};

	// 무작위로 하나 고른다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Decal")
	TArray<TObjectPtr<UMaterialInterface>> Materials;

	// 지름(cm, 월드) 범위.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Decal", meta=(Units="cm"))
	FVector2D SizeRange = FVector2D(260.0f, 340.0f);

	// 투영 깊이(cm). 경사·요철에 맞게 넉넉히.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Decal", meta=(ClampMin="1", Units="cm"))
	float Depth = 150.0f;

	// 찍힌 뒤 사라질 때까지 총 시간과 그중 마지막 페이드 시간(초).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Decal", meta=(ClampMin="0", Units="s"))
	float LifeSpan = 12.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Decal", meta=(ClampMin="0", Units="s"))
	float FadeOutTime = 3.0f;

	// 소켓에서 위로 이만큼 올린 곳부터 아래로 TraceDown까지 바닥을 찾는다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Decal", meta=(Units="cm"))
	float TraceUp = 150.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Decal", meta=(Units="cm"))
	float TraceDown = 400.0f;

	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
	virtual FString GetNotifyName_Implementation() const override { return TEXT("GroundDecal"); }
};
