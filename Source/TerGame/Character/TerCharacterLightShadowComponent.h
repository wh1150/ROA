#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"

#include "TerCharacterLightShadowComponent.generated.h"

class UDirectionalLightComponent;
class ULightComponent;

/**
 * 캐릭터 전용 조명(그림자 없는 림·필·하이라이트)이 레벨 태양의 그늘을 따라가게 한다.
 * 몇 개 소켓(머리·가슴·골반)에서 태양 쪽으로 레이를 쏴서 막히지 않은 비율(0~1)을 구하고, 부드럽게 따라간 값으로
 * 캐릭터 조명의 DiffuseScale·SpecularScale을 InShadowScale~1 사이로 곱한다. 세기·색·방향(사용자 값)은 건드리지 않는다.
 * 태양(그림자를 드리우는 채널 0 Directional, 소유 액터 밖)이 없는 레벨에서는 아무것도 바꾸지 않는다. 화면 효과만이라
 * 데디케이티드 서버에서는 틱하지 않는다.
 */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerCharacterLightShadowComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerCharacterLightShadowComponent();

	/** 그늘 감쇠를 쓸지. 끄면 조명 스케일을 원래 값으로 되돌린다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|LightShadow")
	bool bEnabled = true;

	/** 소유 액터의 라이트 컴포넌트 중 이름이 이것들로 시작하는 것만 조절한다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|LightShadow")
	TArray<FName> LightNamePrefixes;

	/** 표시 메시(PresentationMesh)에서 태양 가림을 재는 소켓·본. 없는 이름은 건너뛴다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|LightShadow")
	TArray<FName> SampleSockets;

	/** 완전히 그늘일 때 남기는 비율(0 = 끔, 1 = 감쇠 없음). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|LightShadow", meta=(ClampMin="0.0", ClampMax="1.0"))
	float InShadowScale = 0.25f;

	/** 그늘로 들어갈 때 / 나올 때 따라가는 시간(초, 지수 평활). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|LightShadow", meta=(ClampMin="0.0"))
	float FadeIntoShadowTime = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|LightShadow", meta=(ClampMin="0.0"))
	float FadeOutOfShadowTime = 0.15f;

	/** 태양 쪽 레이 길이(cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|LightShadow", meta=(ClampMin="100.0"))
	float TraceDistance = 20000.0f;

	/** 지금 태양이 보이는 정도(평활 후, 0 = 그늘). 읽기 전용. */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Ter|LightShadow")
	float SunVisibility = 1.0f;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	struct FControlledLight
	{
		TWeakObjectPtr<ULightComponent> Light;
		float BaseDiffuse = 1.0f;
		float BaseSpecular = 1.0f;
	};

	void CollectLights();
	UDirectionalLightComponent* FindSun();
	float MeasureVisibility(const UDirectionalLightComponent& Sun) const;
	void ApplyScale(float Scale);

	TArray<FControlledLight> Lights;
	TWeakObjectPtr<UDirectionalLightComponent> CachedSun;
	float SunSearchCooldown = 0.0f;
	float AppliedScale = -1.0f;
	mutable bool bWarnedNoSockets = false;
};
