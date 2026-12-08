#include "Character/SilkTrap/TerSilkTrapBouncingBetty.h"
#include "Character/TerMuleCarrier.h"
#include "AbilitySystemGlobals.h"

#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "AI/Combat/TerAIHurtboxComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/OverlapResult.h"
#include "Curves/CurveFloat.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Physics/TerPhysics.h"
#include "Suget/Scan/TerScannableComponent.h"
#include "TimerManager.h"

ATerSilkTrapBouncingBetty::ATerSilkTrapBouncingBetty(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	ExplosionHitId = TEXT("SilkTrapBouncingBetty");
	ScannableComponent = CreateDefaultSubobject<UTerScannableComponent>(TEXT("ScannableComponent"));
	ScannableComponent->SetMaxScanDistance(5000.0f);
	ScannableComponent->SetScannableInfo(NSLOCTEXT("TerEnemy", "BouncingBettyScanName", "Bouncing Betty"), FText::GetEmpty());
	ScannableComponent->SetMarkerColor(FLinearColor(1.0f, 0.08f, 0.05f));
	ScannableComponent->SetOutlineColor(ScannableComponent->GetMarkerColor());
	// 쳐낸 베티가 적(워커·뮬)에게 주는 폭발 피해. 장갑이 있으면 장갑 피해 감소를 받는다.
	EnemyExplosionDamage = 2000.0f;
	KnockFuseTime = 10.0f;
	BellyWarningLED = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BellyWarningLED"));
	BellyWarningLED->SetupAttachment(GetMesh(), TEXT("body"));
	BellyWarningLED->SetRelativeLocation(FVector(0.0, 14.0, 0.0));
	BellyWarningLED->SetRelativeScale3D(FVector(0.05f));
	BellyWarningLED->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BellyWarningLED->SetGenerateOverlapEvents(false);
	BellyWarningLED->SetCanEverAffectNavigation(false);
	BellyWarningLED->SetCastShadow(false);
	BellyWarningLED->SetVisibility(false);
	FRichCurve* Slide = PrimedSlideCurve.GetRichCurve();
	const FKeyHandle Start = Slide->AddKey(0.0f, 0.0f);
	const FKeyHandle End = Slide->AddKey(1.0f, 1.0f);
	Slide->SetKeyInterpMode(Start, RCIM_Cubic);
	Slide->GetKey(Start).TangentMode = RCTM_User;
	Slide->GetKey(Start).LeaveTangent = 3.0f;
	Slide->GetKey(End).TangentMode = RCTM_User;
	Slide->GetKey(End).ArriveTangent = 0.0f;
}

void ATerSilkTrapBouncingBetty::ApplyCarrierScale(const float Scale)
{
	if (Scale <= 0.0f) return;
	Super::ApplyCarrierScale(Scale);
	PrimedContactRadius *= Scale;
	// 쳐냈을 때 떨어지는 거리(ExplosionRadius * KnockDistanceScale)는 원래대로 둔다.
	KnockDistanceScale /= Scale;
}

void ATerSilkTrapBouncingBetty::BeginPlay()
{
	Super::BeginPlay();
	EnterBuried();
	if (bErrorBetty) ApplyErrorGlow();
}

void ATerSilkTrapBouncingBetty::SetErrorBetty(const bool bError)
{
	bErrorBetty = bError;
	if (bErrorBetty) ApplyErrorGlow();
	else if (ErrorGlowMID && GetMesh()->GetOverlayMaterial() == ErrorGlowMID) GetMesh()->SetOverlayMaterial(nullptr);
	// 묻힌 상태의 피격 가능 여부가 오류 여부를 따른다(사출 중에는 착지 때 다시 정해진다).
	if (GetTrapState() == ETerSilkTrapState::Buried && !IsDeployingFromCarrier()) SetHurtboxEnabled(CanBeHitWhileBuried());
}

