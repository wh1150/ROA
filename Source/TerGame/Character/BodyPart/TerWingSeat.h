#pragma once

#include "CoreMinimal.h"
#include "TerWingSeat.generated.h"

/**
 * 날개 하나에 꽂히는 무기 하나. 무기 프레임: +Y 칼날, 원점 = 손잡이와 날 사이(가드).
 * UTerWingMountComponent::Seats(캐릭터 기본값)와 UTerBodyPartDefinition::WingSeats(날개 프레임마다 덮어쓰기, 2026-11-30)가 쓴다.
 */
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
