#include "Boss/BossDebugPatternAbility.h"

#include "Boss/BossAIController.h"
#include "Boss/BossBaseCharacter.h"
#include "Boss/BossGameplayTags.h"
#include "Boss/BossPatternData.h"
#include "AbilitySystemComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "NavigationSystem.h"

UBossDebugPatternAbility::UBossDebugPatternAbility()
{
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
	ActivationOwnedTags.AddTag(BossGameplayTags::State_Attacking);
	ActivationBlockedTags.AddTag(BossGameplayTags::State_Staggered);
	ActivationBlockedTags.AddTag(BossGameplayTags::State_Dead);
}

bool UBossDebugPatternAbility::CheckCooldown(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, FGameplayTagContainer* OptionalRelevantTags) const
{
	// Selector는 CDO에서도 CanActivateAbility를 검사하므로 실제 인스턴스의 쿨다운을 읽는다.
	const FGameplayAbilitySpec* Spec = ActorInfo && ActorInfo->AbilitySystemComponent.IsValid()
		? ActorInfo->AbilitySystemComponent->FindAbilitySpecFromHandle(Handle) : nullptr;
	const UBossDebugPatternAbility* Instance = Spec ? Cast<UBossDebugPatternAbility>(Spec->GetPrimaryInstance()) : nullptr;
	const UWorld* World = ActorInfo && ActorInfo->AvatarActor.IsValid() ? ActorInfo->AvatarActor->GetWorld() : nullptr;
	return World && (!Instance || World->GetTimeSeconds() >= Instance->NextAllowedAt)
		&& Super::CheckCooldown(Handle, ActorInfo, OptionalRelevantTags);
}

void UBossDebugPatternAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	ABossAIController* AI = Boss ? Cast<ABossAIController>(Boss->GetController()) : nullptr;
	if (!Boss || !AI || !IsValid(AI->TargetActor) || !CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	AI->StopMovement();
	Boss->SetAttackTracking(false);
	UCharacterMovementComponent* Movement = Boss->GetCharacterMovement();
	bPreviousOrientToMovement = Movement->bOrientRotationToMovement;
	bPreviousControllerDesiredRotation = Movement->bUseControllerDesiredRotation;
	bPreviousControllerYaw = Boss->bUseControllerRotationYaw;
	bPolicySaved = true;
	Movement->bOrientRotationToMovement = false;
	Movement->bUseControllerDesiredRotation = false;
	Boss->bUseControllerRotationYaw = false;
	Movement->StopMovementImmediately();

	TravelDirection = Boss->GetActorForwardVector();
	RemainingTravel = FMath::Max(0.0f, TravelDistance);
	if (MovementType == EBossDebugMovement::Sprint)
	{
		const FVector Offset = AI->TargetActor->GetActorLocation() - Boss->GetActorLocation();
		TravelDirection = Offset.GetSafeNormal2D();
		RemainingTravel = FMath::Min(RemainingTravel, FMath::Max(0.0f, Offset.Size2D() - 350.0f));
	}
	TravelSpeed = RemainingTravel / FMath::Max(0.02f, ActionTime);
	StartedAt = PreviousTickAt = GetWorld()->GetTimeSeconds();
	// DA 쿨다운을 지정하지 않은 기존 테스트 패턴의 기본값을 유지한다.
	const FGameplayAbilitySpec* Spec = ActorInfo->AbilitySystemComponent->FindAbilitySpecFromHandle(Handle);
	const UBossPatternData* Pattern = Spec ? Cast<UBossPatternData>(Spec->SourceObject.Get()) : nullptr;
	// DA 쿨다운을 지정하면 Selector가 관리하므로 디버그 기본 쿨다운을 중복 적용하지 않는다.
	NextAllowedAt = StartedAt + (Pattern && Pattern->CooldownTime > 0.0f ? 0.0f : FMath::Max(0.0f, CooldownTime));
	PhaseIndex = 0;
	PrintPhase(TEXT("Windup"));
	GetWorld()->GetTimerManager().SetTimer(TickHandle, this, &ThisClass::TickPattern, 0.02f, true);
}

