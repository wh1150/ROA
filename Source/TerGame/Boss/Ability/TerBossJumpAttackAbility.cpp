#include "Boss/Ability/TerBossJumpAttackAbility.h"

#include "Boss/TerBossAIController.h"
#include "Engine/World.h"
#include "Boss/TerBossBaseCharacter.h"
#include "Boss/TerBossGameplayTags.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "MotionWarpingComponent.h"
#include "TimerManager.h"
#include "Boss/TerBossMovementSafety.h"
#include "Boss/TerBossJumpWarpModifier.h"
#include "Boss/TerBossAnimNotifyState.h"
#include "Animation/AnimMontage.h"
#include "AnimNotifyState_MotionWarping.h"
#include "Components/SkeletalMeshComponent.h"
#include "AbilitySystemComponent.h"
#include "GameplayCueNotify_Static.h"

DEFINE_LOG_CATEGORY_STATIC(LogBossJumpSafety, Log, All);

bool UBossJumpAttackAbility::CanAttackFrom(const ABossBaseCharacter* Boss, const AActor* Target,
	const UBossPatternData* Pattern, const FVector& Start) const
{
	FVector Landing;
	return Super::CanAttackFrom(Boss, Target, Pattern, Start) && FindSafeLanding(Boss, Target, Start, Landing);
}

void UBossJumpAttackAbility::UpdateMovementSafety(float DeltaSeconds)
{
	Super::UpdateMovementSafety(DeltaSeconds);
	const ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	if (!IsActive() || !bAirborne || !Boss) { return; }
	const FVector Location = Boss->GetActorLocation();
	AirBlockedTime = FVector::DistSquared(Location, LastAirLocation) < 1.0f ? AirBlockedTime + DeltaSeconds : 0.0f;
	AirBlockedFrames = AirBlockedTime > 0.0f ? AirBlockedFrames + 1 : 0;
	LastAirLocation = Location;
	if (AirBlockedFrames >= 2 && AirBlockedTime >= 0.2f) { FailSpatialMovement(TEXT("Jump blocked in flight: falling to ground")); }
}

bool UBossJumpAttackAbility::FindSafeLanding(const ABossBaseCharacter* Boss, const AActor* Target,
	const FVector& Start, FVector& Landing) const
{
	if (!Boss || !IsValid(Target) || !AttackMontage) { return false; }
	const FVector Desired = ComputeLandingLocation(Start, Target->GetActorLocation(), LandingOffset);
	const UCharacterMovementComponent* Movement = Boss->GetCharacterMovement();
	if (!BossMovementSafety::GroundLocation(Boss, Desired, Landing)
		|| FMath::Abs(Landing.Z - Start.Z) > Movement->MaxStepHeight)
	{
		UE_LOG(LogBossJumpSafety, Verbose, TEXT("Invalid jump landing: %s"), *Desired.ToString());
		return false;
	}
	float WarpStart = -1.0f;
	float WarpEnd = -1.0f;
	float FlightStart = -1.0f;
	float FlightEnd = -1.0f;
	for (const FAnimNotifyEvent& Event : AttackMontage->Notifies)
	{
		if (const UAnimNotifyState_MotionWarping* Warp = Cast<UAnimNotifyState_MotionWarping>(Event.NotifyStateClass))
		{
			const UBossJumpWarpModifier* Modifier = Cast<UBossJumpWarpModifier>(Warp->RootMotionModifier);
			if (Modifier && Modifier->WarpTargetName == WarpTargetName)
			{
				WarpStart = Event.GetTriggerTime();
				WarpEnd = Event.GetEndTriggerTime();
			}
		}
		if (const UBossAnimNotifyState* State = Cast<UBossAnimNotifyState>(Event.NotifyStateClass);
			State && State->BeginEventTag == BossGameplayTags::Event_Flight_Begin)
		{
			FlightStart = Event.GetTriggerTime();
			FlightEnd = Event.GetEndTriggerTime();
		}
	}
	if (WarpStart < 0.0f || WarpEnd <= WarpStart || FlightStart < 0.0f || FlightEnd + 0.001f < WarpEnd) { return false; }
	const FRotator Facing(0.0f, (Target->GetActorLocation() - Start).Rotation().Yaw, 0.0f);
	FTransform Actor(Facing, Start, Boss->GetActorScale3D());
	float Time = 0.0f;
	while (Time < FlightEnd - UE_SMALL_NUMBER)
	{
		float NextTime = FMath::Min(Time + 1.0f / 60.0f, FlightEnd);
		for (const float Boundary : { FlightStart, WarpStart, WarpEnd })
		{
			if (Boundary > Time + UE_SMALL_NUMBER) { NextTime = FMath::Min(NextTime, Boundary); }
		}
		FTransform Root = AttackMontage->ExtractRootMotionFromTrackRange(Time, NextTime, FAnimExtractContext(Time, true));
		const FTransform Mesh = Boss->GetMesh()->GetRelativeTransform() * Actor;
		if (Time >= WarpStart - UE_SMALL_NUMBER && Time < WarpEnd)
		{
			const FVector Remaining = AttackMontage->ExtractRootMotionFromTrackRange(Time, WarpEnd,
				FAnimExtractContext(Time, true)).GetTranslation();
			Root.SetTranslation(UBossJumpWarpModifier::WarpTranslation(Root.GetTranslation(), Remaining,
				Mesh.InverseTransformPosition(Landing)));
		}
		const FTransform ComponentToActor = Actor.GetRelativeTransform(Mesh);
		FTransform Next = ComponentToActor * (Root * Mesh);
		// CharacterMovement는 메시 변환의 회전을 Actor에 그대로 대입하지 않고
		// 월드 공간의 Root Motion 회전 차이만 적용한다.
		const FQuat WorldRotation = Mesh.GetRotation() * Root.GetRotation() * Mesh.GetRotation().Inverse();
		Next.SetRotation((WorldRotation * Actor.GetRotation()).GetNormalized());
		if (Time < FlightStart) { Next.SetTranslation(FVector(Next.GetLocation().X, Next.GetLocation().Y, Start.Z)); }
		else
		{
			FVector Location = Next.GetLocation();
			Location.Z = Actor.GetLocation().Z + (Location.Z - Actor.GetLocation().Z) * FMath::Max(0.0f, JumpHeightScale);
			Next.SetTranslation(Location);
		}
		FHitResult Hit;
		if (!BossMovementSafety::ClearSegment(Boss, Actor.GetLocation(), Next.GetLocation(), &Hit))
		{
			// 높은 착지 바닥은 원본 수직 궤적이 끝나기 전에 닿는다. 목표 근처의 정상 착지만 허용한다.
			if (!Hit.bStartPenetrating && Time >= WarpStart && Next.GetLocation().Z < Actor.GetLocation().Z
				&& Movement->IsWalkable(Hit) && FVector::Dist2D(Hit.Location, Landing) < 50.0f
				&& FMath::Abs(Hit.Location.Z - Landing.Z) < 10.0f) { return true; }
			UE_LOG(LogBossJumpSafety, Verbose, TEXT("Jump blocked at %.3f: %s -> %s"), Time,
				*Actor.GetLocation().ToString(), *Next.GetLocation().ToString());
			return false;
		}
		Actor = Next;
		Time = NextTime;
	}
	// Warp가 수직 이동을 바꾸지 않으므로 지면까지 남은 착지 경로도 확인한다.
	if (FVector::Dist2D(Actor.GetLocation(), Landing) >= 50.0f) { return false; }
	// 낮은 착지 바닥은 Flight.End 이후 Falling으로 내려가므로 그 수직 구간도 검사한다.
	return BossMovementSafety::ClearSegment(Boss, Actor.GetLocation(), Landing);
}

