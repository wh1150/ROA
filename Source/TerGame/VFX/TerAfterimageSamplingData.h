#pragma once

#include "Engine/DataAsset.h"
#include "TerAfterimageSamplingData.generated.h"

class UTexture2D;

/** Mesh-surface samples baked in the reference pose. Shared by all snapshots of the same mesh/LOD. */
UCLASS(BlueprintType)
class TERGAME_API UTerAfterimageSamplingData : public UDataAsset
{
	GENERATED_BODY()

public:
	/** 실제 Skeletal/Static Mesh 에셋입니다. Skeleton 에셋은 표면 형상이 없어 사용할 수 없습니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Bake",
		meta=(AllowedClasses="/Script/Engine.SkeletalMesh,/Script/Engine.StaticMesh"))
	TObjectPtr<UObject> SourceMesh;

	/** 1차 본체 Niagara 연동은 LOD 0을 사용합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Bake", meta=(ClampMin="0"))
	int32 LODIndex = 0;

	/** 기본 포즈의 메시 공간에서 측정한 최소 간격입니다. 포즈/컴포넌트 스케일 변경 후의 간격은 달라집니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Bake", meta=(ClampMin="0.5", Units="cm"))
	float MinimumDistance = 2.0f;

	/** Skeletal Mesh 전용. 비우면 전체 표면, 본체는 AfterimageSurface로 눈/입 제외 영역을 재사용합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Bake")
	FName SamplingRegion;

	/** R = LOD의 삼각형 번호, GBA = 삼각형 내부 barycentric 좌표. RGBA32F 텍스처를 GPU에서 공유합니다. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Baked")
	TObjectPtr<UTexture2D> SampleTexture;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Baked")
	int32 SampleCount = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Baked")
	FString BakeStatus;

	/** 에디터에서만 계산합니다. 실패하면 이전 베이크 결과는 유지하며, 성공 후 에셋을 저장하세요. */
	UFUNCTION(CallInEditor, BlueprintCallable, Category="Bake")
	void Bake();

	bool IsCompatible(const UObject* Mesh, int32 MeshLOD) const;

private:
	UPROPERTY()
	TObjectPtr<UObject> BakedMesh;

	UPROPERTY()
	int32 BakedLODIndex = INDEX_NONE;

	UPROPERTY()
	float BakedMinimumDistance = 0.0f;

	UPROPERTY()
	FName BakedSamplingRegion;
};
