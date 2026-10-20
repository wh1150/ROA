#include "Boss/TerBossChaseWarpModifier.h"

#include "MotionWarpingAdapter.h"
#include "MotionWarpingComponent.h"
#include "Boss/TerBossBaseCharacter.h"

float UBossChaseWarpModifier::ComputeScale(float RemainingDistance, float TargetDistance, float InMinScale, float InMaxScale)
{
	if (RemainingDistance <= UE_KINDA_SMALL_NUMBER) { return 1.0f; }
	return FMath::Clamp(TargetDistance / RemainingDistance, InMinScale, FMath::Max(InMinScale, InMaxScale));
}

FTransform UBossChaseWarpModifier::ProcessRootMotion(const FTransform& InRootMotion, float DeltaSeconds)
{
	const UMotionWarpingBaseAdapter* Adapter = GetOwnerAdapter();
	if (!Adapter || !bWarpTranslation) { return InRootMotion; }

	// 지금부터 구간 끝(디딤발)까지 애니메이션이 앞으로 더 갈 거리
	const FVector Remaining = UMotionWarpingUtilities::ExtractRootMotionFromAnimation(Animation.Get(), PreviousPosition, EndTime).GetTranslation();
	if (FMath::IsNearlyZero(Remaining.Size2D())) { return InRootMotion; }
	const FVector Delta = UMotionWarpingUtilities::ExtractRootMotionFromAnimation(Animation.Get(), PreviousPosition, FMath::Min(CurrentPosition, EndTime)).GetTranslation();
	FVector Extra = FVector::ZeroVector;
	if (CurrentPosition > EndTime)
	{
		Extra = UMotionWarpingUtilities::ExtractRootMotionFromAnimation(Animation.Get(), EndTime, CurrentPosition).GetTranslation();
	}

	// Root Motion은 메시 공간이므로 타겟도 메시 공간으로 옮겨 수평 거리와 방향을 구한다.
	const FTransform MeshTransform = FTransform(Adapter->GetBaseVisualRotationOffset(), Adapter->GetBaseVisualTranslationOffset()) * Adapter->GetCurrentTransform();
	FVector ToTarget = MeshTransform.InverseTransformPosition(GetTargetLocation());
	ToTarget.Z = 0.0f;
	// 방향은 애니메이션(보스 정면) 그대로 두고 앞으로 가는 거리만 맞춘다. 조준은 Tracking 회전이 담당한다(게걸음 방지).
	const FVector AnimDir = Remaining.GetSafeNormal2D();
	const float AheadDistance = FMath::Max(0.0f, static_cast<float>(FVector::DotProduct(ToTarget, AnimDir)));
	const float Scale = ComputeScale(Remaining.Size2D(), AheadDistance, MinScale, MaxScale);
	const FVector Dir = AnimDir;
	if (ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(Adapter->GetActor()))
	{
		// 이번 프레임에 애니메이션이 원래 갈 거리(메시 공간). 실제 이동과 비교해 보폭 배율을 정한다.
		Boss->ChaseStrideAnimDistance += Delta.Size2D();
		Boss->ChaseStrideFrame = GFrameCounter;
		Boss->ChaseWarpPlannedScale = Scale;
	}

	FVector Translation = Dir * (Delta.Size2D() * Scale) + FVector(Extra.X, Extra.Y, 0.0f);
	Translation.Z = InRootMotion.GetTranslation().Z;
	FTransform Result = InRootMotion;
	Result.SetTranslation(Translation);
	return Result;
}
