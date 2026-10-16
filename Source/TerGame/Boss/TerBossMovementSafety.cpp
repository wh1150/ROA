#include "Boss/TerBossMovementSafety.h"

#include "Boss/TerBossBaseCharacter.h"
#include "Boss/TerBossAIController.h"
#include "Boss/TerBossPrepareMovement.h"
#include "Animation/AnimMontage.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "NavigationSystem.h"

namespace
{
	FCollisionQueryParams EnvironmentQuery(const ACharacter* Boss)
	{
		FCollisionQueryParams Query(SCENE_QUERY_STAT(BossMovementSafety), false, Boss);
		if (const ABossAIController* AI = Cast<ABossAIController>(Boss->GetController())) { Query.AddIgnoredActor(AI->TargetActor); }
		return Query;
	}
}

bool BossMovementSafety::ClearSegment(const ACharacter* Boss, const FVector& Start, const FVector& End, FHitResult* OutHit)
{
	if (!Boss || Start.ContainsNaN() || End.ContainsNaN()) { return false; }
	const UCapsuleComponent* Capsule = Boss->GetCapsuleComponent();
	// Walking의 바닥 접촉 여유를 제외한다. 지형은 반드시 보스의 충돌 채널을 막아야 한다.
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius(),
		FMath::Max(Capsule->GetScaledCapsuleRadius(), Capsule->GetScaledCapsuleHalfHeight() - 2.0f));
	FHitResult Hit;
	const bool bBlocked = Boss->GetWorld()->SweepSingleByChannel(Hit, Start, End, FQuat::Identity,
		Capsule->GetCollisionObjectType(), Shape, EnvironmentQuery(Boss),
		FCollisionResponseParams(Capsule->GetCollisionResponseToChannels()));
	if (OutHit) { *OutHit = Hit; }
	return !bBlocked;
}

bool BossMovementSafety::GroundLocation(const ABossBaseCharacter* Boss, const FVector& Desired, FVector& OutCenter)
{
	if (!Boss || Desired.ContainsNaN()) { return false; }
	const UCapsuleComponent* Capsule = Boss->GetCapsuleComponent();
	const UCharacterMovementComponent* Movement = Boss->GetCharacterMovement();
	const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	const float Radius = Capsule->GetScaledCapsuleRadius();
	const float Step = Movement->MaxStepHeight;
	const FVector Feet = Desired - FVector(0, 0, HalfHeight);
	FHitResult Hit;
	// 캡슐 하단과 같은 구면으로 바닥을 찾는다. 중심선만 검사하면 발 가장자리의 낮은 지형을 침투로 오인한다.
	if (!Boss->GetWorld()->SweepSingleByChannel(Hit, Feet + FVector(0, 0, Radius + Step + 5.0f),
		Feet + FVector(0, 0, Radius - Step - 5.0f), FQuat::Identity, Capsule->GetCollisionObjectType(),
		FCollisionShape::MakeSphere(Radius), EnvironmentQuery(Boss),
		FCollisionResponseParams(Capsule->GetCollisionResponseToChannels()))
		|| !Movement->IsWalkable(Hit)) { return false; }
	const FVector FloorCenter(Desired.X, Desired.Y, Hit.Location.Z - Radius);
	UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(Boss->GetWorld());
	FNavLocation Projected;
	if (!Nav || !Nav->ProjectPointToNavigation(FloorCenter, Projected, FVector(10, 10, Step + 5.0f),
		&Movement->GetNavAgentPropertiesRef())
		|| FVector::Dist2D(Projected.Location, FloorCenter) > 10.0f
		|| FMath::Abs(Projected.Location.Z - FloorCenter.Z) > Step) { return false; }
	OutCenter = FloorCenter + FVector(0, 0, HalfHeight + 2.5f);
	return ClearSegment(Boss, OutCenter, OutCenter);
}

