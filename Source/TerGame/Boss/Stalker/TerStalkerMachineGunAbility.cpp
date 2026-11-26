#include "Boss/Stalker/TerStalkerMachineGunAbility.h"

#include "AbilitySystemComponent.h"
#include "Boss/TerBossAIController.h"
#include "Boss/TerBossBaseCharacter.h"
#include "Boss/TerBossGameplayTags.h"
#include "Boss/TerBossGunComponent.h"
#include "Boss/TerBossMovementSafety.h"
#include "Boss/TerBossPatternData.h"
#include "GameFramework/Actor.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"
#include "TimerManager.h"

void UStalkerMachineGunAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	MovementDirection = FVector(0.0f, FMath::RandBool() ? 1.0f : -1.0f, 0.0f);
	LastStrafeSide = 0.0f;
	const AActor* Avatar = ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr;
	const FGameplayAbilitySpec* Spec = ActorInfo && ActorInfo->AbilitySystemComponent.IsValid()
		? ActorInfo->AbilitySystemComponent->FindAbilitySpecFromHandle(Handle) : nullptr;
	const UBossPatternData* Pattern = Spec ? Cast<UBossPatternData>(Spec->SourceObject.Get()) : nullptr;
	if (UBossGunComponent* Gun = Avatar ? Avatar->FindComponentByClass<UBossGunComponent>() : nullptr)
	{
		if (Pattern) { Gun->SetDamageOverride(Pattern->Damage, Pattern->PoiseDamage); }
		Gun->SetSweepMirror(bRandomSweepSide && FMath::RandBool());
		Gun->SetStitchTurnSpeed(StitchTurnSpeed);
	}
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
}

void UStalkerMachineGunAbility::EndAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility, bool bWasCancelled)
{
	StopStrafe();
	const AActor* Avatar = ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr;
	if (UBossGunComponent* Gun = Avatar ? Avatar->FindComponentByClass<UBossGunComponent>() : nullptr)
	{
		Gun->StopFiring();
		Gun->SetDamageOverride(-1.0f, -1.0f);
		Gun->SetSweepMirror(false);
	}
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UStalkerMachineGunAbility::HandleBossEvent(const FGameplayEventData& EventData)
{
	Super::HandleBossEvent(EventData);
	if (!bStrafeWhileFiring) { return; }
	if (EventData.EventTag == BossGameplayTags::Event_Movement_Begin) { StartStrafe(); }
	else if (EventData.EventTag == BossGameplayTags::Event_Movement_End || EventData.EventTag == BossGameplayTags::Event_Recovery)
	{
		StopStrafe();
	}
}

void UStalkerMachineGunAbility::StartStrafe()
{
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	const ABossAIController* AI = Boss ? Cast<ABossAIController>(Boss->GetController()) : nullptr;
	if (bStrafing || !Boss || !AI || !IsValid(AI->TargetActor) || StrafeSpeed <= 0.0f) { return; }
	UCharacterMovementComponent* Movement = Boss->GetCharacterMovement();
	// 몸통 방향은 아래 틱에서 직접 정한다(이동 방향으로 돌지 않게).
	bStrafeSavedOrient = Movement->bOrientRotationToMovement;
	bStrafeSavedDesiredRotation = Movement->bUseControllerDesiredRotation;
	bStrafeSavedControllerYaw = Boss->bUseControllerRotationYaw;
	Movement->bOrientRotationToMovement = false;
	Movement->bUseControllerDesiredRotation = false;
	Boss->bUseControllerRotationYaw = false;

	TSharedPtr<FRootMotionSource_ConstantForce> Source = MakeShared<FRootMotionSource_ConstantForce>();
	Source->InstanceName = TEXT("StalkerMachineGunStrafe");
	Source->AccumulateMode = ERootMotionAccumulateMode::Override;
	Source->Priority = 5;
	Source->Force = FVector::ZeroVector;
	Source->Duration = -1.0f;
	Source->FinishVelocityParams.Mode = ERootMotionFinishVelocityMode::SetVelocity;
	Source->FinishVelocityParams.SetVelocity = FVector::ZeroVector;
	Source->Settings.SetFlag(ERootMotionSourceSettingsFlags::IgnoreZAccumulate);
	StrafeRootMotionID = Movement->ApplyRootMotionSource(Source);
	StrafeVelocity = FVector::ZeroVector;
	bStrafing = true;
	PickStrafeDirection(Boss, AI->TargetActor);
	const int32 Serial = ++StrafeSerial;
	Boss->GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateUObject(this, &ThisClass::TickStrafe, Serial));
}