void ATerSilkTrapBouncingBetty::ApplyErrorGlow()
{
	if (!HeatOverlayMaterial) return;
	if (!ErrorGlowMID)
	{
		// 같은 열 오버레이를 ErrorHeatLevel 단계에 멈춘다: 아주 긴 가열 시간의 그 지점에서 시작한 것으로 둔다.
		static const FName StartParameter(TEXT("HeatStartTime"));
		static const FName DurationParameter(TEXT("HeatDuration"));
		constexpr float FrozenDuration = 100000.0f;
		ErrorGlowMID = UMaterialInstanceDynamic::Create(HeatOverlayMaterial, this);
		ErrorGlowMID->SetScalarParameterValue(DurationParameter, FrozenDuration);
		ErrorGlowMID->SetScalarParameterValue(StartParameter, GetWorld()->GetTimeSeconds() - FrozenDuration * ErrorHeatLevel);
		static const FName StrengthParameter(TEXT("GlowStrength"));
		ErrorGlowMID->SetScalarParameterValue(StrengthParameter, ErrorGlowStrength);
	}
	GetMesh()->SetOverlayMaterial(ErrorGlowMID);
}

void ATerSilkTrapBouncingBetty::TickTrap(const float DeltaSeconds, APawn* Player)
{
	switch (GetTrapState())
	{
	case ETerSilkTrapState::Buried:
		if (Player && FVector::Dist2D(Player->GetActorLocation(), GetActorLocation()) <= TriggerRadius) Pop(Player);
		break;

	case ETerSilkTrapState::Airborne:
		if (bKnocked)
		{
			if (IsPrimedForCarrier() && !bSlideContactPending && HasAuthority())
			{
				const bool bWasSliding = bSliding;
				const FVector PreviousBody = GetPrimedLocation();
				if (bWasSliding) TickPrimedSlide(DeltaSeconds);
				const FVector Body = GetPrimedLocation();
				CarrierCandidates.Reset();
				FCollisionQueryParams Params(SCENE_QUERY_STAT(BettyPrimedCarrier), false, this);
				GetWorld()->OverlapMultiByObjectType(CarrierCandidates, (PreviousBody + Body) * 0.5, FQuat::Identity,
					FCollisionObjectQueryParams(TerObjectType::Enemy), FCollisionShape::MakeSphere(1000.0f + FVector::Dist(PreviousBody, Body) * 0.5f), Params);
				for (const FOverlapResult& Candidate : CarrierCandidates)
					if (ATerMuleCarrier* Mule = Cast<ATerMuleCarrier>(Candidate.GetActor()); Mule
						&& (bWasSliding ? Mule->TryHitSlidingBetty(this, PreviousBody, Body) : Mule->TryCrushPrimedBetty(this))) break;
				// 밀려가던 오류 베티는 다른 몬스터에 닿아도 터진다.
				if (bWasSliding && bErrorBetty && IsPrimedForCarrier() && !bSlideContactPending && TryDetonateOnMonster(Body)) return;
				CarrierCandidates.Reset();
				if (bWasSliding && !bSliding && !bSlideContactPending && IsPrimedForCarrier()) ClearSlideHeat();
			}
		}
		else if (PopCurve)
		{
			TickPopCurve(DeltaSeconds);
		}
		else if (GetVelocity().Z < 0.0f && GetActorLocation().Z <= ExplodeZ)
		{
			Explode(true, false);
		}
		break;

	default:
		break;
	}
}

