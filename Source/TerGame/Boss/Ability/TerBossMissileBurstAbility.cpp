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

namespace BossMissileBurstPrivate
{
	const FName ChargeSection(TEXT("Charge"));
	const FName FireSection(TEXT("Fire"));
	const FName EndSection(TEXT("End"));
}

int32 UBossMissileBurstAbility::GetFireSetCount() const
{
	return FMath::DivideAndRoundUp(FMath::Max(0, MissileCount), 4);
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
	FCollisionObjectQueryParams ObjectParams;
	ObjectParams.AddObjectTypesToQuery(ECC_WorldStatic);
	ObjectParams.AddObjectTypesToQuery(ECC_WorldDynamic);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const FVector Offset(FMath::FRandRange(-ImpactAreaSize.Y * 0.5f, ImpactAreaSize.Y * 0.5f),
			FMath::FRandRange(-ImpactAreaSize.X * 0.5f, ImpactAreaSize.X * 0.5f), 0.0f);
		const FVector Point = ImpactCenter + ImpactRotation.RotateVector(Offset);
		FHitResult GroundHit;
		if (!World->LineTraceSingleByObjectType(GroundHit, Point + FVector(0, 0, 2000),
			Point - FVector(0, 0, 2000), ObjectParams, QueryParams))
		{
			UE_LOG(LogTemp, Warning, TEXT("%s: missile %d has no ground in the impact area."), *GetName(), FirstMissileIndex + Index);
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
	return CommitCount == 1 && LeftCount == 1 && RightCount == 1 && LeftTime < RightTime;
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
	const int32 Count = FMath::Min(2, MissileCount - FiredMissileCount);
	FiredMissileCount += Count;
	Anim->Montage_SetNextSection(BossMissileBurstPrivate::FireSection,
		FiredMissileCount < MissileCount ? BossMissileBurstPrivate::FireSection : BossMissileBurstPrivate::EndSection, AttackMontage);
	OnMissileVolley(Socket, Boss->GetMesh()->GetSocketTransform(Socket, RTS_World), Count, FirstIndex);
}
