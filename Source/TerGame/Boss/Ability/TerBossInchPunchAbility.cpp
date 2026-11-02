#include "Boss/Ability/TerBossInchPunchAbility.h"

#include "Boss/TerBossBaseCharacter.h"
#include "Boss/TerBossGameplayTags.h"
#include "GameplayCueNotify_Static.h"
#include "VFX/TerGameplayCueLibrary.h"
#include "AbilitySystemComponent.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "DrawDebugHelpers.h"

FTransform UBossInchPunchAbility::GetExplosionTransform(const USkeletalMeshComponent* Mesh) const
{
	const FQuat Rotation = FRotator(0.0f, Mesh->GetOwner()->GetActorRotation().Yaw, 0.0f).Quaternion();
	return FTransform(Rotation, Mesh->GetSocketLocation(ExplosionSocket)
		+ Rotation.RotateVector(FVector(ExplosionBoxSize.X * 0.5, 0.0, 0.0)));
}

void UBossInchPunchAbility::PlayExplosionVisual(USkeletalMeshComponent* Mesh, float YawOffset) const
{
	if (!Mesh || !Mesh->GetWorld() || !Mesh->DoesSocketExist(ExplosionSocket)) { return; }
	FTransform Transform = GetExplosionTransform(Mesh);
	if (!FMath::IsNearlyZero(YawOffset))
	{
		const FQuat Rotation = FRotator(0.0f, Mesh->GetOwner()->GetActorRotation().Yaw + YawOffset, 0.0f).Quaternion();
		Transform.SetRotation(Rotation);
		Transform.SetLocation(Mesh->GetSocketLocation(ExplosionSocket)
			+ Rotation.RotateVector(FVector(ExplosionBoxSize.X * 0.5, 0.0, 0.0)));
	}
	if (bDrawExplosionBox)
	{
		DrawDebugBox(Mesh->GetWorld(), Transform.GetLocation(), ExplosionBoxSize * 0.5,
			Transform.GetRotation(), FColor::Orange, false, 2.0f, 0, 2.0f);
	}
	if (!ExplosionCueClass) { return; }
	FGameplayCueParameters Parameters;
	Parameters.Location = Transform.GetLocation();
	Parameters.Normal = Transform.GetRotation().GetForwardVector();
	FTerPunchExplosionCueContext* Context = new FTerPunchExplosionCueContext();
	Context->BoxSize = ExplosionBoxSize;
	Parameters.EffectContext = FGameplayEffectContextHandle(Context);
	Parameters.TargetAttachComponent = Mesh;
	UGameplayCueNotify_Static* Cue = ExplosionCueClass->GetDefaultObject<UGameplayCueNotify_Static>();
	UAbilitySystemComponent* ASC = CurrentActorInfo ? CurrentActorInfo->AbilitySystemComponent.Get() : nullptr;
	if (ASC)
	{
		ASC->ExecuteGameplayCue(Cue->GameplayCueTag, Parameters);
	}
	else
	{
		// Standalone animation preview has no ASC; share the same cosmetic handler.
		Cue->HandleGameplayCue(Mesh->GetOwner(), EGameplayCueEvent::Executed, Parameters);
	}
}

void UBossInchPunchAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	bExploded = false;
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
}

void UBossInchPunchAbility::HandleBossEvent(const FGameplayEventData& EventData)
{
	Super::HandleBossEvent(EventData);
	if (EventData.EventTag != BossGameplayTags::Event_Explosion || bExploded || !IsActive()) { return; }
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	if (!Boss || !Boss->HasAuthority() || Boss->IsDead() || Boss->IsStaggered()
		|| !Boss->GetMesh()->DoesSocketExist(ExplosionSocket)) { return; }
	bExploded = true;
	const FVector Origin = Boss->GetMesh()->GetSocketLocation(ExplosionSocket);
	const FTransform ExplosionTransform = GetExplosionTransform(Boss->GetMesh());
	PlayExplosionVisual(Boss->GetMesh());

	TArray<FHitResult> Hits;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(BossInchPunchExplosion), false, Boss);
	Boss->GetWorld()->SweepMultiByProfile(Hits, ExplosionTransform.GetLocation(), ExplosionTransform.GetLocation(),
		ExplosionTransform.GetRotation(), TEXT("EnemyAttack"), FCollisionShape::MakeBox(ExplosionBoxSize * 0.5), QueryParams);
	TSet<AActor*> HitActors;
	for (const FHitResult& Hit : Hits)
	{
		if (!IsActive() || Boss->IsDead() || Boss->IsStaggered()) { break; }
		AActor* Target = Hit.GetActor();
		if (!IsValid(Target) || Target == Boss || HitActors.Contains(Target)) { continue; }
		HitActors.Add(Target);
		FTerCombatHitDispatchParams Params;
		Params.SourceAbilitySystem = GetAbilitySystemComponentFromActorInfo();
		Params.Target = Target;
		Params.HitResult = Hit;
		Params.HitId = TEXT("InchPunchExplosion");
		Params.AttackDirection = Target->GetActorLocation() - Origin;
		Params.bCanBeGuarded = bExplosionCanBeGuarded;
		Params.FixedDamage = ExplosionDamage;
		Params.PoiseDamage = ExplosionPoiseDamage;
		Params.ReactionStage = ExplosionReactionStage;
		Params.AttackTag = ExplosionAttackTag;
		FTerCombatHitDispatcher::Dispatch(Params);
	}
}