void ATerSilkTrapBouncingBetty::Pop(const APawn* Player)
{
	LeaveBuried(ETerSilkTrapState::Airborne);

	// 최고점 = 플레이어 발 + 키 * 배율. 폭발 높이는 튀어 오르는 순간의 플레이어 높이로 고정한다.
	const float PlayerHeight = GetCharacterHeight(Player);
	const float PlayerCenterZ = Player->GetActorLocation().Z;
	const float ApexZ = PlayerCenterZ - PlayerHeight * 0.5f + PlayerHeight * PopHeightScale;
	ExplodeZ = PlayerCenterZ + PlayerHeight * 0.5f * ExplodeHeightRatio;

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	const float Rise = FMath::Max(ApexZ - GetActorLocation().Z, 50.0f);
	PopStartZ = GetActorLocation().Z;
	if (PopCurve)
	{
		// 커브가 높이를 정한다. 중력을 쓰지 않도록 이동 컴포넌트를 끈다.
		PopRise = Rise;
		PopElapsed = 0.0f;
		Movement->StopMovementImmediately();
		Movement->DisableMovement();
	}
	else
	{
		const float Gravity = FMath::Abs(Movement->GetGravityZ());
		Movement->SetMovementMode(MOVE_Falling);
		LaunchCharacter(FVector(0.0, 0.0, FMath::Sqrt(2.0f * Gravity * Rise)), true, true);
	}

	PlayAnim(PopAnim, false, PopPlayRate);
	if (PopAnim && AirLoopAnim)
	{
		GetWorldTimerManager().SetTimer(AirLoopTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			PlayAnim(AirLoopAnim, true);
		}), PopAnim->GetPlayLength() / PopPlayRate, false);
	}
}

bool ATerSilkTrapBouncingBetty::HandleCombatHit(const FVector& HitDirection, AActor* Attacker)
{
	if (IsPrimedForCarrier())
	{
		if (bSlideContactPending) return false;
		// 때린 캐릭터가 바라보는 방향으로 민다. 근접 공격 판정의 방향은 캐릭터→베티 위치라 옆에서 치면 엉뚱해진다.
		// 캐릭터가 아닌 공격(검기 등)은 판정 방향을 그대로 쓴다.
		const APawn* Pusher = Cast<APawn>(Attacker);
		SlideDirection = (Pusher ? Pusher->GetActorForwardVector() : HitDirection).GetSafeNormal2D();
		if (SlideDirection.IsNearlyZero()) return false;
		SlideElapsed = SlideProgress = 0.0f;
		bSliding = true;
		// 사출구에 걸려 뒤집혀 떨어진 오류 베티는 처음 밀 때부터 퓨즈가 돈다.
		if (!bOverturnedFuseStarted) StartOverturnedFuse();
		AimPrimedSlide();
		GetCharacterMovement()->StopMovementImmediately();
		PrimaryActorTick.UpdateTickIntervalAndCoolDown(0.0f);
		return true;
	}
	const bool bWasBuried = GetTrapState() == ETerSilkTrapState::Buried;
	if (bKnocked || (!bWasBuried && GetTrapState() != ETerSilkTrapState::Airborne)) return false;
	if (bWasBuried)
	{
		PopStartZ = GetActorLocation().Z;
		LeaveBuried(ETerSilkTrapState::Airborne);
	}

	bKnocked = true;
	// The stomp uses the animated body position, even while this short-lived warning is off camera.
	GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	GetWorldTimerManager().ClearTimer(AirLoopTimer);

	// 날아가는 방향은 때린 캐릭터가 바라보는 방향이다.
	FVector Dir = Attacker ? Attacker->GetActorForwardVector().GetSafeNormal2D() : FVector::ZeroVector;
	if (Dir.IsNearlyZero()) Dir = HitDirection;

	// 떨어질 지점: 때린 캐릭터에서 그 방향으로 폭발 반경의 KnockDistanceScale배 떨어진 바닥.
	// 애니메이션이 몸통을 KnockAnimTravel만큼 더 굴리므로 액터는 그만큼 덜 날린다. 단, 지금 위치보다 앞쪽이어야 한다.
	const FVector Start = GetActorLocation();
	const FVector Origin = Attacker ? Attacker->GetActorLocation() : Start;
	const float AheadDistance = FVector::DotProduct(Start - Origin, Dir) + 50.0f;
	const float AimDistance = FMath::Max(ExplosionRadius * KnockDistanceScale - KnockAnimTravel, AheadDistance);
	FVector Target = Origin + Dir * AimDistance;
	Target.Z = PopStartZ;
	FHitResult Floor;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerSilkTrapKnockFloor), false, this);
	if (Attacker) Params.AddIgnoredActor(Attacker);
	if (GetWorld()->LineTraceSingleByChannel(Floor, FVector(Target.X, Target.Y, Start.Z + 100.0f),
		FVector(Target.X, Target.Y, Start.Z - 2000.0f), ECC_Visibility, Params))
	{
		Target.Z = Floor.ImpactPoint.Z + GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	}

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	// 중력을 먼저 바꿔야 아래 포물선 계산(GetGravityZ)이 같은 중력으로 목표 지점에 떨어진다.
	Movement->GravityScale = KnockGravityScale;
	FVector Velocity;
	if (!UGameplayStatics::SuggestProjectileVelocity_CustomArc(this, Velocity, Start, Target, Movement->GetGravityZ(), KnockArc))
	{
		Velocity = Dir * 600.0f + FVector(0.0, 0.0, 300.0);
	}

	// 뒤로 넘어지는 애니메이션이 자연스럽게 보이도록 때린 쪽을 바라보며 날아간다.
	Movement->bOrientRotationToMovement = false;
	SetActorRotation(FRotator(0.0, (-Dir).Rotation().Yaw, 0.0));
	Movement->StopMovementImmediately();
	Movement->SetMovementMode(MOVE_Falling);
	LaunchCharacter(Velocity, true, true);

	// 몸통이 뒤집혀 바닥에 닿는 애니메이션 시점이 실제 착지와 맞도록 재생 속도를 정한다.
	const double HorizontalSpeed = Velocity.Size2D();
	const float FlightTime = HorizontalSpeed > UE_KINDA_SMALL_NUMBER ? FVector::Dist2D(Start, Target) / HorizontalSpeed : 0.0f;
	const float KnockPlayRate = FlightTime > 0.0f ? FMath::Clamp(KnockAnimLandTime / FlightTime, 0.25f, 4.0f) : 1.0f;
	PlayAnim(KnockAnim, false, KnockPlayRate);
	return true;
}

