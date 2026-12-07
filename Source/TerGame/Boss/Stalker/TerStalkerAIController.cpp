#include "Boss/Stalker/TerStalkerAIController.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Boss/TerBossBaseCharacter.h"
#include "Boss/TerBossMovementSafety.h"
#include "Components/SkeletalMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "AbilitySystemComponent.h"
#include "Boss/TerBossPatternData.h"
#include "Boss/TerBossPatternSelectorComponent.h"
#include "Components/CapsuleComponent.h"
#include "NativeGameplayTags.h"

namespace StalkerAITags
{
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Cornered, "Boss.Stalker.Cornered");
}

void AStalkerAIController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (HasAuthority() && bUseZoneDirector) { UpdateZoneDirector(DeltaSeconds); }
	if (HasAuthority() && bDetectCornered) { UpdateCornered(DeltaSeconds); }
}

void AStalkerAIController::UpdateCornered(float DeltaSeconds)
{
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetPawn());
	if (!Boss || Boss->IsDead() || !IsValid(TargetActor))
	{
		SetCorneredTag(false);
		CorneredElapsed = 0.0f;
		return;
	}
	// 탈출 패턴(RequiredTags에 Cornered)이 시작되면 태그를 뗀다.
	const bool bPatternActive = Boss->IsPatternActive();
	if (bPatternActive && !bCornerWasPatternActive && bCorneredTagOn)
	{
		if (const UAbilitySystemComponent* ASC = Boss->GetAbilitySystemComponent())
		{
			for (const FGameplayAbilitySpec& Spec : ASC->GetActivatableAbilities())
			{
				const UBossPatternData* Pattern = Spec.IsActive() ? Cast<UBossPatternData>(Spec.SourceObject.Get()) : nullptr;
				if (Pattern && Pattern->RequiredTags.HasTagExact(StalkerAITags::Cornered))
				{
					SetCorneredTag(false);
					CorneredElapsed = 0.0f;
				}
			}
		}
	}
	bCornerWasPatternActive = bPatternActive;
	if (bPatternActive) { return; }

	// 벽 검사는 0.2초마다(트레이스 비용을 매 틱 쓰지 않는다).
	CorneredCheckTimer -= DeltaSeconds;
	if (CorneredCheckTimer <= 0.0f)
	{
		CorneredCheckTimer = 0.2f;
		bBackBlocked = IsBackBlocked();
	}
	if (bBackBlocked)
	{
		CorneredElapsed += DeltaSeconds;
		if (CorneredElapsed >= CorneredHoldTime) { SetCorneredTag(true); }
	}
	else
	{
		CorneredElapsed = 0.0f;
		SetCorneredTag(false);
	}
}

bool AStalkerAIController::IsBackBlocked() const
{
	const ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetPawn());
	const FVector Location = Boss->GetActorLocation();
	const FVector Away = (Location - TargetActor->GetActorLocation()).GetSafeNormal2D();
	if (Away.IsNearlyZero()) { return false; }
	const float Reach = Boss->GetCapsuleComponent()->GetScaledCapsuleRadius() + CorneredCheckDistance;
	const FVector End = Location + Away * Reach;
	// 뒤쪽이 벽(월드 스태틱)으로 막혔거나, 걸어 나갈 바닥이 없으면 갇힌 것.
	FCollisionQueryParams Params(SCENE_QUERY_STAT(StalkerCornered), false, Boss);
	Params.AddIgnoredActor(TargetActor);
	FHitResult Hit;
	if (GetWorld()->LineTraceSingleByChannel(Hit, Location, End, ECC_WorldStatic, Params)) { return true; }
	return !BossMovementSafety::GroundPath(Boss, Location, End);
}

void AStalkerAIController::SetCorneredTag(bool bOn)
{
	if (bCorneredTagOn == bOn) { return; }
	const ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetPawn());
	UAbilitySystemComponent* ASC = Boss ? Boss->GetAbilitySystemComponent() : nullptr;
	if (!ASC) { return; }
	bCorneredTagOn = bOn;
	ASC->SetLooseGameplayTagCount(StalkerAITags::Cornered, bOn ? 1 : 0);
}

float AStalkerAIController::GetSpacingDistance(float Margin) const
{
	// 예약된 패턴의 거리 준비와 너무 가까울 때 물러나기는 공통 규칙을 따른다.
	if (PendingPattern || GetBackOffDistance() > 0.0f) { return Super::GetSpacingDistance(Margin); }
	// 추적 중이면 정지 거리까지, 아니면 시작 거리 밖에서만 추적한다. 존 감독이 켜져 있으면 목표 존의 거리를 쓴다.
	const FVector2D StartStop = !bUseZoneDirector ? FVector2D(ChaseStartDistance, ChaseStopDistance)
		: TargetZone == EStalkerZone::Red ? RedChaseStartStop : GreenChaseStartStop;
	const float Distance = DesiredAction == EBossAction::Approach ? StartStop.Y : StartStop.X;
	return FMath::Max(0.0f, Distance - Margin);
}

