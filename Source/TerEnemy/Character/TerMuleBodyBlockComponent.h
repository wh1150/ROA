#pragma once

#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "TerMuleBodyBlockComponent.generated.h"

class ACharacter;
class USkeletalMeshComponent;

/**
 * MULE 몸 전체(몸체·머리·네 다리)가 플레이어를 막게 한다. 메시의 피직스 에셋 바디를 플레이어 채널만 막는 쿼리 콜리전으로 켜고,
 * 다리를 휘두르거나 몸이 다가와 플레이어와 겹치면 그 프레임 포즈 기준으로 수평으로만 밀어낸다(애니·키네마틱 바디 갱신 뒤, PostPhysics).
 */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERENEMY_API UTerMuleBodyBlockComponent : public UBoxComponent
{
	GENERATED_BODY()

public:
	UTerMuleBodyBlockComponent();

	/** 메시 바디가 플레이어를 막을지. 메시를 숨길 때 끈다. */
	void SetBlocking(bool bBlock);
	bool IsBlocking() const { return bBlocking; }
	/** 겹친 캐릭터를 수평으로만 밀어낸다. 밀었으면 true. */
	bool PushOut(ACharacter* Character);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** 다리 메시와 겹쳤을 때 한 프레임에 밀어내는 최대 거리. */
	UPROPERTY(EditAnywhere, Category="MULE|BodyBlock", meta=(ClampMin="1", Units="cm"))
	float MaxPushStep = 30.0f;

protected:
	virtual void BeginPlay() override;

private:
	void UpdateUnderbodyTransform();
	FVector GetUnderbodyExit(const FVector& Position, double Radius, double HalfHeight) const;
	USkeletalMeshComponent* GetBodyMesh() const;
	bool bBlocking = false;
};
