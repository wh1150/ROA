#pragma once

#include "Components/ActorComponent.h"
#include "TerWingMountComponent.generated.h"

class USceneComponent;
class USkeletalMeshComponent;
enum class ETerWingWeaponStowMode : uint8;

/**
 * 날개 칼 거치. 몸 파츠 "Back" 슬롯에 붙은 날개 액터의 칼 좌석(UTerWingSeatComponent)을 칼 앵커로 쓴다.
 * 무기 표현 컴포넌트가 Stowed 소켓 이름으로 찾는다(UTerWeaponPresentationComponent::FindStowAnchor: 날개가 꼬리 칼집보다 먼저).
 * 좌석은 날개 BP에서 뼈에 붙여 두므로 날개의 펴고 접기를 같이 탄다. 날개나 좌석이 없으면 앵커도 없다(칼은 기존처럼 떠 있다).
 */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerWingMountComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerWingMountComponent();

	static USceneComponent* FindAnchor(const AActor* Owner, FName AnchorName);
	static ETerWingWeaponStowMode GetWeaponStowMode(const AActor* Owner);

	UFUNCTION(BlueprintPure, Category="Ter|WingMount")
	USceneComponent* GetAnchor(FName AnchorName) const;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="WingMount", meta=(ToolTip="날개를 찾을 몸 파츠 슬롯입니다(외형 스태틱 포인트 Back)."))
	FName PartSlot = TEXT("Back");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="WingMount", meta=(ToolTip="칼 좌석의 위치(빨강 = 바깥쪽 X)와 칼날 방향·길이(하늘색 = +Y)를 그립니다."))
	bool bDrawDebug = false;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	USkeletalMeshComponent* FindWing() const;
	void BuildAnchors(USkeletalMeshComponent* Wing);
	void DestroyAnchors(bool bNotify = true);
	void NotifyPresentation() const;

	TWeakObjectPtr<USkeletalMeshComponent> WingMesh;

	// 지금 날개 액터의 칼 좌석(그 액터 소유: 만들거나 지우지 않는다).
	UPROPERTY(Transient)
	TArray<TObjectPtr<USceneComponent>> Anchors;
};