bool AStalkerAIController::IsInTargetZone() const
{
	const FVector2D Range = TargetZone == EStalkerZone::Red ? RedRange : GreenRange;
	return DistanceToTarget >= Range.X - ZoneTolerance && DistanceToTarget <= Range.Y + ZoneTolerance;
}

bool AStalkerAIController::CanSelectPattern() const
{
	if (!bUseZoneDirector || !bZoneStarted) { return true; }
	if (bDashingBack) { return false; }
	// 갇혔으면 존 거리로 움직일 수 없으니 바로 고른다(탈출 Rush가 뽑힌다).
	if (bCorneredTagOn) { return true; }
	// 그린 진입 대시 백 뒤에 다시 파고들면 기다리지 않고 밀어내기 패턴을 고른다.
	if (bZoneDashUsed && IsGreenTooClose() && HasReadyCloseRangePattern()) { return true; }
	// 존 거리 안이면 바로 고른다(거리 점수가 그 존 패턴을 고른다). 너무 멀면 거리 좁히기 패턴이 나오게 둔다.
	// 존 거리로 못 들어가고 시간이 지나면 지금 거리에서 고른다(따라붙는 플레이어에게는 그 거리 패턴으로 대응).
	return IsInTargetZone()
		|| ZoneMoveElapsed >= (TargetZone == EStalkerZone::Red ? RedMaxZoneMoveTime : GreenMaxZoneMoveTime)
		|| DistanceToTarget > (TargetZone == EStalkerZone::Red ? RedReturnDistance : GreenReturnDistance);
}

bool AStalkerAIController::IsPatternAllowed(const UBossPatternData* Pattern) const
{
	if (!bUseZoneDirector || !bZoneStarted || !Pattern || Pattern->Purpose != EBossPatternPurpose::Attack) { return true; }
	const bool bCloseRange = GreenCloseRangePatterns.Contains(Pattern);
	if (TargetZone == EStalkerZone::Red) { return !bCloseRange; }
	// 그린: 레드 전용(집게 거리) 패턴은 빼고, 근거리는 밀어내기 목록만 남긴다.
	return bCloseRange || Pattern->IdealMaxDistance > RedRange.Y + 1.0f;
}

bool AStalkerAIController::IsGreenTooClose() const
{
	return TargetZone == EStalkerZone::Green && DistanceToTarget < GreenRange.X - ZoneTolerance;
}

bool AStalkerAIController::HasReadyCloseRangePattern() const
{
	const ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetPawn());
	if (!Boss || !Boss->PatternSelector) { return false; }
	for (const UBossPatternData* Pattern : GreenCloseRangePatterns)
	{
		if (Boss->PatternSelector->IsPatternAvailable(Pattern, DistanceToTarget, false)) { return true; }
	}
	return false;
}

void AStalkerAIController::UpdateZoneDirector(float DeltaSeconds)
{
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetPawn());
	if (!Boss || Boss->IsDead() || !IsValid(TargetActor))
	{
		if (Boss && bDashingBack) { Boss->SetAnimRootMotionTranslationScale(SavedRootMotionScale); }
		bDashingBack = false;
		bZoneStarted = false;
		return;
	}
	if (!bZoneStarted)
	{
		bZoneStarted = true;
		SetZone(StartZone);
	}
	ZoneElapsed += DeltaSeconds;

	const bool bPatternActive = Boss->IsPatternActive();
	if (bPatternActive && !bWasPatternActive)
	{
		++ZonePatternsUsed;
	}
	bWasPatternActive = bPatternActive;
	// 존 거리로 움직이는 시간은 패턴이 끝난 뒤부터 잰다.
	ZoneMoveElapsed = bPatternActive ? 0.0f : ZoneMoveElapsed + DeltaSeconds;

	if (bDashingBack)
	{
		const UAnimInstance* Anim = Boss->GetMesh()->GetAnimInstance();
		if (!Anim || !Anim->Montage_IsPlaying(ZoneDashBackMontage) || Boss->IsStaggered())
		{
			bDashingBack = false;
			Boss->SetAnimRootMotionTranslationScale(SavedRootMotionScale);
			NextDashBackAt = GetWorld()->GetTimeSeconds() + ZoneDashBackCooldown;
		}
	}

	// 패턴 도중에는 목표를 바꾸지 않는다: 끝나고 나서 다음 존으로.
	const bool bRed = TargetZone == EStalkerZone::Red;
	if (!bPatternActive && !bDashingBack && (ZonePatternsUsed >= (bRed ? RedPatternCount : GreenPatternCount)
		|| ZoneElapsed >= (bRed ? RedMaxTime : GreenMaxTime)))
	{
		SetZone(bRed ? EStalkerZone::Green : EStalkerZone::Red);
	}

	// 그린인데 너무 가까우면 걸어서 등을 보이며 물러나지 않고 대시 백으로 한 번에 빠진다.
	// 진입 대시 백을 이미 썼고 밀어내기 패턴을 쓸 수 있으면 대시 대신 그 패턴이 나간다(CanSelectPattern).
	if (!bPatternActive && !bDashingBack && !PendingPattern && IsGreenTooClose()
		&& !(bZoneDashUsed && HasReadyCloseRangePattern()))
	{
		TryZoneDashBack();
	}

	if (bShowZoneDebug)
	{
		const int32 Quota = TargetZone == EStalkerZone::Red ? RedPatternCount : GreenPatternCount;
		const float MaxTime = TargetZone == EStalkerZone::Red ? RedMaxTime : GreenMaxTime;
		const TCHAR* State = bPatternActive ? TEXT("") : bDashingBack ? TEXT("  DASH BACK")
			: CanSelectPattern() ? TEXT("") : TEXT("  MOVING");
		const FString Text = FString::Printf(TEXT("%s %d/%d  %.0fs/%.0fs  %.1fm%s"),
			TargetZone == EStalkerZone::Red ? TEXT("RED") : TEXT("GREEN"), ZonePatternsUsed, Quota, ZoneElapsed, MaxTime,
			DistanceToTarget / 100.0f, bCorneredTagOn ? TEXT("  CORNERED") : State);
		DrawDebugString(GetWorld(), Boss->GetActorLocation() + FVector(0.0f, 0.0f, 450.0f), Text, nullptr,
			TargetZone == EStalkerZone::Red ? FColor::Red : FColor::Green, 0.0f, true, 1.4f);
	}
}