void UBossDebugPatternAbility::TickPattern()
{
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	ABossAIController* AI = Boss ? Cast<ABossAIController>(Boss->GetController()) : nullptr;
	if (!Boss || !AI || !IsValid(AI->TargetActor) || Boss->IsDead() || Boss->IsStaggered())
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	const float Elapsed = Now - StartedAt;
	const float ActionEnd = WindupTime + FMath::Max(0.02f, ActionTime);
	const int32 NewPhase = Elapsed < WindupTime ? 0 : (Elapsed < ActionEnd ? 1 : 2);
	if (NewPhase != PhaseIndex)
	{
		PhaseIndex = NewPhase;
		PrintPhase(PhaseIndex == 1 ? TEXT("Action") : TEXT("Recover"));
	}
	if (PhaseIndex == 1 && MovementType != EBossDebugMovement::None && RemainingTravel > 0.0f)
	{
		const float Step = FMath::Min(RemainingTravel, TravelSpeed * static_cast<float>(Now - PreviousTickAt));
		const FVector Destination = Boss->GetActorLocation() + TravelDirection * Step;
		UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
		FNavLocation Projected;
		// NavMesh 밖으로 나가지 않도록 확인하고, 캡슐 Sweep으로 벽 충돌을 처리한다.
		if (!Nav || !Nav->ProjectPointToNavigation(Destination, Projected, FVector(30, 30, 250))
			|| FVector::DistSquared2D(Destination, Projected.Location) > FMath::Square(30.0f))
		{
			RemainingTravel = 0.0f;
			PrintPhase(TEXT("Movement blocked: NavMesh"));
		}
		else
		{
			FHitResult Hit;
			Boss->AddActorWorldOffset(TravelDirection * Step, true, &Hit);
			RemainingTravel -= Step;
			if (Hit.bBlockingHit)
			{
				RemainingTravel = 0.0f;
				PrintPhase(TEXT("Movement blocked: Collision"));
			}
		}
	}
	PreviousTickAt = Now;
	if (Elapsed >= ActionEnd + FMath::Max(0.0f, RecoveryTime))
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UBossDebugPatternAbility::PrintPhase(const TCHAR* Phase) const
{
	const ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	const ABossAIController* AI = Boss ? Cast<ABossAIController>(Boss->GetController()) : nullptr;
	const FString Message = FString::Printf(TEXT("[Boss] %s | %s | Distance=%.0f Angle=%.0f"),
		*DebugPatternName.ToString(), Phase, AI ? AI->DistanceToTarget : 0.0f, AI ? AI->AngleToTarget : 0.0f);
	UE_LOG(LogTemp, Display, TEXT("%s"), *Message);
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 3.0f, FColor::Orange, Message);
	}
}

void UBossDebugPatternAbility::EndAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility, bool bWasCancelled)
{
	if (!IsActive()) { return; }
	GetWorld()->GetTimerManager().ClearTimer(TickHandle);
	if (ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo()); Boss && bPolicySaved)
	{
		Boss->GetCharacterMovement()->bOrientRotationToMovement = bPreviousOrientToMovement;
		Boss->GetCharacterMovement()->bUseControllerDesiredRotation = bPreviousControllerDesiredRotation;
		Boss->bUseControllerRotationYaw = bPreviousControllerYaw;
	}
	bPolicySaved = false;
	PrintPhase(bWasCancelled ? TEXT("Cancelled") : TEXT("Completed"));
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

UBossDebugMeleeAbility::UBossDebugMeleeAbility() { DebugPatternName = TEXT("MeleeAttack"); }
UBossDebugHeavyAbility::UBossDebugHeavyAbility()
{
	DebugPatternName = TEXT("HeavyAttack"); WindupTime = 1.0f; RecoveryTime = 1.2f;
}
UBossDebugSprintAbility::UBossDebugSprintAbility()
{
	DebugPatternName = TEXT("SprintAttack"); MovementType = EBossDebugMovement::Sprint;
	TravelDistance = 2000.0f; ActionTime = 0.7f; CooldownTime = 5.0f;
}
UBossDebugShockwaveAbility::UBossDebugShockwaveAbility()
{
	DebugPatternName = TEXT("Shockwave"); WindupTime = 1.0f; CooldownTime = 5.0f;
}
UBossDebugRepositionAbility::UBossDebugRepositionAbility()
{
	DebugPatternName = TEXT("Reposition"); MovementType = EBossDebugMovement::Reposition;
	WindupTime = 0.3f; ActionTime = 0.6f; RecoveryTime = 0.4f; CooldownTime = 8.0f;
}