FVector UBossJumpAttackAbility::ComputeLandingLocation(const FVector& BossLocation, const FVector& TargetLocation, float Offset)
{
	// 보스와 타겟 사이 수평 거리 구하고 Offset 이하면 보스 현재 위치 그대로 반환.
	const FVector Delta = TargetLocation - BossLocation;
	const float Distance = Delta.Size2D();
	if (Distance <= Offset)
	{
		return BossLocation;
	}
	
	// Offset 보다 멀면 타겟보다 Offset 만큼 앞 지점 반환(착지 시 공격 모션에서 내리치는 주먹 위치가 플레이어와 맞게 하기 위함)
	const FVector Landing = TargetLocation - Delta.GetSafeNormal2D() * Offset;
	return FVector(Landing.X, Landing.Y, BossLocation.Z);
}

void UBossJumpAttackAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	bLandingCuePlayed = false;
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
	if (!IsActive())
	{
		return;
	}
	// Commit 전까지 타겟을 따라 착지 지점을 갱신한다. Warp 구간은 매 Root Motion 갱신 때 이 값을 읽는다.
	UpdateWarpTarget();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(TrackTimer, this, &ThisClass::UpdateWarpTarget, 1.0f / 30.0f, true);
	}
}

void UBossJumpAttackAbility::HandleBossEvent(const FGameplayEventData& EventData)
{
	// 도약 시작
	if (EventData.EventTag == BossGameplayTags::Event_Commit)
	{
		if (AttackPhase != EBossAttackPhase::Preparation && AttackPhase != EBossAttackPhase::Recovery) { LockLandingTarget(); }
	}
	// 이동 모드를 Flying으로 전환(Walking 모드는 Root Motion의 위아래 이동을 버려서 점프가 안됨)
	else if (EventData.EventTag == BossGameplayTags::Event_Flight_Begin
		&& AttackPhase != EBossAttackPhase::Preparation && AttackPhase != EBossAttackPhase::Recovery)
	{
		// Commit이 늦거나 누락되어도 이륙 시 착지 목표를 한 번만 확정한다.
		LockLandingTarget();
		if (IsActive()) { SetAirborne(true); }
	}
	// 이동 모드를 Falling으로 전환. CharacterMovement가 바닥을 찾아 바로 Walking이 된다.
	else if (EventData.EventTag == BossGameplayTags::Event_Flight_End)
	{
		SetAirborne(false);
	}
}

