#pragma once

#include "CoreMinimal.h"
#include "Player/Tutorial/TerUIGuideTypes.h"

class UUserWidget;
class UWidget;

namespace TerUIGuideLayout
{
	// --- 화면에서 가이드 대상 위젯을 찾는다. ① ITerUIGuideTargetProvider ② 점으로 나눈 WBP 이름 경로(중간은 UserWidget). 없으면 nullptr.
	TERGAME_API UWidget* FindTargetWidget(const UUserWidget* Screen, FName TargetId);

	// --- 대상 사각형(캔버스 좌표) 바깥 Side 방향에 Padding만큼 띄운 박스의 왼쪽 위. 다른 축은 대상 가운데에 맞추고 캔버스 안으로 민다.
	TERGAME_API FVector2D ComputeAttachedPosition(const FBox2D& Target, const FVector2D& BoxSize,
		ETerUIGuideAttachSide Side, float Padding, const FVector2D& CanvasSize);
}