void ATerSilkTrapBouncingBetty::AimPrimedSlide()
{
	const FVector Body = GetPrimedLocation();
	const FVector OriginalDirection = SlideDirection;
	const double AimConeDot = FMath::Cos(FMath::DegreesToRadians(FMath::Clamp(static_cast<double>(PrimedSlideAimHalfAngle), 0.0, 90.0)));
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BettySlideAim), false, this);
	CarrierCandidates.Reset();
	GetWorld()->OverlapMultiByObjectType(CarrierCandidates, Body, FQuat::Identity,
		FCollisionObjectQueryParams(TerObjectType::Enemy), FCollisionShape::MakeSphere(PrimedSlideDistance + 500.0f), Params);
	double BestDistanceSquared = TNumericLimits<double>::Max();
	for (const FOverlapResult& Candidate : CarrierCandidates)
	{
		const ATerMuleCarrier* Mule = Cast<ATerMuleCarrier>(Candidate.GetActor());
		FVector Left, Right;
		if (!Mule || !Mule->GetBettySlideTarget(Left, Right)) continue;
		// 실제로 부딪힐 두 앞발 사이가 바라보는 방향의 원뿔 안에 있을 때만 그쪽으로 곧장 보정한다.
		const FVector ToFeet = (Left + Right) * 0.5 - Body;
		if (ToFeet.IsNearlyZero() || ToFeet.SizeSquared2D() >= BestDistanceSquared
			|| FVector::DotProduct(OriginalDirection, ToFeet.GetSafeNormal2D()) < AimConeDot) continue;
		BestDistanceSquared = ToFeet.SizeSquared2D();
		SlideDirection = ToFeet.GetSafeNormal2D();
	}
	bool bPredictsContact = false;
	for (const FOverlapResult& Candidate : CarrierCandidates)
	{
		const ATerMuleCarrier* Mule = Cast<ATerMuleCarrier>(Candidate.GetActor());
		if (Mule && Mule->IsBettySlideInReach(*this, Body, Body + SlideDirection * PrimedSlideDistance))
		{
			bPredictsContact = true;
			break;
		}
	}
	CarrierCandidates.Reset();
	if (bPredictsContact) BeginSlideHeat();
	else ClearSlideHeat();
}