bool UBossJumpAttackAbility::CanTrackAttackTarget() const
{
	return !bLandingCommitted && Super::CanTrackAttackTarget();
}

void UBossJumpAttackAbility::LockLandingTarget()
{
	if (!bLandingCommitted)
	{
		const ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
		const ABossAIController* AI = Boss ? Cast<ABossAIController>(Boss->GetController()) : nullptr;
		FVector Landing;
		if (!AI || !FindSafeLanding(Boss, AI->TargetActor, Boss->GetActorLocation(), Landing))
		{
			FailSpatialMovement(TEXT("Jump trajectory or landing changed before commit"));
			return;
		}
		UpdateWarpTarget();
		bLandingCommitted = true;
	}
	LockAttackDirection();
	if (UWorld* World = GetWorld()) { World->GetTimerManager().ClearTimer(TrackTimer); }
}

void UBossJumpAttackAbility::UpdateWarpTarget() const
{
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	const ABossAIController* AI = Boss ? Cast<ABossAIController>(Boss->GetController()) : nullptr;
	if (!Boss || !Boss->MotionWarping || !AI || !IsValid(AI->TargetActor))
	{
		// 타겟이 없으면 Warp Target을 두지 않는다. Montage에 구운 기본 거리로 이동한다.
		return;
	}
	if (bLandingCommitted) { return; }
	const FVector Landing = ComputeLandingLocation(Boss->GetActorLocation(), AI->TargetActor->GetActorLocation(), LandingOffset);
	
	// MotionWarping 컴포넌트에 WarpTargetName 라는 이름으로 목표 지점을 등록한다.
	Boss->MotionWarping->AddOrUpdateWarpTargetFromLocation(WarpTargetName, Landing);
}

void UBossJumpAttackAbility::SetAirborne(bool bInAirborne)
{
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	if (!Boss || bAirborne == bInAirborne)
	{
		return;
	}
	bAirborne = bInAirborne;
	LastAirLocation = Boss->GetActorLocation();
	AirBlockedTime = 0.0f;
	AirBlockedFrames = 0;
	UCharacterMovementComponent* Movement = Boss->GetCharacterMovement();
	if (bAirborne)
	{
		Boss->LandedDelegate.AddUniqueDynamic(this, &ThisClass::OnJumpLanded);
		PreviousRootMotionPostConvert = Movement->ProcessRootMotionPostConvertToWorld;
		Movement->ProcessRootMotionPostConvertToWorld.BindUObject(this, &ThisClass::ScaleJumpRootMotion);
	}
	else
	{
		if (Movement->ProcessRootMotionPostConvertToWorld.IsBoundToObject(this))
		{
			Movement->ProcessRootMotionPostConvertToWorld = PreviousRootMotionPostConvert;
		}
		PreviousRootMotionPostConvert.Unbind();
	}
	// Walking은 Root Motion의 수직 이동을 버린다. 착지 후에는 Falling으로 바닥을 다시 찾는다.
	Movement->SetMovementMode(bAirborne ? MOVE_Flying : MOVE_Falling);
}

FTransform UBossJumpAttackAbility::ScaleJumpRootMotion(const FTransform& RootMotion,
	UCharacterMovementComponent* Movement, float DeltaSeconds)
{
	FTransform Result = PreviousRootMotionPostConvert.IsBound()
		? PreviousRootMotionPostConvert.Execute(RootMotion, Movement, DeltaSeconds) : RootMotion;
	FVector Translation = Result.GetTranslation();
	Translation.Z *= FMath::Max(0.0f, JumpHeightScale);
	Result.SetTranslation(Translation);
	return Result;
}

void UBossJumpAttackAbility::OnJumpLanded(const FHitResult& Hit)
{
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	if (!IsActive() || !Boss || !Boss->HasAuthority() || Boss->IsDead() || Boss->IsStaggered()
		|| bAirborne || !bLandingCommitted || bLandingCuePlayed || !LandingCueClass) { return; }
	bLandingCuePlayed = true;
	FGameplayCueParameters Parameters;
	Parameters.Location = Boss->GetMesh()->GetComponentLocation();
	Parameters.Normal = Boss->GetMesh()->GetForwardVector();
	Parameters.TargetAttachComponent = Boss->GetMesh();
	const UGameplayCueNotify_Static* Cue = LandingCueClass->GetDefaultObject<UGameplayCueNotify_Static>();
	GetAbilitySystemComponentFromActorInfo()->ExecuteGameplayCue(Cue->GameplayCueTag, Parameters);
}

void UBossJumpAttackAbility::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (IsActive())
	{
		if (ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo()))
		{
			Boss->LandedDelegate.RemoveDynamic(this, &ThisClass::OnJumpLanded);
		}
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(TrackTimer);
		}
		// 공중에서 경직/사망으로 취소되어도 비행 상태로 남지 않게 한다.
		SetAirborne(false);
		if (ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo()); Boss && Boss->MotionWarping)
		{
			Boss->MotionWarping->RemoveWarpTarget(WarpTargetName);
		}
	}
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
	bLandingCommitted = false;
}
