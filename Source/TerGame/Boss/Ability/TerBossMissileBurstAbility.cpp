#include "Boss/Ability/TerBossMissileBurstAbility.h"

#include "Boss/TerBossAIController.h"
#include "Boss/TerBossAnimNotify.h"
#include "Boss/TerBossBaseCharacter.h"
#include "Boss/TerBossGameplayTags.h"
#include "Boss/TerBossPatternData.h"
#include "Boss/Projectile/TerBossMissileActor.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "NavigationSystem.h"

namespace BossMissileBurstPrivate
{
	const FName ChargeSection(TEXT("Charge"));
	const FName FireSection(TEXT("Fire"));
	const FName EndSection(TEXT("End"));
}

int32 UBossMissileBurstAbility::GetFireSetCount() const
{
	if (!HasValidMissileMontage()) { return 0; }
	float Start = 0.0f;
	float End = 0.0f;
	AttackMontage->GetSectionStartAndEndTime(AttackMontage->GetSectionIndex(BossMissileBurstPrivate::FireSection), Start, End);
	int32 Shots = 0;
	for (const FAnimNotifyEvent& Event : AttackMontage->Notifies)
	{
		const UBossAnimNotify* Notify = Cast<UBossAnimNotify>(Event.Notify);
		if (Notify && Event.GetTriggerTime() >= Start && Event.GetTriggerTime() < End
			&& (Notify->EventTag == BossGameplayTags::Event_Missile_Left || Notify->EventTag == BossGameplayTags::Event_Missile_Right)) { ++Shots; }
	}
	return FMath::DivideAndRoundUp(FMath::Max(0, MissileCount), Shots);
}

void UBossMissileBurstAbility::OnMissileVolley_Implementation(FName LaunchSocket, FTransform LaunchTransform,
	int32 Count, int32 FirstMissileIndex)
{
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	UWorld* World = Boss ? Boss->GetWorld() : nullptr;
	if (!World || !Boss->HasAuthority() || !MissileClass) { return; }
	const FGameplayAbilitySpec* Spec = GetCurrentAbilitySpec();
	const UBossPatternData* Pattern = Spec ? Cast<UBossPatternData>(Spec->SourceObject.Get()) : nullptr;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(BossMissileGround), false, Boss);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		FHitResult GroundHit;
		const ABossAIController* AI = Cast<ABossAIController>(Boss->GetController());
		const ACharacter* Target = AI ? Cast<ACharacter>(AI->TargetActor) : nullptr;
		bool bValidPoint = false;
		if (!Target) { continue; }
		const float HalfHeight = Target->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		const float Step = Target->GetCharacterMovement()->MaxStepHeight;
		UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
		FCollisionQueryParams LandingQuery = QueryParams;
		LandingQuery.AddIgnoredActor(Target);
		// 보스용 NavMesh가 아닌 플레이어 Agent로 검사한다. 유효 후보가 없으면 해당 발을 생략한다.
		for (int32 Attempt = 0; Attempt < 8 && !bValidPoint; ++Attempt)
		{
			const FVector Offset(FMath::FRandRange(-ImpactAreaSize.Y * 0.5f, ImpactAreaSize.Y * 0.5f),
				FMath::FRandRange(-ImpactAreaSize.X * 0.5f, ImpactAreaSize.X * 0.5f), 0.0f);
			const FVector Point = ImpactCenter + ImpactRotation.RotateVector(Offset);
			FNavLocation Projected;
			if (!World->LineTraceSingleByChannel(GroundHit, Point + FVector(0, 0, Step),
				Point - FVector(0, 0, HalfHeight + Step), Target->GetCapsuleComponent()->GetCollisionObjectType(), LandingQuery,
				FCollisionResponseParams(Target->GetCapsuleComponent()->GetCollisionResponseToChannels()))
				|| !Target->GetCharacterMovement()->IsWalkable(GroundHit)
				|| FMath::Abs(GroundHit.ImpactPoint.Z - (ImpactCenter.Z - HalfHeight)) > Step + 5.0f
				|| !Nav || !Nav->ProjectPointToNavigation(GroundHit.ImpactPoint, Projected, FVector(10, 10, Step),
					&Target->GetCharacterMovement()->GetNavAgentPropertiesRef())
				|| FVector::Dist2D(Projected.Location, GroundHit.ImpactPoint) > 10.0f) { continue; }
			const FVector Center = GroundHit.ImpactPoint + FVector(0, 0, HalfHeight + 2.5f);
			bValidPoint = !World->OverlapBlockingTestByChannel(Center, FQuat::Identity,
				Target->GetCapsuleComponent()->GetCollisionObjectType(),
				FCollisionShape::MakeCapsule(Target->GetCapsuleComponent()->GetScaledCapsuleRadius(), HalfHeight - 2.0f), LandingQuery);
		}
		if (!bValidPoint)
		{
			UE_LOG(LogTemp, Verbose, TEXT("%s: missile %d has no valid combat floor in the impact area."), *GetName(), FirstMissileIndex + Index);
			continue;
		}
		FActorSpawnParameters SpawnParams;
		SpawnParams.Owner = Boss;
		SpawnParams.Instigator = Boss;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ABossMissileActor* Missile = World->SpawnActor<ABossMissileActor>(MissileClass,
			LaunchTransform.GetLocation(), LaunchTransform.Rotator(), SpawnParams);
		if (Missile)
		{
			Missile->ExplosionRadius = ExplosionRadius;
			Missile->ExplosionDamage = Pattern ? Pattern->Damage : 0.0f;
			Missile->ExplosionPoiseDamage = Pattern ? Pattern->PoiseDamage : 0.0f;
			if (Pattern) { Missile->ExplosionReactionStage = Pattern->ReactionStage; }
			if (!Missile->Launch(GroundHit.ImpactPoint, GroundHit.ImpactNormal)) { Missile->Destroy(); }
		}
	}
}