void ATerSilkTrapBouncingBetty::BeginSlideHeat()
{
	if (const UMaterialInterface* Overlay = GetMesh()->GetOverlayMaterial(); Overlay && Overlay != ErrorGlowMID) return;
	SlideHeatStartTime = GetWorld()->GetTimeSeconds();
	StartKnockHeat(0.15f);
	SlideHeatOverlay = GetMesh()->GetOverlayMaterial();
}

void ATerSilkTrapBouncingBetty::ClearSlideHeat()
{
	if (SlideHeatOverlay.IsValid() && GetMesh()->GetOverlayMaterial() == SlideHeatOverlay.Get())
		GetMesh()->SetOverlayMaterial(bErrorBetty ? ErrorGlowMID.Get() : nullptr);
	SlideHeatOverlay.Reset();
}

void ATerSilkTrapBouncingBetty::DetonateSlidingContact(ATerMuleCarrier* Mule)
{
	if (bSlideContactPending) return;
	BeginSlideHeat();
	const float Delay = SlideHeatOverlay.IsValid() ? FMath::Max(0.15 - (GetWorld()->GetTimeSeconds() - SlideHeatStartTime), 0.0) : 0.0f;
	if (Delay <= UE_KINDA_SMALL_NUMBER)
	{
		DetonateIntoCarrier(Mule);
		return;
	}
	bSlideContactPending = true;
	bSliding = false;
	PrimaryActorTick.UpdateTickIntervalAndCoolDown(0.05f);
	ClearKnockFuse();
	FTimerHandle ContactTimer;
	GetWorldTimerManager().SetTimer(ContactTimer, FTimerDelegate::CreateWeakLambda(this, [this, Target = TWeakObjectPtr<ATerMuleCarrier>(Mule)]()
	{
		if (!IsPrimedForCarrier()) return;
		if (ATerMuleCarrier* Carrier = Target.Get()) DetonateIntoCarrier(Carrier);
		else DetonatePrimed();
	}), Delay, false);
}

void ATerSilkTrapBouncingBetty::DetonateIntoCarrier(ATerMuleCarrier* Mule, const int32 ContactLeg)
{
	// 부딪힌 모체에 먼저 피해를 준 뒤 터진다: 장갑 감소를 받은 HP 피해 + 장갑 33.4%.
	const FVector At = GetPrimedLocation();
	AActor* Attacker = LastAttacker.Get();
	UAbilitySystemComponent* AttackerASC = Attacker ? UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Attacker) : nullptr;
	Mule->ApplyTrapImpact(At, At, ErrorImpactDamage, ContactLeg, AttackerASC ? AttackerASC : AbilitySystem.Get(), this, true);
	DetonatePrimed();
}

void ATerSilkTrapBouncingBetty::TickPrimedSlide(const float DeltaSeconds)
{
	SlideElapsed += DeltaSeconds;
	const float Alpha = FMath::Clamp(SlideElapsed / FMath::Max(PrimedSlideDuration, 0.05f), 0.0f, 1.0f);
	const float Progress = FMath::Max(SlideProgress, FMath::Clamp(PrimedSlideCurve.GetRichCurveConst()->Eval(Alpha), 0.0f, 1.0f));
	FHitResult Hit;
	AddActorWorldOffset(SlideDirection * (PrimedSlideDistance * (Progress - SlideProgress)), true, &Hit);
	SlideProgress = Progress;
	if (Hit.bBlockingHit || Alpha >= 1.0f)
	{
		bSliding = false;
		PrimaryActorTick.UpdateTickIntervalAndCoolDown(0.05f);
	}
}