bool AStalkerAIController::TryZoneDashBack()
{
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetPawn());
	UAnimInstance* Anim = Boss ? Boss->GetMesh()->GetAnimInstance() : nullptr;
	if (!Anim || !ZoneDashBackMontage || GetWorld()->GetTimeSeconds() < NextDashBackAt || Boss->IsStaggered()
		|| !Boss->GetCharacterMovement()->IsMovingOnGround() || FMath::Abs(AngleToTarget) > ZoneDashBackMaxAngle
		|| Anim->IsAnyMontagePlaying())
	{
		return false;
	}
	// 끝났을 때 타겟이 그린 가운데에 오도록, 필요한 거리만큼만 물러나게 루트 모션 배율을 맞춘다.
	const float Authored = Boss->GetMesh()->GetComponentTransform().TransformVector(ZoneDashBackMontage
		->ExtractRootMotionFromTrackRange(0.0f, ZoneDashBackMontage->GetPlayLength(), FAnimExtractContext()).GetTranslation()).Size2D();
	const float Needed = (GreenRange.X + GreenRange.Y) * 0.5f - DistanceToTarget;
	if (Authored < 1.0f || Needed <= 0.0f) { return false; }
	// 지금 몸 방향 그대로 뒤로 빠진다(타겟 쪽으로 순간 회전하면 텔레포트처럼 보인다, user 2026-12-07).
	// 타겟이 비스듬하면 뒤로 간 만큼 거리가 덜 벌어지므로 그만큼 더 민다. 정면 맞추기는 대시 뒤 평소 회전이 걸으며 한다.
	const FVector ToTarget = (TargetActor->GetActorLocation() - Boss->GetActorLocation()).GetSafeNormal2D();
	const FVector Back = -Boss->GetActorForwardVector().GetSafeNormal2D();
	const float Radial = FMath::Max(0.25f, static_cast<float>(FVector::DotProduct(Back, -ToTarget)));
	const float Scale = FMath::Clamp(Needed / (Authored * Radial), ZoneDashBackScaleRange.X, ZoneDashBackScaleRange.Y);
	// 뒤쪽 바닥이 없으면 대시하지 않는다(시간이 지나면 지금 거리에서 고른다).
	const FVector Location = Boss->GetActorLocation();
	if (ToTarget.IsNearlyZero() || !BossMovementSafety::GroundPath(Boss, Location,
		Location + Back * FMath::Max(ZoneDashBackClearance, Authored * Scale)))
	{
		NextDashBackAt = GetWorld()->GetTimeSeconds() + 1.0f;
		return false;
	}
	StopMovement();
	SavedRootMotionScale = Boss->GetAnimRootMotionTranslationScale();
	Boss->SetAnimRootMotionTranslationScale(Scale);
	if (Anim->Montage_Play(ZoneDashBackMontage) <= 0.0f)
	{
		Boss->SetAnimRootMotionTranslationScale(SavedRootMotionScale);
		return false;
	}
	bDashingBack = true;
	bZoneDashUsed = true;
	DecisionReason = TEXT("Zone director: dash back to green");
	return true;
}

void AStalkerAIController::SetZone(EStalkerZone Zone)
{
	TargetZone = Zone;
	ZonePatternsUsed = 0;
	ZoneElapsed = 0.0f;
	ZoneMoveElapsed = 0.0f;
	bZoneDashUsed = false;
	// 이전 존 거리에서 예약된 패턴은 버리고, 새 존 거리로 움직인 뒤 다시 고른다.
	ClearPendingPattern();
	DecisionReason = Zone == EStalkerZone::Red ? TEXT("Zone director: red") : TEXT("Zone director: green");
}