bool UBossMissileBurstAbility::HasValidMissileMontage() const
{
	if (!AttackMontage) { return false; }
	const int32 Charge = AttackMontage->GetSectionIndex(BossMissileBurstPrivate::ChargeSection);
	const int32 Fire = AttackMontage->GetSectionIndex(BossMissileBurstPrivate::FireSection);
	const int32 End = AttackMontage->GetSectionIndex(BossMissileBurstPrivate::EndSection);
	if (Charge != 0 || Fire != 1 || End != 2 || AttackMontage->CompositeSections.Num() != 3) { return false; }
	float FireStart = 0.0f;
	float FireEnd = 0.0f;
	AttackMontage->GetSectionStartAndEndTime(Fire, FireStart, FireEnd);
	if (FireStart <= 0.0f || FireEnd <= FireStart || FireEnd >= AttackMontage->GetPlayLength()) { return false; }
	int32 LeftCount = 0;
	int32 RightCount = 0;
	int32 CommitCount = 0;
	float LeftTime = 0.0f;
	float RightTime = 0.0f;
	for (const FAnimNotifyEvent& Event : AttackMontage->Notifies)
	{
		const UBossAnimNotify* Notify = Cast<UBossAnimNotify>(Event.Notify);
		if (!Notify) { continue; }
		const float Time = Event.GetTriggerTime();
		if (Time < FireStart && Notify->EventTag == BossGameplayTags::Event_Commit) { ++CommitCount; }
		if (Time < FireStart || Time >= FireEnd) { continue; }
		if (Notify->EventTag == BossGameplayTags::Event_Missile_Left) { ++LeftCount; LeftTime = Time; }
		if (Notify->EventTag == BossGameplayTags::Event_Missile_Right) { ++RightCount; RightTime = Time; }
	}
	return CommitCount == 1 && LeftCount > 0 && LeftCount == RightCount && LeftTime < RightTime;
}

void UBossMissileBurstAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	FiredMissileCount = 0;
	bImpactAreaCommitted = false;
	ImpactCenter = FVector::ZeroVector;
	ImpactRotation = FRotator::ZeroRotator;
	if (MissileCount <= 0 || !HasValidMissileMontage())
	{
		UE_LOG(LogTemp, Warning, TEXT("%s requires MissileCount > 0 and Charge/Fire/End with Commit, Missile.Left/Right notifies."), *GetName());
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
}

void UBossMissileBurstAbility::HandleBossEvent(const FGameplayEventData& EventData)
{
	Super::HandleBossEvent(EventData);
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	UAnimInstance* Anim = Boss ? Boss->GetMesh()->GetAnimInstance() : nullptr;
	if (!IsActive() || !Boss || !Boss->HasAuthority() || !Anim
		|| Anim->GetCurrentActiveMontage() != AttackMontage) { return; }
	if (EventData.EventTag == BossGameplayTags::Event_Commit)
	{
		const ABossAIController* AI = Cast<ABossAIController>(Boss->GetController());
		if (!AI || !IsValid(AI->TargetActor))
		{
			EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
			return;
		}
		ImpactCenter = AI->TargetActor->GetActorLocation();
		ImpactRotation = (ImpactCenter - Boss->GetActorLocation()).GetSafeNormal2D().Rotation();
		bImpactAreaCommitted = true;
		Anim->Montage_SetNextSection(BossMissileBurstPrivate::ChargeSection, BossMissileBurstPrivate::FireSection, AttackMontage);
		Anim->Montage_SetNextSection(BossMissileBurstPrivate::FireSection, BossMissileBurstPrivate::EndSection, AttackMontage);
		Anim->Montage_SetNextSection(BossMissileBurstPrivate::EndSection, NAME_None, AttackMontage);
		return;
	}
	const bool bLeft = EventData.EventTag == BossGameplayTags::Event_Missile_Left;
	if ((!bLeft && EventData.EventTag != BossGameplayTags::Event_Missile_Right)
		|| !bImpactAreaCommitted || FiredMissileCount >= MissileCount
		|| Anim->Montage_GetCurrentSection(AttackMontage) != BossMissileBurstPrivate::FireSection) { return; }
	const FName Socket = bLeft ? LeftLaunchSocket : RightLaunchSocket;
	if (!Boss->GetMesh()->DoesSocketExist(Socket))
	{
		UE_LOG(LogTemp, Warning, TEXT("%s: missing missile socket %s."), *GetName(), *Socket.ToString());
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		return;
	}
	if (bTrackTargetPerVolley)
	{
		const ABossAIController* AI = Cast<ABossAIController>(Boss->GetController());
		if (!AI || !IsValid(AI->TargetActor))
		{
			EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
			return;
		}
		ImpactCenter = AI->TargetActor->GetActorLocation();
		ImpactRotation = (ImpactCenter - Boss->GetActorLocation()).GetSafeNormal2D().Rotation();
	}
	const int32 FirstIndex = FiredMissileCount;
	++FiredMissileCount;
	Anim->Montage_SetNextSection(BossMissileBurstPrivate::FireSection,
		FiredMissileCount < MissileCount ? BossMissileBurstPrivate::FireSection : BossMissileBurstPrivate::EndSection, AttackMontage);
	OnMissileVolley(Socket, Boss->GetMesh()->GetSocketTransform(Socket, RTS_World), 1, FirstIndex);
}