void UStalkerMachineGunAbility::StopStrafe()
{
	if (!bStrafing) { return; }
	bStrafing = false;
	++StrafeSerial;
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	if (!Boss) { return; }
	UCharacterMovementComponent* Movement = Boss->GetCharacterMovement();
	Movement->RemoveRootMotionSourceByID(StrafeRootMotionID);
	StrafeRootMotionID = 0;
	Movement->StopMovementImmediately();
	Movement->bOrientRotationToMovement = bStrafeSavedOrient;
	Movement->bUseControllerDesiredRotation = bStrafeSavedDesiredRotation;
	Boss->bUseControllerRotationYaw = bStrafeSavedControllerYaw;
}

void UStalkerMachineGunAbility::PickStrafeDirection(const ABossBaseCharacter* Boss, const AActor* Target)
{
	const FVector Location = Boss->GetActorLocation();
	const FVector ToBoss = (Location - Target->GetActorLocation()).GetSafeNormal2D();
	const float Distance = FVector::Dist2D(Location, Target->GetActorLocation());
	const FVector Side = FVector::CrossProduct(FVector::UpVector, ToBoss);
	// +1 물러남, -1 다가감, 0 옆으로만
	const float Radial = Distance < StrafeDistanceRange.X ? 1.0f : Distance > StrafeDistanceRange.Y ? -1.0f : 0.0f;
	const float RadialPart = Radial != 0.0f ? StrafeRadialWeight : 0.0f;
	const float SidePart = FMath::Sqrt(FMath::Max(0.0f, 1.0f - RadialPart * RadialPart));
	const float Duration = FMath::FRandRange(StrafePickInterval.X, FMath::Max(StrafePickInterval.X, StrafePickInterval.Y));
	// 대개 지난번 반대쪽(같은 방향이 이어지지 않게), 가끔 같은 쪽. 막혔으면 다른 쪽, 둘 다 막히면 앞/뒤만, 그것도 막히면 제자리.
	const float First = LastStrafeSide == 0.0f ? (FMath::RandBool() ? 1.0f : -1.0f)
		: (FMath::FRand() < 0.75f ? -LastStrafeSide : LastStrafeSide);
	StrafeDirection = FVector::ZeroVector;
	for (const float Sign : {First, -First})
	{
		const FVector Candidate = (Side * (Sign * SidePart) + ToBoss * (Radial * RadialPart)).GetSafeNormal2D();
		if (BossMovementSafety::GroundPath(Boss, Location, Location + Candidate * StrafeSpeed * Duration))
		{
			StrafeDirection = Candidate;
			LastStrafeSide = Sign;
			break;
		}
	}
	if (StrafeDirection.IsNearlyZero() && Radial != 0.0f
		&& BossMovementSafety::GroundPath(Boss, Location, Location + ToBoss * (Radial * StrafeSpeed * Duration)))
	{
		StrafeDirection = ToBoss * Radial;
	}
	StrafePickTimer = Duration;
}

void UStalkerMachineGunAbility::TickStrafe(int32 Serial)
{
	if (!bStrafing || Serial != StrafeSerial || !IsActive()) { return; }
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	const ABossAIController* AI = Boss ? Cast<ABossAIController>(Boss->GetController()) : nullptr;
	if (!Boss || !AI || !IsValid(AI->TargetActor) || Boss->IsDead() || Boss->IsStaggered())
	{
		StopStrafe();
		return;
	}
	const float DeltaSeconds = Boss->GetWorld()->GetDeltaSeconds();
	// 이동 방향과 상관없이 몸통은 항상 플레이어를 바라본다.
	const FVector ToTarget = AI->TargetActor->GetActorLocation() - Boss->GetActorLocation();
	FRotator Rotation = Boss->GetActorRotation();
	Rotation.Yaw = FMath::FixedTurn(Rotation.Yaw, ToTarget.Rotation().Yaw, StrafeFaceTurnSpeed * DeltaSeconds);
	Boss->SetActorRotation(Rotation);

	StrafePickTimer -= DeltaSeconds;
	if (StrafePickTimer <= 0.0f) { PickStrafeDirection(Boss, AI->TargetActor); }
	StrafeVelocity = FMath::VInterpConstantTo(StrafeVelocity, StrafeDirection * StrafeSpeed, DeltaSeconds,
		StrafeSpeed / StrafeAccelTime);
	UCharacterMovementComponent* Movement = Boss->GetCharacterMovement();
	if (const TSharedPtr<FRootMotionSource> Source = Movement->GetRootMotionSourceByID(StrafeRootMotionID))
	{
		static_cast<FRootMotionSource_ConstantForce*>(Source.Get())->Force = StrafeVelocity;
	}
	Boss->GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateUObject(this, &ThisClass::TickStrafe, Serial));
}