void ATerSilkTrapBouncingBetty::TickPopCurve(const float DeltaSeconds)
{
	PopElapsed += DeltaSeconds;
	float MinTime = 0.0f;
	float MaxTime = 0.0f;
	PopCurve->GetTimeRange(MinTime, MaxTime);

	const FVector Location = GetActorLocation();
	const float PrevZ = Location.Z;
	const float TargetZ = PopStartZ + PopCurve->GetFloatValue(PopElapsed) * PopRise;
	FHitResult Hit;
	SetActorLocation(FVector(Location.X, Location.Y, TargetZ), true, &Hit);
	const float NewZ = GetActorLocation().Z;

	// 내려가다 폭발 높이에 닿거나, 내려가다 바닥에 막히거나(Landed와 같음), 커브가 끝나면 폭발한다.
	if ((Hit.bBlockingHit && TargetZ < PrevZ) || (NewZ < PrevZ && NewZ <= ExplodeZ) || PopElapsed >= MaxTime)
	{
		Explode(true, false);
	}
}

void ATerSilkTrapBouncingBetty::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	if (GetTrapState() != ETerSilkTrapState::Airborne) return;
	if (bKnocked)
	{
		if (IsPrimedForCarrier()) return;
		if (!bErrorBetty)
		{
			// 정상 베티(과거 동작): 뒤집혀 떨어지자마자 주변 적만 맞히는 작은 폭발로 터진다.
			GetCharacterMovement()->StopMovementImmediately();
			StartKnockFuse();
			return;
		}
		EnterOverturned(true);
		return;
	}
	// 폭발 높이에 닿기 전에 바닥에 떨어진 경우(경사·플레이어가 높이 있음)에도 터뜨린다.
	Explode(true, false);
}

void ATerSilkTrapBouncingBetty::EnterOverturned(const bool bStartFuse)
{
	GetCharacterMovement()->StopMovementImmediately();
	bPrimedForCarrier = true;
	// Center movement collision on the visible inverted body, preserving its current world pose.
	const FTransform MeshWorld = GetMesh()->GetComponentTransform();
	const FVector Body = GetPrimedLocation();
	SetActorLocation(FVector(Body.X, Body.Y, GetActorLocation().Z));
	GetMesh()->SetWorldTransform(MeshWorld);
	// The hurtbox follows the body, but stays upright with the standing box's floor-relative height so it is just as tall.
	const double HurtboxCenterAboveActor = Hurtbox->GetComponentLocation().Z - GetActorLocation().Z;
	Hurtbox->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("body"));
	Hurtbox->SetWorldLocationAndRotation(FVector(Body.X, Body.Y, GetActorLocation().Z + HurtboxCenterAboveActor),
		FRotator(0.0, GetActorRotation().Yaw, 0.0));
	SetHurtboxEnabled(true);
	PrimaryActorTick.UpdateTickIntervalAndCoolDown(0.05f);
	if (bStartFuse) StartOverturnedFuse();
	else if (OverturnedStruggleAnim) PlayAnim(OverturnedStruggleAnim, true);
}

void ATerSilkTrapBouncingBetty::StartOverturnedFuse()
{
	if (bOverturnedFuseStarted) return;
	bOverturnedFuseStarted = true;
	const float FuseTime = FMath::Max(GetKnockFuseTime(), 0.01f);
	if (OverturnedStruggleAnim) PlayAnim(OverturnedStruggleAnim, false, OverturnedStruggleAnim->GetPlayLength() / FuseTime);
	BellyWarningLED->SetVisibility(true);
	if (UMaterialInstanceDynamic* Warning = BellyWarningLED->CreateDynamicMaterialInstance(0))
	{
		static const FName StartParameter(TEXT("FuseStartTime"));
		static const FName DurationParameter(TEXT("FuseDuration"));
		Warning->SetScalarParameterValue(StartParameter, GetWorld()->GetTimeSeconds());
		Warning->SetScalarParameterValue(DurationParameter, FuseTime);
	}
	StartKnockFuse();
}

