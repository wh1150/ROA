#include "Boss/TerBossJumpWarpModifier.h"

#include "MotionWarpingAdapter.h"
#include "MotionWarpingComponent.h"

FVector UBossJumpWarpModifier::WarpTranslation(const FVector& Delta, const FVector& Remaining, const FVector& ToTarget)
{
	if (FMath::IsNearlyZero(Remaining.Size2D())) { return Delta; }
	FVector Result = ToTarget.GetSafeNormal2D() * (Delta.Size2D() * ToTarget.Size2D() / Remaining.Size2D());
	Result.Z = Delta.Z;
	return Result;
}

/*
*매 프레임 Montage 재생
→ 이번 프레임의 Root Motion(루트 본 이동량) 추출 = InRootMotion
→ CharacterMovement가 월드에 적용하기 직전 MotionWarping 컴포넌트에 넘김
→ Warp 구간(AS 12~49) 안이면 Modifier의 ProcessRootMotion(InRootMotion, DeltaSeconds) 호출
→ 반환한 Root Motion으로 실제 이동
*/
FTransform UBossJumpWarpModifier::ProcessRootMotion(const FTransform& InRootMotion, float DeltaSeconds)
{
	// 캐릭터 정보(Adapter)가 없거나 위치 Warp가 꺼져 있으면 원래 Root Motion을 그대로 돌려준다.
	const UMotionWarpingBaseAdapter* Adapter = GetOwnerAdapter();
	if (!Adapter || !bWarpTranslation)
	{
		return InRootMotion;
	}
	
	/* 엔진이 Modifier 에 채워주는 값
	* Animation: 재생 중인 Montage
	* PreviousPosition / CurrentPosition: 이번 프레임의 Montage 재생 위치 (지난 프레임 → 이번 프레임)
	* EndTime: Warp 구간이 끝나는 Montage 시간 (= 착지 시점)
	* GetTargetLocation(): 위에서 등록한 착지 지점
	*/

	// 지금(Prev)부터 착지(EndTime)까지 애니메이션이 앞으로 더 이동할 거리 구하기
	const FVector Remaining = UMotionWarpingUtilities::ExtractRootMotionFromAnimation(Animation.Get(), PreviousPosition, EndTime).GetTranslation();
	if (FMath::IsNearlyZero(Remaining.Size2D()))
	{
		return InRootMotion;
	}
	
	// 이번 프레임(Prev→Curr) 동안 애니메이션이 움직이는 양
	// 끝을 Min(Curr, EndTime)으로 자르는 이유: 이번 프레임이 모션 워핑 구간 끝을 넘어가면 넘어간 부분은 Warp 대상이 아님.
	const FVector Delta = UMotionWarpingUtilities::ExtractRootMotionFromAnimation(Animation.Get(), PreviousPosition, FMath::Min(CurrentPosition, EndTime)).GetTranslation();
	
	// 착지 이후는 모션 워핑 밖이므로 아래에서 Scale을 곱하면 안된다. 따로 계산함. 
	FVector Extra = FVector::ZeroVector;
	if (CurrentPosition > EndTime)
	{
		Extra = UMotionWarpingUtilities::ExtractRootMotionFromAnimation(Animation.Get(), EndTime, CurrentPosition).GetTranslation();
	}

	// Root Motion은 메시 공간이고 타겟(착지 지점)은 월드 좌표이므로 타겟을 메시 공간으로 옮겨 수평 거리와 방향을 구한다.
	const FTransform MeshTransform = FTransform(Adapter->GetBaseVisualRotationOffset(), Adapter->GetBaseVisualTranslationOffset()) * Adapter->GetCurrentTransform();
	// ToTarget: 메시 원점에서 착지 지점까지의 벡터를 메시 좌표로 나타낸 것
	// 이후 CharacterMovement가 메시 스케일을 다시 적용하므로 로컬 거리에서도 스케일을 제거한다.
	const FVector ToTarget = MeshTransform.InverseTransformPosition(GetTargetLocation());

	// 타겟을 향한 방향 * 이번 프레임에 이동할 길이 + 모션 워핑 구간 밖 부분은 원래대로
	FVector Translation = WarpTranslation(Delta, Remaining, ToTarget) + FVector(Extra.X, Extra.Y, 0.0f);
	Translation.Z = InRootMotion.GetTranslation().Z;

	FTransform Result = InRootMotion;
	Result.SetTranslation(Translation);
	return Result;
}