bool BossMovementSafety::GroundPath(const ABossBaseCharacter* Boss, const FVector& Start, const FVector& End)
{
	if (!Boss) { return false; }
	const int32 Steps = FMath::Max(1, FMath::CeilToInt(FVector::Dist2D(Start, End) / 50.0f));
	FVector Previous = Start;
	for (int32 Index = 1; Index <= Steps; ++Index)
	{
		FVector Next;
		FVector Desired = FMath::Lerp(Start, End, static_cast<float>(Index) / Steps);
		Desired.Z = Previous.Z; // 긴 경로도 직전 바닥 높이에서 다음 보폭을 검사한다.
		if (!GroundLocation(Boss, Desired, Next)) { return false; }
		FHitResult Hit;
		if (!ClearSegment(Boss, Previous, Next, &Hit) && !Boss->GetCharacterMovement()->IsWalkable(Hit)) { return false; }
		Previous = Next;
	}
	return true;
}

bool BossMovementSafety::LeapPath(const ABossBaseCharacter* Boss, const FVector& Start, const FVector& Direction,
	const FBossLeapParams& Params, FVector& OutLanding)
{
	const FVector End = Start + Direction * Params.Distance;
	if (!GroundLocation(Boss, End, OutLanding)
		|| FMath::Abs(OutLanding.Z - Start.Z) > Boss->GetCharacterMovement()->MaxStepHeight) { return false; }
	// ApplyRootMotionJumpForce의 기본 PathOffsetCurve와 동일한 4t(1-t) 궤적.
	const int32 Steps = FMath::Max(16, FMath::CeilToInt(Params.Distance / 50.0f));
	FVector Previous = Start;
	for (int32 Index = 1; Index <= Steps; ++Index)
	{
		const float Alpha = static_cast<float>(Index) / Steps;
		const FVector Next = FMath::Lerp(Start, End, Alpha) + FVector(0, 0, 4.0f * Params.Height * Alpha * (1.0f - Alpha));
		FHitResult Hit;
		if (!ClearSegment(Boss, Previous, Next, &Hit))
		{
			// 높은 바닥은 궤적 종료 전에 닿을 수 있다. 목표 근처의 정상 하강 착지만 허용한다.
			return !Hit.bStartPenetrating && Next.Z < Previous.Z && Boss->GetCharacterMovement()->IsWalkable(Hit)
				&& FVector::Dist2D(Hit.Location, OutLanding) < 50.0f
				&& FMath::Abs(Hit.Location.Z - OutLanding.Z) < 10.0f;
		}
		Previous = Next;
	}
	// 낮은 바닥으로는 JumpForce 종료 후 Falling으로 내려가는 구간까지 확인한다.
	return ClearSegment(Boss, Previous, OutLanding);
}

bool BossMovementSafety::MontagePath(const ABossBaseCharacter* Boss, const UAnimMontage* Montage,
	const FVector& Start, const FQuat& Rotation)
{
	if (!Boss || !Montage) { return false; }
	if (!Montage->HasRootMotion()) { return true; }
	FVector Previous = Start;
	FQuat Facing = Rotation;
	const FQuat MeshOffset = Boss->GetMesh()->GetRelativeRotation().Quaternion();
	const int32 Steps = FMath::CeilToInt(Montage->GetPlayLength() * 30.0f);
	for (int32 Index = 0; Index < Steps; ++Index)
	{
		const float Time = Index / 30.0f;
		const FTransform Root = Montage->ExtractRootMotionFromTrackRange(Time,
			FMath::Min((Index + 1) / 30.0f, Montage->GetPlayLength()), FAnimExtractContext(Time, true));
		FVector Delta = (Facing * MeshOffset).RotateVector(Root.GetTranslation() * Boss->GetMesh()->GetComponentScale());
		Delta.Z = 0.0f; // 이 경로는 Walking 몽타주 전용이다.
		if (!GroundPath(Boss, Previous, Previous + Delta)) { return false; }
		Previous += Delta;
		Facing *= Root.GetRotation();
	}
	return true;
}
