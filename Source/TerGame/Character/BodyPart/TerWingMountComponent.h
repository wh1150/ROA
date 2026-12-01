#pragma once

#include "Components/ActorComponent.h"
#include "Character/BodyPart/TerWingSeat.h"
#include "TerWingMountComponent.generated.h"

class USceneComponent;
class USkeletalMeshComponent;
class UTerBodyPartDefinition;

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

	// 칼마다 크기와 위치의 캐릭터 기본값(BP에서 조정). PIE 중에 바꿔도 다음 틱에 반영된다.
	// 날개 프레임마다 다르게: 그 날개 DA(UTerBodyPartDefinition)의 WingSeats에 같은 AnchorName으로 넣으면 그 값이 이긴다
	// (사용자 2026-11-30 "날개마다 검 수납 각 다르게"). DA를 PIE 중에 고쳐도 다음 틱에 반영된다.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WingMount")
	TArray<FTerWingSeat> Seats;

	// 게임 중에 칼 하나의 크기·위치를 바꾼다(AnchorName으로 찾음). 없거나 지금 날개 DA의 WingSeats가 덮어쓰는 칼이면
	// false(경고 로그: 그 DA를 고칠 것).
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
	// 앵커를 붙일 곳과 상대 변환(BuildAnchors와 ApplySeatTransforms가 같이 쓴다). 실패하면 날개 루트(NAME_None) + Identity.
	bool ComputeAnchorPlacement(const USkeletalMeshComponent* Wing, const FTerWingSeat& Seat, FName& OutTarget, FTransform& OutRelative) const;
	// Seats[Index]에 지금 날개 DA의 WingSeats(같은 AnchorName)를 덮어쓴 값.
	const FTerWingSeat& EffectiveSeat(int32 Index) const;
	const FTerWingSeat* DefinitionSeat(FName AnchorName) const;
	// 지금 날개 메시를 만든 정의(UTerBodyPartComponent::GetSpawnedPartDefinition). 지정됐는데 못 읽으면 false.
	// OutPath = the soft path as the body part component stores it (the Tick compares this same value, redirectors included).
	bool ResolveSeatDefinition(const UTerBodyPartDefinition*& OutDefinition, FSoftObjectPath& OutPath) const;

	void ApplySeatTransforms();

	TWeakObjectPtr<USkeletalMeshComponent> WingMesh;

	UPROPERTY(Transient)
	TArray<TObjectPtr<USceneComponent>> Anchors;

	// 앵커를 만들 때의 날개 정의(강한 참조: GC가 내리지 않게). null = DA 없음(Seats만).
	UPROPERTY(Transient)
	TObjectPtr<const UTerBodyPartDefinition> SeatDefinition;
	FSoftObjectPath SeatDefinitionPath;
	// 앵커마다 마지막으로 붙인 곳(뼈 이름, NAME_None = 실패해 날개 루트): 실패 경고를 한 번만.
	TArray<FName> LastTargets;
	bool bWarnedUnresolvedDefinition = false;
};
