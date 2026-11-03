#pragma once

#include "Text3DActor.h"
#include "UI/Foundation/TerUIEffectTypes.h"
#include "TerCrunchTitleActor.generated.h"

class UMaterialInterface;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

UCLASS(Blueprintable)
class TERGAME_API ATerCrunchTitleActor : public AText3DActor
{
	GENERATED_BODY()

public:
	// --- 시퀀서에서 0부터 1까지 키를 주면 현재 프레임의 복호화 상태를 표시한다.
	UFUNCTION(BlueprintCallable, Category="Crunch Title")
	void SetDecodeProgress(float InProgress);

	// --- 런타임에서 그림자 설정을 변경한 뒤 호출한다. 에디터에서는 속성 변경 시 자동 반영된다.
	UFUNCTION(BlueprintCallable, CallInEditor, Category="Crunch Title|Shadow")
	void RefreshShadow();

protected:
	// --- 복호화가 완료되었을 때 표시하는 월드 타이틀 원문.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Crunch Title")
	FText Title = NSLOCTEXT("TerCrunchTitle", "Title", "CRUNCH");

	// --- 미복원 글자에 사용하는 문자 후보.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Crunch Title")
	FString ShuffleCharacters = TEXT("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789");

	// --- 탈색에서 제외할 글자 메시의 Custom Depth 스텐실. 인트로 머티리얼의 타이틀 값과 맞춘다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Crunch Title")
	int32 TitleStencil = 246;

	// --- 시퀀서 타이틀 복호화 진행도. 0은 미복원, 1은 원문이다.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, BlueprintSetter=SetDecodeProgress,
		Category="Crunch Title", meta=(ClampMin="0", ClampMax="1"))
	float DecodeProgress = 0.0f;

	// --- 글자 뒤에 겹치는 드롭 섀도우 사용 여부. 월드 조명의 투영 그림자와 별개다.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Crunch Title|Shadow")
	bool bEnableShadow = true;

	// --- 그림자 RGB 색상과 알파 불투명도. 런타임 변경 후 Refresh Shadow를 호출한다.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Crunch Title|Shadow",
		meta=(EditCondition="bEnableShadow", EditConditionHides))
	FLinearColor ShadowColor = FLinearColor(0.0f, 0.0f, 0.0f, 0.7f);

	// --- 글자 로컬 기준 cm. X는 뒤쪽 깊이, Y는 가로, Z는 세로이며 액터 스케일이 적용된다.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Crunch Title|Shadow",
		meta=(EditCondition="bEnableShadow", EditConditionHides, Units="cm"))
	FVector ShadowOffset = FVector(1.0, 4.0, -4.0);

	// --- ShadowColor 벡터 파라미터를 사용하는 그림자 재질. BP와 함께 로드되어 첫 사용 로드를 피한다.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Crunch Title|Shadow",
		meta=(EditCondition="bEnableShadow", EditConditionHides))
	TObjectPtr<UMaterialInterface> ShadowMaterial;

	void OnConstruction(const FTransform& Transform) override;
	void PostInitializeComponents() override;

private:
	void InitializeText();
	void HandleTextGenerated();
	void HideShadow();

	// --- 원본 글자 geometry를 공유한다. 글자 수가 줄거나 꺼지면 숨기고 다음 갱신에서 재사용한다.
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> ShadowMeshes;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> ShadowMID;

	// --- 원문·문자 후보가 바뀔 때만 복호화 캐시를 다시 만든다.
	FTerUITextDecodeCache DecodeCache;
	FString CachedTitle;
	FString CachedCharacters;
	float LastAppliedProgress = -1.0f;
};