bool ATerSilkTrapBouncingBetty::PrepareTumblePose(FTransform& OutFinalMesh, FVector& OutPivot)
{
	if (!KnockAnim) return false;
	// 넉 착지 끝(뒤집힌) 자세를 멈춰 두고, 보이는 몸통이 액터 XY에 오도록 메시를 수평으로만 옮긴 것이 최종 자세다.
	PlayAnim(KnockAnim, false, 0.0f);
	USkeletalMeshComponent* MeshComponent = GetMesh();
	MeshComponent->SetPosition(KnockAnim->GetPlayLength(), false);
	MeshComponent->TickAnimation(0.0f, false);
	MeshComponent->RefreshBoneTransforms();
	const FVector Body = GetActorTransform().InverseTransformPosition(GetPrimedLocation());
	OutFinalMesh = MeshComponent->GetRelativeTransform();
	OutFinalMesh.AddToTranslation(-FVector(Body.X, Body.Y, 0.0));
	OutPivot = FVector(0.0, 0.0, Body.Z);
	return true;
}

void ATerSilkTrapBouncingBetty::LandTumbled()
{
	// 바닥에 뒤집힌 채 떨어진 오류 베티: 쳐낸 베티처럼 뒤집힌 상태지만, 퓨즈는 처음 밀 때 시작한다.
	LeaveBuried(ETerSilkTrapState::Airborne);
	bKnocked = true;
	GetWorldTimerManager().ClearTimer(AirLoopTimer);
	GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	EnterOverturned(false);
}

bool ATerSilkTrapBouncingBetty::TryDetonateOnMonster(const FVector& Body)
{
	for (const FOverlapResult& Candidate : CarrierCandidates)
	{
		AActor* Victim = Candidate.GetActor();
		const UPrimitiveComponent* Component = Candidate.GetComponent();
		const APawn* Pawn = Cast<APawn>(Victim);
		// 실크트랩끼리는 연쇄하지 않고, 모체는 앞발 전용 경로가 맡는다.
		if (!Victim || !Component || Victim == this || Victim->IsA<ATerSilkTrap>() || Victim->IsA<ATerMuleCarrier>()
			|| !Victim->Implements<UTerDamageable>() || (Pawn && Pawn->IsPlayerControlled()) || Victim->IsActorBeingDestroyed()) continue;
		FVector Closest;
		const float Distance = Component->GetClosestPointOnCollision(Body, Closest);
		if (Distance < 0.0f || Distance > PrimedContactRadius) continue;
		bPrimedForCarrier = false;
		bSliding = false;
		CarrierCandidates.Reset();
		EnemyExplosionDamage = ErrorImpactDamage;
		Explode(false, true, &Body, KnockExplosionFX);
		return true;
	}
	return false;
}

FVector ATerSilkTrapBouncingBetty::GetPrimedLocation() const
{
	static const FName BodyBone(TEXT("body"));
	return GetMesh()->DoesSocketExist(BodyBone) ? GetMesh()->GetSocketLocation(BodyBone) : GetActorLocation();
}

void ATerSilkTrapBouncingBetty::DetonatePrimed()
{
	if (!IsPrimedForCarrier()) return;
	bPrimedForCarrier = false;
	bSliding = false;
	const FVector At = GetPrimedLocation();
	// 밟기는 모체가 공유 장갑에 한 번만 적용한다. 범위 폭발로 중복 피해나 플레이어 피해를 내지 않는다.
	Explode(false, false, &At);
}
