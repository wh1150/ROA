#pragma once

#include "Components/ActorComponent.h"
#include "TerWingMountComponent.generated.h"

class USceneComponent;
class USkeletalMeshComponent;

/** 날개 하나에 꽂히는 무기 하나. 무기 프레임: +Y 칼날, 원점 = 손잡이와 날 사이(가드). */
USTRUCT(BlueprintType)
struct FTerWingSeat
{
	GENERATED_BODY()

	// 무기 데이터의 StowedTargetSocketName.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Seat")
	FName AnchorName;

	// 칼을 세울 날개 뼈(사용자 2026-11-13: 날개 바깥 세로 막대 = wing_lower). 칼은 이 뼈를 따라 손잡이가 뼈의 위쪽 끝,
	// 칼날이 아래쪽 끝으로 놓인다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Seat")
	FName BoneName;

	// BoneName이 날개에 없을 때 쓸 뼈(비우면 wing_seat_l / wing_seat_r: 메카닉 날개 Wing_Mech의 칼 거치 뼈, 2026-11-20).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Seat")
	FName FallbackBoneName;

	// 뼈의 위쪽 끝에서 가드까지(cm, + = 더 위, - = 막대 안쪽으로 내림).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Seat")
	float AlongOffset = 0.0f;

	// 날개 바깥쪽(왼쪽 날개 +X, 오른쪽 -X)으로 띄우는 거리(cm).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Seat")
	float OutOffset = 0.0f;

	// 몸 뒤쪽(몸에서 멀어지는 쪽)으로 띄우는 거리(cm): 막대와 겹치지 않게.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Seat")
	float BackOffset = 3.0f;

	// 칼날 축을 중심으로 돌리는 각도(도).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Seat", meta=(UIMin="-180", UIMax="180"))
	float RollDeg = 0.0f;

	// 추가 회전(칼 프레임 기준: X = 바깥쪽, Y = 칼날, Z = 그 둘의 수직). 가드(손잡이와 날 사이)를 중심으로 돈다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Seat")
	FRotator RotationOffset = FRotator::ZeroRotator;

	// 추가 위치(cm, 같은 칼 프레임 기준).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Seat")
	FVector LocationOffset = FVector::ZeroVector;

	// 날개에 꽂혀 있는 동안의 크기(무기마다). 기본은 꼬리 칼집 때와 같은 값(카타나 0.8, 대검 0.7).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Seat", meta=(ClampMin="0.1", ClampMax="2.0"))
	float StowedScale = 1.0f;

	// 왼쪽 날개면 true(바깥쪽 = +X), 오른쪽이면 false.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Seat")
	bool bLeft = true;
};

/**
 * 날개 칼 거치(사용자 2026-11-13: 칼은 이미지처럼 날개에 세로로, 손잡이가 위). 몸 파츠 "Wing" 메시의 뼈에 앵커를 붙이고,
 * 무기 표현 컴포넌트가 Stowed 소켓 이름으로 찾는다(UTerWeaponPresentationComponent::FindStowAnchor: 날개가 꼬리 칼집보다 먼저).
 * 앵커는 뼈를 따라가므로 날개의 열고 닫기·IK 흔들림을 같이 탄다. 날개 파츠가 없으면 앵커도 없다(칼은 기존처럼 떠 있다).
 */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerWingMountComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerWingMountComponent();

	static USceneComponent* FindAnchor(const AActor* Owner, FName AnchorName);

	UFUNCTION(BlueprintPure, Category="Ter|WingMount")
	USceneComponent* GetAnchor(FName AnchorName) const;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="WingMount")
	// 날개 바디 파츠 슬롯 = 외형 스태틱 포인트 "Back"(2026-11-25, 이전 "Wing").
	FName PartSlot = TEXT("Back");

	// 칼마다 크기와 위치(BP에서 조정). PIE 중에 바꿔도 다음 틱에 반영된다.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WingMount")
	TArray<FTerWingSeat> Seats;

	// 게임 중에 칼 하나의 크기·위치를 바꾼다(AnchorName으로 찾음). 없으면 false.
	UFUNCTION(BlueprintCallable, Category="Ter|WingMount")
	bool SetSeat(const FTerWingSeat& Seat);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="WingMount")
	bool bDrawDebug = false;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	USkeletalMeshComponent* FindWing() const;
	bool BuildAnchors(USkeletalMeshComponent* Wing);
	void DestroyAnchors(bool bNotify = true);
	void NotifyPresentation() const;
	// 레퍼런스 자세(날개 컴포넌트 공간)에서 앵커가 있을 자리.
	bool SeatTransform(const USkeletalMeshComponent* Wing, const FTerWingSeat& Seat, FTransform& OutCS, FTransform& OutBoneCS) const;
	// 이 날개에서 실제로 쓸 거치 뼈: BoneName, 없으면 FallbackBoneName, 없으면 wing_seat_l/_r. 하나도 없으면 NAME_None.
	static FName ResolveSeatBone(const USkeletalMeshComponent* Wing, const FTerWingSeat& Seat);

	void ApplySeatTransforms();

	TWeakObjectPtr<USkeletalMeshComponent> WingMesh;

	UPROPERTY(Transient)
	TArray<TObjectPtr<USceneComponent>> Anchors;
};
